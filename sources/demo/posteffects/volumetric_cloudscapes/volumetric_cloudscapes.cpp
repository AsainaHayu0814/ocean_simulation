#include "volumetric_cloudscapes.h"

#include <DirectXTex.h>
#include <imgui.h>

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"

#include "engine/resource/texture.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"

#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/misc.h"

#include "demo/environment_system/environment_system.h"

using namespace ImGuiHelper;

namespace
{
    // 低周波・高周波ノイズテクスチャの生成設定
    constexpr int kLowFreqPerlinWorleyDimensions = 128; // 低周波ノイズのテクスチャサイズ
    constexpr int kLowFreqPerlinWorleyNumthreads = 8;   // 低周波ノイズ生成時のスレッド数
    constexpr int kHighFreqWorleyDimensions = 32;       // 高周波ノイズのテクスチャサイズ
    constexpr int kHighFreqWorleyNumthreads = 8;        // 高周波ノイズ生成時のスレッド数
} // namespace

VolumetricCloudscapes::VolumetricCloudscapes(ID3D11Device* device, UINT width, UINT height,
                                             EnvironmentSystem* environment_system)
    : PostEffect(PostEffectType::Standalone), environment_system_(environment_system)
{
    // 雲の最終出力先とレイマーチング結果を保存するバッファを作成する
    output_frame_buffer_ = std::make_unique<FrameBuffer>(device, width, height, false);
    trace_buffer_ = std::make_unique<FrameBuffer>(device, width, height, DXGI_FORMAT_R16G16B16A16_FLOAT, 2, false);

    // 雲の描画パラメータを管理する定数バッファを作成する
    cloud_cb_ = std::make_unique<ConstantBuffer<CloudConstants>>(device);

    // 時間蓄積によるノイズ低減の設定と履歴バッファを作成する
    {
        TemporalAccumulator::Desc desc;
        desc.width = width;
        desc.height = height;
        desc.use_aux_history = true; // 位置の履歴を使う
        desc.current_frame_weight = 0.05f;
        desc.position_threshold = 50.0f;
        temporal_ = std::make_unique<TemporalAccumulator>(device, desc);
    }

    // 雲の生成に使用するテクスチャを読み込む
    constexpr wchar_t kRoot[] = L"./resources/environments/volumetric_cloudscapes_textures/";
    LoadTextureFromFile(device, (std::wstring(kRoot) + L"weather.bmp").c_str(),
                        weather_shader_resource_view.GetAddressOf(), nullptr);
    LoadTextureFromFile(device, (std::wstring(kRoot) + L"curl_noise.png").c_str(),
                        curl_noise_shader_resource_view.GetAddressOf(), nullptr);

    // ノイズテクスチャが存在しない場合は生成する
    if (!std::filesystem::exists(L"low_freq_perlin_worley.dds") || !std::filesystem::exists(L"high_freq_worley.dds"))
    {
        CreateNoiseTextures(device);
    }

    // 生成済みの3Dノイズテクスチャを読み込む
    D3D11Helper::LoadDDSAsSRV(device, (std::wstring(kRoot) + L"low_freq_perlin_worley.dds").c_str(),
                              low_freq_perlin_worley_shader_resource_view.GetAddressOf());
    D3D11Helper::LoadDDSAsSRV(device, (std::wstring(kRoot) + L"high_freq_worley.dds").c_str(),
                              high_freq_worley_shader_resource_view.GetAddressOf());
}

VolumetricCloudscapes::~VolumetricCloudscapes()
{
    environment_system_ = nullptr;
}

// コンピュートシェーダーで3Dノイズテクスチャを生成し、DDS形式で保存する
void VolumetricCloudscapes::CreateNoiseTextures(ID3D11Device* device)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    auto* dc = Graphics::Instance().GetDeviceContext();    

    // 指定されたシェーダーを使って3Dノイズテクスチャを生成する
    auto GenerateNoiseTexture = [&](UINT dimension, UINT num_threads, const char* shader_name, const wchar_t* filename)
    {
        auto texture = D3D11Helper::CreateTexture3D(
            device, dimension, dimension, dimension, DXGI_FORMAT_R8G8B8A8_UNORM);
               
        sm.Bind(shader_name);

        // テクスチャサイズとスレッド数からディスパッチするグループ数を計算する
        const UINT group_count = (dimension + num_threads - 1) / num_threads;
        D3D11Helper::DispatchStructuredBuffer(dc, texture.uav.Get(), group_count, group_count,
                                              group_count);

        sm.UnBind(ShaderManager::Type::CS);

        // ミップマップを生成し、DDSファイルとして保存する
        dc->GenerateMips(texture.srv.Get());
        D3D11Helper::SaveTextureToDDS(device, dc, texture.texture.Get(), filename);
    };

    // 低周波Perlin-Worleyノイズを生成する
    GenerateNoiseTexture(kLowFreqPerlinWorleyDimensions, kLowFreqPerlinWorleyNumthreads, "low_freq_perlin_worley_cs",
                         L"./resources/environments/volumetric_cloudscapes_textures/low_freq_perlin_worley.dds");

    // 高周波Worleyノイズを生成する
    GenerateNoiseTexture(kHighFreqWorleyDimensions, kHighFreqWorleyNumthreads, "high_freq_worley_cs",
                         L"./resources/environments/volumetric_cloudscapes_textures/high_freq_worley.dds");
}

void VolumetricCloudscapes::Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad)
{
    ID3D11DeviceContext* dc = rc.immediate_context;
    auto& profiler = Graphics::Instance().GetGpuProfiler();

    // エフェクトが無効の場合は出力先をクリアして終了する
    if (!is_enable_)
    {
        output_frame_buffer_->Clear(dc, 0, 0, 0, 0);
        return;
    }

    auto* render_state = Graphics::Instance().GetRenderState();

    // EnvironmentSystem が積算した雲の移動量を取得する
    auto* cloud_data = cloud_cb_->GetData();
    cloud_data->cloud_wind_offset = environment_system_->GetCloudWindOffset();

    cloud_cb_->UpdateBuffer(dc, POST_PROCESS_CB_SLOT);

    render_state->SetRenderState(RenderState::BlendState::NONE, RenderState::DepthState::DISABLED,
                                 RenderState::RasterizerState::SOLID_CULL_NONE);

    ID3D11ShaderResourceView* cloud_srvs[] = {
        low_freq_perlin_worley_shader_resource_view.Get(),
        high_freq_worley_shader_resource_view.Get(),
        weather_shader_resource_view.Get(),
        curl_noise_shader_resource_view.Get(),
        rc.resources.scene_depth,
    };

    // レイマーチングで雲を描画
    {
        GPU_EVENT(profiler, "Volumetric Cloudscapes Trace");

        trace_buffer_->Clear(dc, 0, 0, 0, 0);
        trace_buffer_->Activate(dc);
        fullscreen_quad->Blit(dc, cloud_srvs, 0, _countof(cloud_srvs), "volumetric_cloudscapes_ps");

        trace_buffer_->Deactivate(dc);
    }

    D3D11Helper::ReleasePSSrvs(dc, _countof(cloud_srvs));

    // 時間蓄積でノイズを低減
    if (use_taa_)
    {
        GPU_EVENT(profiler, "Volumetric Cloudscapes TAA");

        // 現在のフレームの雲のカラーと位置を入力テクスチャに設定する
        ID3D11ShaderResourceView* current[] = {
            trace_buffer_->GetColorBuffer(0)->GetShaderResourceView(),
            trace_buffer_->GetColorBuffer(1)->GetShaderResourceView(),
        };

        // 現在のフレームと過去の履歴を合成し、時間蓄積を行う
        temporal_->Resolve(rc, fullscreen_quad, "volumetric_cloudspaces_taa_ps", current, _countof(current),
                           trace_buffer_->GetColorBuffer(1)->GetTexture());
        ;
        render_state->SetRenderState(RenderState::BlendState::ALPHA, RenderState::DepthState::DISABLED,
                                     RenderState::RasterizerState::SOLID_CULL_NONE);

        ID3D11ShaderResourceView* composite_srvs[] = {
            temporal_->GetResultSRV(),
            rc.resources.scene_depth,
        };

        // 時間蓄積した雲をシーンに合成する
        output_frame_buffer_->Clear(dc, 0, 0, 0, 0);
        output_frame_buffer_->Activate(dc);
        fullscreen_quad->Blit(dc, composite_srvs, 0, _countof(composite_srvs), "volumetric_cloudspaces_composite_ps");
        output_frame_buffer_->Deactivate(dc);
    }
    else
    {
        // TAAを無効にした場合は時間蓄積の履歴をリセットする
        temporal_->Reset();

        // 時間蓄積を行わず、現在のフレームの雲を出力する
        output_frame_buffer_->Clear(dc, 0, 0, 0, 0);
        output_frame_buffer_->Activate(dc);
        fullscreen_quad->Blit(dc, trace_buffer_->GetColorBuffer(0)->GetShaderResourceViewAddress(), 0, 1);

        output_frame_buffer_->Deactivate(dc);

        // レイマーチング結果を出力先にコピーする
        dc->CopyResource(output_frame_buffer_->GetColorBuffer()->GetTexture(),
                         trace_buffer_->GetColorBuffer(0)->GetTexture());
    }
}

void VolumetricCloudscapes::DrawGUI()
{
    ImGui::PushID("Volumetric Cloudscapes");

    if (ImGui::CollapsingHeader(L("Volumetric Cloudscapes", "ボリューメトリッククラウド"),
                                ImGuiTreeNodeFlags_DefaultOpen))
    {
        auto* cloud_data = cloud_cb_->GetData();
        auto* temporal_data = temporal_->GetParameters();

        ImGui::Checkbox(L("Enable", "有効化"), &is_enable_);
        ImGui::BeginDisabled(!is_enable_);

        // 雲の色や明るさ、高度、密度などを設定する
        if (ImGui::TreeNodeEx(L("Cloud Settings", "雲の設定"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            // 雲の明色と暗色を設定する
            ImGui::ColorEdit3(L("Cloud Light", "雲の明色"), &cloud_data->cloud_light_color.x);
            ImGui::ColorEdit3(L("Cloud Dark", "雲の暗色"), &cloud_data->cloud_dark_color.x);

            // 雲の明るさと高度を設定する
            ImGui::SliderFloat(L("Cloud Brightness", "雲の明るさ"), &cloud_data->cloud_brightness, 0.0f, 5.0f);

            ImGui::DragFloat2(L("Cloud Altitude", "雲の高度"), &cloud_data->cloud_altitudes_min_max.x, 100.0f, 0.0f,
                              10000000.0f);

            ImGui::Separator();

            // 雲の密度と形状のスケールを設定する
            ImGui::DragFloat(L("Density Scale", "密度スケール"), &cloud_data->density_scale, 0.001f, 0.0f, 1.0f);
            ImGui::DragFloat(L("Cloud Type Scale", "雲形状スケール"), &cloud_data->cloud_type_scale, 0.001f, 0.0f,
                             4.0f);

            ImGui::Separator();

            // 地球の半径と地平線までの距離を設定する
            ImGui::DragFloat(L("Earth Radius", "地球半径"), &cloud_data->earth_radius, 1000.0f, 1000.0f, 10000000.0f);
            ImGui::DragFloat(L("Horizon Distance", "地平線距離スケール"), &cloud_data->horizon_distance_scale, 0.01f,
                             0.0f, 10.0f);

            ImGui::Separator();

            // ノイズのサンプリングスケールと遠距離の雲密度を設定する
            ImGui::DragFloat(L("Low Frequency Scale", "低周波ノイズスケール"),
                             &cloud_data->low_frequency_perlin_worley_sampling_scale, 0.00001f, 0.0f, 1.0f, "%.6f");
            ImGui::DragFloat(L("High Frequency Scale", "高周波ノイズスケール"),
                             &cloud_data->high_frequency_worley_sampling_scale, 0.0001f, 0.0f, 1.0f, "%.6f");
            ImGui::DragFloat(L("Long Distance Density", "遠距離雲密度"), &cloud_data->cloud_density_long_distance_scale,
                             0.1f, 0.0f, 100.0f);

            // パウダー効果の有効・無効を切り替える
            bool enable_powdered_sugar = cloud_data->enable_powdered_sugar_efffect != 0;
            if (ImGui::Checkbox(L("Powdered Sugar Effect", "パウダー効果"), &enable_powdered_sugar))
            {
                cloud_data->enable_powdered_sugar_efffect = enable_powdered_sugar ? 1 : 0;
            }

            ImGui::Separator();

            // レイマーチングのステップ数と自動調整を設定する
            ImGui::DragInt(L("Ray Marching Steps", "レイマーチングステップ数"), &cloud_data->ray_marching_steps, 1.0f,
                           1, 512);
            ImGui::Checkbox(L("Auto Ray Marching", "レイマーチング自動調整"),
                            reinterpret_cast<bool*>(&cloud_data->auto_ray_marching_steps));

            // 時間蓄積の有効・無効と蓄積パラメータを設定する
            ImGui::SeparatorText("Temporal");
            ImGui::Checkbox("Enable TAA", &use_taa_);

            ImGui::SliderFloat("Current Weight", &temporal_data->current_frame_weight, 0.01f, 1.0f, "%.2f");
            ImGui::SliderFloat("Position Threshold", &temporal_data->position_threshold, 0.0f, 50.0f, "%.2f");

            ImGui::TreePop();
        }

        // 雲の描画結果や時間蓄積の結果を表示する
        if (ImGui::TreeNodeEx(L("Cloud Buffers", "クラウドバッファ"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Text(L("Cloud MRT Color", "雲のカラー"));
            ImGui::Image(reinterpret_cast<ImTextureID>(trace_buffer_->GetColorBuffer(0)->GetShaderResourceView()),
                         ImVec2(256, 144));

            ImGui::Text(L("Cloud MRT Position", "雲の位置"));
            ImGui::Image(reinterpret_cast<ImTextureID>(trace_buffer_->GetColorBuffer(1)->GetShaderResourceView()),
                         ImVec2(256, 144));

            ImGui::Text(L("TAA Result", "TAA結果"));
            ImGui::Image(reinterpret_cast<ImTextureID>(temporal_->GetResultSRV()), ImVec2(256, 144));

            ImGui::TreePop();
        }

        ImGui::EndDisabled();
    }

    ImGui::PopID();
}

// 天候パラメータに応じて雲の密度や色、明るさを調整する --------
//
// cloud_coverage: 雲量
// cloud_density : 雲の種類や密度の調整値
// rain_amount   : 雨量
//----------------------------------------------------------
void VolumetricCloudscapes::SetWeatherParameters(float cloud_coverage, float cloud_density, float rain_amount)
{
    // 天候の変化に合わせて時間蓄積の履歴をリセットする
    temporal_->Reset(); // これを追加

    auto* cloud = cloud_cb_->GetData();

    // 雲量に応じて雲の密度を調整する
    cloud->density_scale = std::lerp(0.15f, 0.80f, cloud_coverage);

    // 雲の種類に応じて遠距離の雲密度を調整する
    cloud->cloud_density_long_distance_scale = std::lerp(0.5f, 4.0f, cloud_density);

    // 雨量に応じて雲の明るさを下げる
    cloud->cloud_brightness = std::lerp(0.5f, 0.35f, rain_amount);

    // 雨量に応じて雲の明色を暗くする
    cloud->cloud_light_color = {std::lerp(1.0f, 0.75f, rain_amount), std::lerp(1.0f, 0.75f, rain_amount),
                                std::lerp(1.0f, 0.80f, rain_amount), 1.0f};

    // 雨量に応じて雲の暗色をさらに暗くする
    cloud->cloud_dark_color = {std::lerp(0.45f, 0.15f, rain_amount), std::lerp(0.45f, 0.15f, rain_amount),
                               std::lerp(0.50f, 0.20f, rain_amount), 1.0f};
}
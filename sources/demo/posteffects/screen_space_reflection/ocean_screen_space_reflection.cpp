#include "ocean_screen_space_reflection.h"

#include <memory>
#include <imgui.h>

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"

#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/buffer/framebuffer.h"

#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/imgui_helper.h"
#include "engine/system/gpu_timer/gpu_timer.h"

#include "engine/renderer/fullscreen_quad.h"
#include "demo/posteffects/temporal_accumulator/temporal_accumulator.h"

// SSRの出力先・トレース用フレームバッファと時間蓄積を初期化する
//
// device: Direct3D11デバイス
// width : 描画領域の幅
// height: 描画領域の高さ
//----------------------------------------------------------
OceanSSR::OceanSSR(ID3D11Device* device, uint32_t width, uint32_t height) : PostEffect(PostEffectType::Standalone)
{
    // 最終的な反射結果を保存するHDRフレームバッファ
    output_frame_buffer_ =
        std::make_unique<FrameBuffer>(device, width, height, DXGI_FORMAT_R16G16B16A16_FLOAT, 1, false);

    // レイマーチングの結果を保存するフレームバッファ
    // MRT0 : 反射色とフェード情報
    // MRT1 : 海面のワールド位置と有効フラグ
    trace_buffer_ = std::make_unique<FrameBuffer>(device, width, height, DXGI_FORMAT_R16G16B16A16_FLOAT, 2, false);

    // SSRのパラメータを管理する定数バッファ
    ssr_cb_ = std::make_unique<ConstantBuffer<SSRConstants>>(device);

    // 時間蓄積に使用するパラメータを設定する
    TemporalAccumulator::Desc desc;
    desc.width = width;
    desc.height = height;
    desc.use_aux_history = true;       // 海面位置の履歴を使う
    desc.current_frame_weight = 0.15f; // 小さいほど履歴寄り (ノイズは減るがゴーストが出やすい)
    desc.position_threshold = 1.0f;    // 波の動きを許容する位置ズレ (ワールド単位)

    // 時間蓄積を行うクラスを生成する
    temporal_ = std::make_unique<TemporalAccumulator>(device, desc);
}

OceanSSR::~OceanSSR() {}

// 海面のスクリーンスペースリフレクションを描画する
//
// rc             : 描画に必要なリソースやデバイスコンテキスト
// fullscreen_quad: フルスクリーンクアッド
//----------------------------------------------------------
void OceanSSR::Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad)
{
    auto* dc = rc.immediate_context;
    auto& profiler = Graphics::Instance().GetGpuProfiler();

    // SSRが無効な場合は出力をクリアし、時間蓄積の履歴をリセットする
    if (!is_enable_)
    {
        output_frame_buffer_->Clear(dc, 0, 0, 0, 0);
        temporal_->Reset(); // 再有効化したとき古い履歴を使わない
        return;
    }

    // SSRの描画に使用するレンダーステートを設定する
    RenderState* render_state = Graphics::Instance().GetRenderState();

    render_state->SetBlendState(RenderState::BlendState::NONE);
    render_state->SetDepthStencilState(RenderState::DepthState::DISABLED);
    render_state->SetRasterizerState(RenderState::RasterizerState::SOLID_CULL_NONE);

    // フレームごとにノイズパターンを変える
    ssr_cb_->GetData()->frame_index++;

    // SSRのパラメータを定数バッファに反映する
    ssr_cb_->UpdateBuffer(dc, POST_PROCESS_CB_SLOT);

    // SSRの計算に使用する入力テクスチャ
    //
    // scene_color : シーンのカラー
    // scene_depth : シーンの深度
    // ocean_normal: 海面の法線
    // ocean_depth : 海面の深度
    //----------------------------------------------------------
    ID3D11ShaderResourceView* srvs[] = {
        rc.resources.scene_color,
        rc.resources.scene_depth,
        rc.resources.ocean_normal,
        rc.resources.ocean_depth,
    };

    // レイマーチングで反射をトレースする
    {
        GPU_EVENT(profiler, "Ocean SSR Trace");

        // トレース結果の出力先をクリアして設定する
        trace_buffer_->Clear(dc, 0, 0, 0, 0);
        trace_buffer_->Activate(dc);

        // フルスクリーンクアッドを描画し、反射を計算する
        fullscreen_quad->Blit(dc, srvs, 0, _countof(srvs), "ocean_screen_space_reflection_ps");

        trace_buffer_->Deactivate(dc);
    }

    // ピクセルシェーダーに設定した入力テクスチャを解除する
    D3D11Helper::ReleasePSSrvs(dc, _countof(srvs));

    // 時間蓄積でフレーム間のノイズを低減する
    if (use_taa_)
    {
        GPU_EVENT(profiler, "Ocean SSR TAA");

        // 時間蓄積に使用する現在フレームのテクスチャ
        //
        // current[0]: 反射色とフェード情報
        // current[1]: 海面のワールド位置と有効フラグ
        //----------------------------------------------------------
        ID3D11ShaderResourceView* current[] = {
            trace_buffer_->GetColorBuffer(0)->GetShaderResourceView(),
            trace_buffer_->GetColorBuffer(1)->GetShaderResourceView(),
        };

        // 過去のフレームの履歴と現在の結果を合成する
        temporal_->Resolve(rc, fullscreen_quad, "ocean_screen_space_reflection_taa_ps", current, _countof(current),
                           trace_buffer_->GetColorBuffer(1)->GetTexture());

        // 時間蓄積の結果を最終出力先にコピーする
        dc->CopyResource(output_frame_buffer_->GetColorBuffer()->GetTexture(),
                         temporal_->GetResultBuffer()->GetColorBuffer()->GetTexture());
    }
    else
    {
        // 時間蓄積を使用しない場合は履歴をリセットする
        temporal_->Reset();

        // トレースした反射結果を最終出力先にコピーする
        dc->CopyResource(output_frame_buffer_->GetColorBuffer()->GetTexture(),
                         trace_buffer_->GetColorBuffer(0)->GetTexture());
    }
}

void OceanSSR::DrawGUI()
{
    ImGui::PushID("Ocean SSR");

    auto* ssr_data = ssr_cb_->GetData();
    auto* temporal_data = temporal_->GetParameters();

#if _DEBUG
    // SSRの有効・無効と各種設定を表示する
    if (ImGui::CollapsingHeader("Ocean Screen Space Reflection", ImGuiTreeNodeFlags_DefaultOpen))
    {

        ImGui::Checkbox("Enable", &is_enable_);
        ImGui::BeginDisabled(!is_enable_);

        // レイマーチングの探索設定
        if (ImGui::TreeNodeEx("Parameters", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::SeparatorText("Tracing");

            ImGui::SliderInt("Max Steps",       &ssr_data->max_steps, 1, 128);
            ImGui::SliderFloat("Stride",        &ssr_data->stride, 0.00f, 5.00f, "%.2f");
            ImGui::SliderFloat("Thickness",     &ssr_data->thickness, 0.00f, 1.00f, "%.2f");
            ImGui::SliderFloat("Jitter",        &ssr_data->jitter, 0.00f, 1.00f, "%.2f");
            ImGui::SliderFloat("Max Distance",  &ssr_data->max_distance, 0.1f, 20.0f, "%.2f");

            // 反射の強度を調整する
            ImGui::SeparatorText("Reflection");

            ImGui::SliderFloat("Intensity", &ssr_data->intensity, 0.0f, 10.0f, "%.2f");

            // 画面端と距離による反射の減衰を調整する
            ImGui::SeparatorText("Fade");

            ImGui::SliderFloat("Edge Power",     &ssr_data->edge_power, 0.5f, 8.0f, "%.2f");
            ImGui::SliderFloat("Distance Power", &ssr_data->distance_power, 0.1f, 4.0f, "%.2f");

            // 時間蓄積の設定
            ImGui::SeparatorText("Temporal");
            ImGui::Checkbox("Enable TAA", &use_taa_);

            ImGui::SliderFloat("Current Weight",     &temporal_data->current_frame_weight, 0.01f, 1.0f, "%.2f");
            ImGui::SliderFloat("Position Threshold", &temporal_data->position_threshold, 0.0f, 10.0f, "%.2f");

            ImGui::TreePop();
        }

        ImGui::EndDisabled();

        // SSRの中間結果と最終結果を表示する
        if (ImGui::TreeNodeEx("Ocean SSR Texture", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Text("Raw Trace");
            ImGuiHelper::ShowTextureFit(trace_buffer_->GetColorBuffer(0)->GetShaderResourceView());

            ImGui::Text("TAA Result");
            ImGuiHelper::ShowTextureFit(output_frame_buffer_->GetColorBuffer()->GetShaderResourceView());

            ImGui::TreePop();
        }
    }
#else
    // SSRの有効・無効と各種設定を表示する
    if (ImGui::CollapsingHeader("スクリーンスペースリフレクション(SSR)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Checkbox("有効化", &is_enable_);

        ImGui::BeginDisabled(!is_enable_);

        // レイマーチングの探索設定
        if (ImGui::TreeNodeEx("パラメータ", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::SeparatorText("レイマーチング");

            ImGui::SliderInt("最大探索回数",       &ssr_data->max_steps, 1, 64);
            ImGui::SliderFloat("ステップサイズ",   &ssr_data->stride, 0.00f, 5.00f, "%.2f");
            ImGui::SliderFloat("ヒット厚み",       &ssr_data->thickness, 0.00f, 1.00f, "%.2f");
            ImGui::SliderFloat("ノイズ量",         &ssr_data->jitter, 0.00f, 1.00f, "%.2f");
            ImGui::SliderFloat("最大探索距離",     &ssr_data->max_distance, 0.1f, 20.0f, "%.2f");

            // 反射の強度を調整する
            ImGui::SeparatorText("反射");

            ImGui::SliderFloat("反射強度", &ssr_data->intensity, 0.0f, 4.0f, "%.2f");

            // 画面端と距離による反射の減衰を調整する
            ImGui::SeparatorText("フェード");

            ImGui::SliderFloat("画面端減衰",   &ssr_data->edge_power, 0.5f, 8.0f, "%.2f");
            ImGui::SliderFloat("距離減衰",     &ssr_data->distance_power, 0.1f, 4.0f, "%.2f");

            // 時間蓄積の設定
            ImGui::SeparatorText("時間蓄積");
            ImGui::Checkbox("時間蓄積 (TAA) を有効化", &use_taa_);

            ImGui::SliderFloat("現在フレーム重み", &temporal_data->current_frame_weight, 0.01f, 1.0f, "%.2f");
            ImGui::SliderFloat("位置しきい値", &temporal_data->position_threshold, 0.0f, 10.0f, "%.2f");

            ImGui::TreePop();
        }

        ImGui::EndDisabled();

        // SSRの出力テクスチャを表示する
        if (ImGui::TreeNodeEx("スクリーンスペースリフレクション テクスチャ", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGuiHelper::ShowTextureFit(output_frame_buffer_->GetColorBuffer()->GetShaderResourceView());

            ImGui::TreePop();
        }
    }
#endif

    ImGui::PopID();
}
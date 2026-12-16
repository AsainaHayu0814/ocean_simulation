#include "ocean_caustics.h"

#include <imgui.h>

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"

#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/buffer/framebuffer.h"

#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/imgui_helper.h"

#include "engine/renderer/fullscreen_quad.h"

OceanCaustics::OceanCaustics(ID3D11Device* device, uint32_t width, uint32_t height)
    : PostEffect(PostEffectType::Standalone)
{
    ID3D11DeviceContext* immediate_context = Graphics::Instance().GetDeviceContext();

    // コースティクスの適用結果を保存するフレームバッファ
    output_frame_buffer_ = std::make_unique<FrameBuffer>(device, width, height, false);

    // コースティクスのパラメータを管理する定数バッファ
    caustics_cb_ = std::make_unique<ConstantBuffer<CausticsConstants>>(device);
}

OceanCaustics::~OceanCaustics() {}

void OceanCaustics::Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad)
{
    auto* dc = rc.immediate_context;
    RenderState* render_state = Graphics::Instance().GetRenderState();

    // コースティクスの描画に使用するレンダーステートを設定
    render_state->SetRenderState(RenderState::BlendState::NONE, RenderState::DepthState::DISABLED,
                                 RenderState::RasterizerState::SOLID_CULL_NONE);

    caustics_cb_->UpdateBuffer(dc, 5);

    // 海面シミュレーションの描画リソースを取得する
    const auto& ocean = rc.resources.ocean;

    dc->PSSetShaderResources(10, static_cast<UINT>(ocean.displacement_srvs.size()), ocean.displacement_srvs.data());
    dc->PSSetShaderResources(13, static_cast<UINT>(ocean.derivative_srvs.size()), ocean.derivative_srvs.data());
    dc->PSSetShaderResources(16, static_cast<UINT>(ocean.turbulence_srvs.size()), ocean.turbulence_srvs.data());

    // 波紋の微分テクスチャが存在する場合は設定する
    if (ocean.ripple_derivative_srv)
    {
        ID3D11ShaderResourceView* srv = ocean.ripple_derivative_srv;
        dc->PSSetShaderResources(19, 1, &srv);
    }

    // コースティクスの計算に使用する入力テクスチャ
    //
    // scene_color : シーンのカラー
    // scene_normal: シーンの法線
    // scene_depth : シーンの深度
    // ocean_normal: 海面の法線
    // ocean_fft   : FFTで生成した海面の情報
    // ocean_depth : 海面の深度
    //----------------------------------------------------------
    ID3D11ShaderResourceView* srvs[] = {rc.resources.scene_color,  rc.resources.scene_normal, rc.resources.scene_depth,
                                        rc.resources.ocean_normal, rc.resources.ocean_fft,    rc.resources.ocean_depth};

    output_frame_buffer_->Clear(dc, 0, 0, 0, 0);
    output_frame_buffer_->Activate(dc);

    if (!is_enable_)
    {
        fullscreen_quad->Blit(dc, &srvs[0], 0, 1);

        output_frame_buffer_->Deactivate(dc);
        return;
    }

    fullscreen_quad->Blit(dc, srvs, 0, _countof(srvs), "ocean_caustics_ps");

    output_frame_buffer_->Deactivate(dc);

    D3D11Helper::ReleasePSSrvs(dc, 10, 10);
}

void OceanCaustics::DrawGUI()
{
    using namespace ImGuiHelper;

    auto* data = caustics_cb_->GetData();
    ImGui::PushID("Ocean Caustics");

    if (ImGui::CollapsingHeader(L("Ocean Caustics", "海面コースティクス"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Checkbox(L("Enable", "有効"), &is_enable_);

        ImGui::BeginDisabled(!is_enable_);

        // コースティクスの色と強度を調整する
        if (ImGui::TreeNodeEx(L("Parameters", "パラメータ"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::ColorEdit3(L("Caustics Color", "コースティクスの色"), &data->caustics_color.x);
            ImGui::SliderFloat(L("Caustics Intensity", "コースティクスの強度"), &data->intensity, 0.01f, 5.0f);

            ImGui::Separator();

            // 乱流による集光模様の調整
            ImGui::Text(L("Turbulence", "乱流"));
            ImGui::SliderFloat2(L("Turbulence Range", "乱流の範囲"), &data->turbulence_range.x, 0.0f, 1.0f);

            ImGui::Separator();

            // 波面の曲率による集光の調整
            ImGui::Text(L("Focus", "集光"));
            ImGui::SliderFloat(L("Curvature Scale", "曲率スケール"), &data->curvature_scale, 0.0f, 3.0f);
            ImGui::SliderFloat(L("Focus Power", "集光の強さ"), &data->focus_power, 0.1f, 5.0f);
            ImGui::SliderFloat(L("Focus Multiplier", "集光倍率"), &data->focus_multiplier, 1.0f, 10.0f);

            ImGui::Separator();

            // 太陽光と集光のコントラストの調整
            ImGui::Text(L("Lighting", "ライティング"));
            ImGui::SliderFloat(L("Sun Power", "太陽光の強さ"), &data->sun_power, 0.1f, 5.0f);
            ImGui::SliderFloat(L("Intensity Power", "強度の補正"), &data->intensity_power, 0.1f, 5.0f);
            ImGui::SliderFloat(L("Depth Fade Distance", "深度による減衰距離"), &data->depth_fade_distance, 0.1f, 50.0f);

            ImGui::TreePop();
        }

        ImGui::EndDisabled();

        if (ImGui::TreeNodeEx(L("Ocean Caustics Texture", "コースティクステクスチャ"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGuiHelper::ShowTextureFit(output_frame_buffer_->GetColorBuffer()->GetShaderResourceView());

            ImGui::TreePop();
        }
    }

    ImGui::PopID();
}
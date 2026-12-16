#include "exponential_height_fog.h"

#include <imgui.h>

#include "engine/core/graphics.h"
#include "engine/resource/buffer/constants_buffer.h"
#include "engine/system/utility/d3d11_helper.h"

#include "demo/environment_system/environment_system.h"

ExponentialHeightFog::ExponentialHeightFog(ID3D11Device* device, UINT width, UINT height,
                                           EnvironmentSystem* environment_system)
    : PostEffect(PostEffectType::Chain), environment_system_(environment_system)
{
    // フォグの適用結果を保存するフレームバッファ
    output_frame_buffer_ = std::make_unique<FrameBuffer>(device, width, height, false);

    // フォグのパラメータをGPUに渡す定数バッファ
    fog_cb_ = std::make_unique<ConstantBuffer<FogConstants>>(device);
}

ExponentialHeightFog::~ExponentialHeightFog()
{
    environment_system_ = nullptr;
}

void ExponentialHeightFog::Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad)
{
    if (!is_enable_)
        return;

    auto* dc = rc.immediate_context;

    fog_cb_->GetData()->fog_density = environment_system_->GetFogAmount();
    fog_cb_->UpdateBuffer(dc, POST_PROCESS_CB_SLOT);

    ID3D11ShaderResourceView* srvs[] = {
        rc.resources.scene_color,
        rc.resources.scene_depth,
    };

    dc->PSSetShaderResources(0, _countof(srvs), srvs);

    output_frame_buffer_->Clear(dc, 0, 0, 0, 0);
    output_frame_buffer_->Activate(dc);

    fullscreen_quad->Blit(dc, srvs, 0, _countof(srvs), "exponential_height_fog_ps");

    output_frame_buffer_->Deactivate(dc);

    D3D11Helper::ReleasePSSrvs(dc, 0, _countof(srvs));
}

void ExponentialHeightFog::DrawGUI()
{
    using namespace ImGuiHelper;


    ImGui::PushID("Exponential Height Fog");

    if (ImGui::CollapsingHeader(L("Exponential Height Fog", "フォグ"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        auto* data = fog_cb_->GetData();
        
        ImGui::Checkbox(L("Enable", "有効化"), &is_enable_);
        ImGui::BeginDisabled(!is_enable_);

        ImGui::ColorEdit3(L("Fog Tint", "フォグの色味(空の色に乗算)"), &data->fog_tint.x);
        ImGui::DragFloat(L("Height Fallout", "フォグの高度減衰"), &data->height_fallout, 0.01f, 0.0f, 1.0f);
        ImGui::DragFloat(L("Fog Height", "フォグの基準高度"), &data->fog_height, 0.1f, -1000.0f, 1000.0f);
        ImGui::DragFloat(L("Max Opacity", "フォグの最大不透明度"), &data->max_opacity, 0.01f, 0.0f, 1.0f);
        ImGui::DragFloat(L("Start Distance", "フォグ開始距離"), &data->start_distance, 0.1f, 0.0f, 10000.0f);
        ImGui::DragFloat(L("Cutoff Distance", "フォグの最大適用距離"), &data->cutoff_distance, 1.0f, 0.0f, 100000.0f);
        ImGui::DragFloat(L("Sky Color Influence", "空の色の反映率"), &data->sky_color_blend, 0.01f, 0.0f, 1.0f);
        ImGui::DragFloat(L("Horizon Pull", "視線の地平線寄せ率"), &data->horizon_flatten, 0.01f, 0.0f, 1.0f);

        ShowTextureFit(L("Fog Scene Texture", "フォグ適用後のテクスチャ"),
                       output_frame_buffer_->GetColorBuffer()->GetShaderResourceView());

        ImGui::EndDisabled();
    }

    // GUIのIDを元に戻す
    ImGui::PopID();
}
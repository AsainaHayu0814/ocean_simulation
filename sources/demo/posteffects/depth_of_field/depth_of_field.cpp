#include "depth_of_field.h"

#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/buffer/framebuffer.h"

#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/misc.h"

#include "engine/renderer/fullscreen_quad.h"
#include "engine/renderer/render_context.h"

DepthOfField::DepthOfField(ID3D11Device* device, uint32_t width, uint32_t height) : PostEffect(PostEffectType::Chain)
{
    // 定数バッファを生成
    dof_cb_ = std::make_unique<ConstantBuffer<DepthOfFieldConstants>>(device);

    // 被写界深度の適用結果を保存するフレームバッファ
    output_frame_buffer_ = std::make_unique<FrameBuffer>(device, width, height);
}

DepthOfField::~DepthOfField() {}

// ピントの距離に応じたぼかしを適用する ----------------------
//
// rc             : 描画に必要なリソースやデバイスコンテキスト
// fullscreen_quad: フルスクリーンクアッド
//----------------------------------------------------------
void DepthOfField::Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad)
{
    // 被写界深度が無効な場合は処理を行わない
    if (!is_enable_)
    {
        return;
    }

    auto* dc = rc.immediate_context;

    dof_cb_->UpdateBuffer(dc, POST_PROCESS_CB_SLOT);

    output_frame_buffer_->Clear(dc, 0, 0, 0, 0);
    output_frame_buffer_->Activate(dc);

    // 被写界深度の計算に使用する入力テクスチャ -------------------
    //
    // scene_color : シーンのカラー
    // scene_depth : シーンの深度
    // ocean_normal: 海面の法線
    // ocean_fft   : 海面の変位情報
    // ocean_depth : 海面の深度
    //----------------------------------------------------------
    ID3D11ShaderResourceView* srvs[] = {
        rc.resources.scene_color, rc.resources.scene_depth, rc.resources.ocean_normal,
        rc.resources.ocean_fft,   rc.resources.ocean_depth,
    };

    fullscreen_quad->Blit(dc, srvs, 0, _countof(srvs), "depth_of_field_ps");

    output_frame_buffer_->Deactivate(dc);
    D3D11Helper::ReleasePSSrvs(dc);
}

void DepthOfField::DrawGUI()
{
    using namespace ImGuiHelper;

    ImGui::PushID("Depth of Field");

    if (ImGui::CollapsingHeader(L("Depth of Field", "被写界深度 (Depth of Field)"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        auto* data = dof_cb_->GetData();

        // 被写界深度の有効・無効を切り替える
        ImGui::Checkbox(L("Enable", "有効"), &is_enable_);

        // 被写界深度のパラメータを設定する
        if (ImGui::TreeNodeEx(L("Parameters", "パラメータ"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::SliderFloat(L("Focus Distance", "フォーカス距離"), &data->focus_distance, 1.0f, 300.0f, "%.1f m");
            ImGui::SliderFloat(L("Focal Length", "焦点距離"), &data->focal_length, 10.0f, 200.0f, "%.1f mm");
            ImGui::SliderFloat(L("F-Stop", "F値"), &data->f_stop, 1.0f, 22.0f, "%.1f");
            ImGui::SliderFloat(L("Blur Amount", "ぼかし強度"), &data->blur_amount, 0.0f, 4.0f, "%.2f");
            ImGui::SliderFloat(L("Max Blur Radius", "最大ぼかし半径"), &data->max_blur_radius, 0.0f, 32.0f, "%.1f px");
            ImGui::SliderFloat(L("Near Plane", "ニアクリップ面"), &data->near_plane, 0.1f, 10.0f, "%.3f");
            ImGui::SliderFloat(L("Far Plane", "ファークリップ面"), &data->far_plane, 10.0f, 500.0f, "%.1f");

            ImGui::TreePop();
        }

        // 被写界深度の処理結果をテクスチャで確認する
        if (ImGui::TreeNodeEx(L("Depth of Field Texture", "被写界深度テクスチャ"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ShowTextureFit(output_frame_buffer_->GetColorBuffer()->GetShaderResourceView());

            ImGui::TreePop();
        }
    }

    ImGui::PopID();
}
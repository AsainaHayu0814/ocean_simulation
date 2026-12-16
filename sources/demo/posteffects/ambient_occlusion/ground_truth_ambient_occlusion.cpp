#include "ground_truth_ambient_occlusion.h"

#include "engine/renderer/fullscreen_quad.h"

#include "engine/core/graphics.h"

#include "engine/resource/buffer/framebuffer.h"
#include "engine/resource/buffer/constants_buffer.h"

#include "engine/system/utility/misc.h"
#include "engine/system/utility/imgui_helper.h"
#include "engine/system/gpu_timer/gpu_timer.h"

GTAO::GTAO(ID3D11Device* device, uint32_t width, uint32_t height) : PostEffect(PostEffectType::Standalone)
{
    ID3D11DeviceContext* immediate_context = Graphics::Instance().GetDeviceContext();

    // GTAOの最終出力先を作成
    output_frame_buffer_ = std::make_unique<FrameBuffer>(device, width, height, false);

    // GTAOの計算結果を保存するフレームバッファを作成
    gtao_buffer_ = std::make_unique<FrameBuffer>(device, width, height, false);

    // X方向のブラー結果を保存するフレームバッファを作成
    gtao_blur_buffer_ = std::make_unique<FrameBuffer>(device, width, height, false);

    // 定数バッファを作成
    gtao_cb_ = std::make_unique<ConstantBuffer<GroundTruthAmbientOcclusionConstants>>(device);
}

GTAO::~GTAO() {}

// 法線と深度からAOを生成し、X方向とY方向にブラーを適用する -----
//
// rc             : 描画に必要なリソースやデバイスコンテキスト
// fullscreen_quad: ポストエフェクトの描画に使用するフルスクリーンクアッド
//----------------------------------------------------------
void GTAO::Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad)
{
    auto& profiler = Graphics::Instance().GetGpuProfiler();
    auto* dc = rc.immediate_context;

    if (!is_enable_)
    {
        output_frame_buffer_->Clear(dc, 1, 1, 1, 1);
        return;
    }

    // GTAOの入力テクスチャを設定 -------------------------------
    // シーンの法線と深度をシェーダーに渡す
    //
    // scene_normal : シーンの法線テクスチャ
    // scene_depth  : シーンの深度テクスチャ
    //----------------------------------------------------------
    ID3D11ShaderResourceView* srvs[] = {
        rc.resources.scene_normal,
        rc.resources.scene_depth,
    };

    // GTAOのパラメータを定数バッファに転送
    // CPU側で設定したGTAOのパラメータをGPUから参照できるようにする
    gtao_cb_->UpdateBuffer(dc, POST_PROCESS_CB_SLOT);

    // GTAOの生成
    // 法線と深度を使用して、周囲の遮蔽度を計算する
    gtao_buffer_->Clear(dc, 1, 1, 1, 1);
    gtao_buffer_->Activate(dc);

    {
        GPU_EVENT(profiler, "GTAO Generate");
        fullscreen_quad->Blit(dc, srvs, 0, _countof(srvs), "ground_truth_ambient_occlusion_ps");
    }
    gtao_buffer_->Deactivate(dc);

    // X方向のブラー -------------------------------------------
    // GTAOの結果を水平方向にぼかし、ノイズや細かなムラを軽減する
    //
    // gtao_buffer : GTAOの計算結果
    // scene_normal: シーンの法線テクスチャ
    // scene_depth : シーンの深度テクスチャ
    //----------------------------------------------------------
    ID3D11ShaderResourceView* blur_x_srvs[] = {
        gtao_buffer_->GetColorBuffer()->GetShaderResourceView(),
        rc.resources.scene_normal,
        rc.resources.scene_depth,
    };

    gtao_blur_buffer_->Clear(dc, 1, 1, 1, 1);
    gtao_blur_buffer_->Activate(dc);

    {
        GPU_EVENT(profiler, "GTAO Blur X");
        fullscreen_quad->Blit(dc, blur_x_srvs, 0, _countof(blur_x_srvs), "ground_truth_ambient_occlusion_blur_x_ps");
    }
    gtao_blur_buffer_->Deactivate(dc);

    // Y方向のブラー -------------------------------------------
    // X方向のブラー結果に対して、垂直方向のブラーを適用する
    //
    // gtao_blur_buffer : X方向のブラー結果
    // scene_normal    : シーンの法線テクスチャ
    // scene_depth     : シーンの深度テクスチャ
    //----------------------------------------------------------
    ID3D11ShaderResourceView* blur_y_srvs[] = {
        gtao_blur_buffer_->GetColorBuffer()->GetShaderResourceView(),
        rc.resources.scene_normal,
        rc.resources.scene_depth,
    };

    output_frame_buffer_->Clear(dc, 1, 1, 1, 1);
    output_frame_buffer_->Activate(dc);

    {
        GPU_EVENT(profiler, "GTAO Blur Y");
        fullscreen_quad->Blit(dc, blur_y_srvs, 0, _countof(blur_y_srvs), "ground_truth_ambient_occlusion_blur_y_ps");
    }
    output_frame_buffer_->Deactivate(dc);
}

void GTAO::DrawGUI()
{
    using namespace ImGuiHelper;

    ImGui::PushID("GTAO");

    // GTAOの設定項目を表示
    if (ImGui::CollapsingHeader(L("Ground Truth Ambient Occlusion", "アンビエントオクルージョン(GTAO)"),
                                ImGuiTreeNodeFlags_DefaultOpen))
    {
        auto* data = gtao_cb_->GetData();

        ImGui::Checkbox(L("Enable", "有効化"), &is_enable_);
        ImGui::BeginDisabled(!is_enable_);

        if (ImGui::TreeNodeEx(L("Parameters", "パラメータ"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::SliderFloat(L("Radius", "半径"), &data->radius, 0.01f, 2.00f, "%.3f");
            ImGui::SliderFloat(L("Power", "強度"), &data->power, 0.0f, 10.01f, "%.4f");

            ImGui::TreePop();
        }

        ImGui::EndDisabled();

        if (ImGui::TreeNodeEx(L("GTAO Texture", "GTAOテクスチャ"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGuiHelper::ShowTextureFit(output_frame_buffer_->GetColorBuffer()->GetShaderResourceView());

            ImGui::TreePop();
        }
    }

    // GUIのIDを元に戻す
    ImGui::PopID();
}
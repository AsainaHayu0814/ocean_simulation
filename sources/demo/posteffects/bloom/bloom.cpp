#include "bloom.h"

#include <vector>
#include <imgui.h>

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"

#include "engine/resource/buffer/framebuffer.h"
#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/shader.h"

#include "engine/system/utility/imgui_helper.h"
#include "engine/system/utility/misc.h"

#include "engine/renderer/fullscreen_quad.h"
#include "engine/renderer/render_context.h"

Bloom::Bloom(ID3D11Device* device, uint32_t width, uint32_t height) : PostEffect(PostEffectType::Chain)
{
    ID3D11DeviceContext* immediate_context = Graphics::Instance().GetDeviceContext();

    // 最終出力用フレームバッファ
    output_frame_buffer_ = std::make_unique<FrameBuffer>(device, width, height, false);

    // 輝度抽出とアップサンプリングの結果を保存するフレームバッファ
    glow_extraction = std::make_unique<FrameBuffer>(device, width, height, false);

    // ダウンサンプリングの各段階で使用するフレームバッファを生成
    for (size_t downsampled_index = 0; downsampled_index < downsampled_count; ++downsampled_index)
    {
        // 各段階の解像度は前の段階の半分にする
        gaussian_blur[downsampled_index][0] =
            std::make_unique<FrameBuffer>(device, width >> downsampled_index, height >> downsampled_index, false);

        gaussian_blur[downsampled_index][1] =
            std::make_unique<FrameBuffer>(device, width >> downsampled_index, height >> downsampled_index, false);
    }

    // 定数バッファを生成
    bloom_cb_ = std::make_unique<ConstantBuffer<BloomConstants>>(device);
}

Bloom::~Bloom() {}

// Bloomの実行 ---------------------------------------------
// 輝度抽出、ダウンサンプリング、ブラー、アップサンプリングを行い、
// 元のシーンに発光成分を加算する
//
// rc             : 描画に必要なリソースやデバイスコンテキスト
// fullscreen_quad: フルスクリーンクアッド
//----------------------------------------------------------
void Bloom::Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad)
{
    // 描画状態を設定
    RenderState* render_state = Graphics::Instance().GetRenderState();
    render_state->SetBlendState(RenderState::BlendState::NONE);
    render_state->SetDepthStencilState(RenderState::DepthState::DISABLED);
    render_state->SetRasterizerState(RenderState::RasterizerState::SOLID_CULL_NONE);

    auto* dc = rc.immediate_context;

    // Bloomのパラメータを定数バッファに転送
    bloom_cb_->UpdateBuffer(dc, POST_PROCESS_CB_SLOT);

    // 輝度抽出に使用する入力テクスチャ
    ID3D11ShaderResourceView* srvs[] = {
        rc.resources.scene_color,
        rc.resources.scene_depth,
    };

    // 現在のピクセルシェーダーのリソースバインド状態を保存
    ID3D11ShaderResourceView* null_shader_resource_view{};
    ID3D11ShaderResourceView* cached_shader_resource_views[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
    dc->PSGetShaderResources(0, downsampled_count, cached_shader_resource_views);

    // 輝度抽出 ------------------------------------------------
    // シーンから一定以上の輝度を持つ部分を抽出する
    //----------------------------------------------------------
    glow_extraction->Clear(dc, 0, 0, 0, 1);
    glow_extraction->Activate(dc);
    fullscreen_quad->Blit(dc, srvs, 0, _countof(srvs), "glow_extraction_ps");
    glow_extraction->Deactivate(dc);

    // 出力先と入力テクスチャの競合を防ぐため、SRVのバインドを解除
    dc->PSSetShaderResources(0, 1, &null_shader_resource_view);

    // 最初のダウンサンプリング ----------------------------------
    // 輝度抽出結果を縮小し、ブラー処理の入力画像を生成する
    //----------------------------------------------------------
    gaussian_blur[0][0]->Clear(dc, 0, 0, 0, 1);
    gaussian_blur[0][0]->Activate(dc);
    fullscreen_quad->Blit(dc, glow_extraction->GetColorBuffer()->GetShaderResourceViewAddress(), 0, 1,
                          "gaussian_blur_downsampling_ps");
    gaussian_blur[0][0]->Deactivate(dc);

    dc->PSSetShaderResources(0, 1, &null_shader_resource_view);


    // 最初のガウシアンブラー -----------------------------------
    // 水平方向と垂直方向に分けてブラーを適用する
    //----------------------------------------------------------

    // 水平方向のブラー
    gaussian_blur[0][1]->Clear(dc, 0, 0, 0, 1);
    gaussian_blur[0][1]->Activate(dc);
    fullscreen_quad->Blit(dc, gaussian_blur[0][0]->GetColorBuffer()->GetShaderResourceViewAddress(), 0, 1,
                          "gaussian_blur_horizontal_ps");
    gaussian_blur[0][1]->Deactivate(dc);

    dc->PSSetShaderResources(0, 1, &null_shader_resource_view);

    // 垂直方向のブラー
    gaussian_blur[0][0]->Clear(dc, 0, 0, 0, 1);
    gaussian_blur[0][0]->Activate(dc);
    fullscreen_quad->Blit(dc, gaussian_blur[0][1]->GetColorBuffer()->GetShaderResourceViewAddress(), 0, 1,
                          "gaussian_blur_vertical_ps");
    gaussian_blur[0][0]->Deactivate(dc);

    dc->PSSetShaderResources(0, 1, &null_shader_resource_view);

    // ダウンサンプリングとガウシアンブラー -----------------------
    // 解像度を段階的に下げながら、各段階でブラーを適用する
    //----------------------------------------------------------
    for (size_t downsampled_index = 1; downsampled_index < downsampled_count; ++downsampled_index)
    {
        // 1段階前の画像を縮小する
        gaussian_blur[downsampled_index][0]->Clear(dc, 0, 0, 0, 1);
        gaussian_blur[downsampled_index][0]->Activate(dc);
        fullscreen_quad->Blit(dc,
                              gaussian_blur[downsampled_index - 1][0]->GetColorBuffer()->GetShaderResourceViewAddress(),
                              0, 1, "gaussian_blur_downsampling_ps");
        gaussian_blur[downsampled_index][0]->Deactivate(dc);

        dc->PSSetShaderResources(0, 1, &null_shader_resource_view);

        // 水平方向のブラー
        gaussian_blur[downsampled_index][1]->Clear(dc, 0, 0, 0, 1);
        gaussian_blur[downsampled_index][1]->Activate(dc);
        fullscreen_quad->Blit(dc, gaussian_blur[downsampled_index][0]->GetColorBuffer()->GetShaderResourceViewAddress(),
                              0, 1, "gaussian_blur_horizontal_ps");
        gaussian_blur[downsampled_index][1]->Deactivate(dc);

        dc->PSSetShaderResources(0, 1, &null_shader_resource_view);

        // 垂直方向のブラー
        gaussian_blur[downsampled_index][0]->Clear(dc, 0, 0, 0, 1);
        gaussian_blur[downsampled_index][0]->Activate(dc);
        fullscreen_quad->Blit(dc, gaussian_blur[downsampled_index][1]->GetColorBuffer()->GetShaderResourceViewAddress(),
                              0, 1, "gaussian_blur_vertical_ps");
        gaussian_blur[downsampled_index][0]->Deactivate(dc);

        dc->PSSetShaderResources(0, 1, &null_shader_resource_view);
    }

    // アップサンプリング ---------------------------------------
    // 各解像度で生成したブラー結果を合成し、元の解像度に戻す
    //----------------------------------------------------------
    glow_extraction->Clear(dc, 0, 0, 0, 1);
    glow_extraction->Activate(dc);
    {
        // 各段階のブラー結果をシェーダーに渡す
        std::vector<ID3D11ShaderResourceView*> shader_resource_views;
        for (size_t downsampled_index = 0; downsampled_index < downsampled_count; ++downsampled_index)
        {
            shader_resource_views.push_back(
                gaussian_blur[downsampled_index][0]->GetColorBuffer()->GetShaderResourceView());
        }

        // 複数の解像度の画像を合成しながらアップサンプリングする
        fullscreen_quad->Blit(dc, shader_resource_views.data(), 0, downsampled_count, "gaussian_blur_upsampling_ps");
    }
    glow_extraction->Deactivate(dc);

    dc->PSSetShaderResources(0, 1, &null_shader_resource_view);

    // 最終合成
    // 元のシーン画像にアップサンプリングした発光成分を加算する
    output_frame_buffer_->Clear(dc, 0, 0, 0, 1);
    output_frame_buffer_->Activate(dc);
    {
        // 元のシーン画像とBloomの結果を入力する
        ID3D11ShaderResourceView* shader_resource_views[2] =
        {
            rc.resources.scene_color,                                                           
            glow_extraction->GetColorBuffer()->GetShaderResourceView()
        };

        // シーン画像に発光成分を合成する
        fullscreen_quad->Blit(dc, shader_resource_views, 0, 2, "bloom_final_ps");
    }
    output_frame_buffer_->Deactivate(dc);

    dc->PSSetShaderResources(0, downsampled_count, cached_shader_resource_views);
    for (ID3D11ShaderResourceView* cached_shader_resource_view : cached_shader_resource_views)
    {
        if (cached_shader_resource_view)
            cached_shader_resource_view->Release();
    }
}

void Bloom::DrawGUI()
{
    using namespace ImGuiHelper;

    // Bloomの設定項目を表示
    if (ImGui::CollapsingHeader(L("Bloom", "ブルーム"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        auto* data = bloom_cb_->GetData();

        // Bloomのパラメータを操作
        if (ImGui::TreeNodeEx(L("Bloom Settings", "設定"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            // Bloomの有効・無効を切り替える
            ImGui::Checkbox(L("Enable", "有効化"), &is_enable_);

            // Bloomの対象として抽出する輝度の閾値
            ImGui::DragFloat(L("Extraction Threshold", "抽出しきい値"), &data->extraction_threshold, 0.01f, 0.0f, 1.0f);

            // Bloomの発光強度
            ImGui::DragFloat(L("Intensity", "強度"), &data->intensity, 0.01f, 0.0f, 5.0f);

            ImGui::TreePop();
        }

        // Bloomの処理結果をテクスチャで確認
        if (ImGui::TreeNodeEx(L("Bloom Textures", "テクスチャ"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ShowTextureFit(L("Glow Extraction", "輝度抽出"),
                           glow_extraction->GetColorBuffer()->GetShaderResourceView());

            ShowTextureFit(L("Final Bloom", "最終ブルーム"),
                           output_frame_buffer_->GetColorBuffer()->GetShaderResourceView());

            ImGui::TreePop();
        }
    }
}
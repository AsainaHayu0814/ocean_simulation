#include "tone_mapping.h"

#include <imgui.h>

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"

#include "engine/resource/buffer/constants_buffer.h"

#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/imgui_helper.h"

#include "engine/renderer/fullscreen_quad.h"


ToneMapping::ToneMapping(ID3D11Device* device, uint32_t width, uint32_t height) : PostEffect(PostEffectType::Chain)
{
    ID3D11DeviceContext* immediate_context = Graphics::Instance().GetDeviceContext();

    // トーンマッピング後の出力先を作成する
    output_frame_buffer_ = std::make_unique<FrameBuffer>(device, width, height, false);

    // 定数バッファを作成する
    tonemap_cb_ = std::make_unique<ConstantBuffer<ToneMappingConstants>>(device);
}

ToneMapping::~ToneMapping() {}

void ToneMapping::Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad)
{
    // ポストエフェクト用のレンダーステートを設定する
    RenderState* rs = Graphics::Instance().GetRenderState();
    auto* dc = rc.immediate_context;

    rs->SetBlendState(RenderState::BlendState::NONE);
    rs->SetDepthStencilState(RenderState::DepthState::DISABLED);
    rs->SetRasterizerState(RenderState::RasterizerState::SOLID_CULL_NONE);

    tonemap_cb_->UpdateBuffer(dc, POST_PROCESS_CB_SLOT);

    ID3D11ShaderResourceView* srvs[] = {
        rc.resources.scene_color,
    };

    output_frame_buffer_->Clear(dc, 0, 0, 0, 1);
    output_frame_buffer_->Activate(dc);

    fullscreen_quad->Blit(dc, srvs, 0, _countof(srvs), "tone_mapping_ps");

    output_frame_buffer_->Deactivate(dc);
}

void ToneMapping::DrawGUI()
{
    using namespace ImGuiHelper;

    auto* data = tonemap_cb_->GetData();

    if (ImGui::CollapsingHeader(L("Tone Mapping", "トーンマッピング"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        // トーンマッピングの方式を選択する
        const char* items[]{L("Linear", "リニア"), "Reinhard", "ACES",    "Uncharted2", "Filmic",
                            "Luma Reinhard",       "AgX",      "Uchimura"};

        // 方式、露出、ガンマを設定する
        ImGui::Combo(L("Type", "方式"), &data->tone_map_type, items, IM_ARRAYSIZE(items));
        ImGui::SliderFloat(L("Exposure", "露出"), &data->exposure, 0.01f, 10.0f);
        ImGui::SliderFloat(L("Gamma", "ガンマ"), &data->gamma, 1.0f, 3.0f);

        ImGuiHelper::ShowTextureFit(output_frame_buffer_->GetColorBuffer()->GetShaderResourceView());
    }
}
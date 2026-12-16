#include "fxaa.h"

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"

FXAA::FXAA(ID3D11Device* device, float width, float height) : PostEffect(PostEffectType::Chain)
{
    // FXAAの適用結果を保存するフレームバッファ
    output_frame_buffer_ = std::make_unique<FrameBuffer>(device, width, height, false);
}

FXAA::~FXAA() {}

void FXAA::Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad)
{
    if (!is_enable_)
        return;

    auto* dc = rc.immediate_context;
    auto* rs = Graphics::Instance().GetRenderState();

    // FXAAの描画に使用するレンダーステートを設定
    rs->SetRenderState(RenderState::BlendState::NONE, RenderState::DepthState::DISABLED,
                       RenderState::RasterizerState::SOLID_CULL_NONE);

    ID3D11ShaderResourceView* srvs[] = {rc.resources.scene_color};

    output_frame_buffer_->Clear(dc, 0, 0, 0, 0);
    output_frame_buffer_->Activate(dc);

    fullscreen_quad->Blit(dc, srvs, 0, _countof(srvs), "fxaa_ps");

    output_frame_buffer_->Deactivate(dc);
}

void FXAA::DrawGUI()
{
    using namespace ImGuiHelper;

    // FXAAの設定項目を表示
    if (ImGui::CollapsingHeader("FXAA", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Checkbox(L("Enabled", "有効化"), &is_enable_);
    }
}
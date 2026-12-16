#include "static_model_renderer.h"

#include "engine/object/game_object.h"
#include "engine/renderer/render_context.h"

#include <imgui.h>
#include "engine/editor/editor_gui.h"

StaticModelRenderer::StaticModelRenderer(
    ID3D11Device* device,
    const std::string& filename,
    const char* name)
{
    model_ = std::make_unique<static_batch::StaticBatchModel>(
        device,
        filename,
        name);
}

void StaticModelRenderer::Update(float elapsed_time)
{
    if (!model_ || !GetGameObject())
        return;

    const auto& source = GetGameObject()->GetTransform();
    auto& destination = model_->GetTransform();

    destination.SetPosition(source.GetPosition());
    destination.SetRotation(source.GetRotation());
    destination.SetScale(source.GetScale());
    destination.SetScaleFactor(source.GetScaleFactor());

    model_->UpdateTransform();
}

void StaticModelRenderer::RenderShadow(
    const RenderContext& rc)
{
    if (!IsEnabled())
        return;

    if (model_)
        model_->RenderShadow(rc);
}

void StaticModelRenderer::RenderGBuffer(
    const RenderContext& rc)
{
    if (!IsEnabled())
        return;

    if (model_)
        model_->RenderGBuffer(rc);
}

void StaticModelRenderer::RenderForward(
    const RenderContext& rc)
{
    if (!IsEnabled())
        return;

    if (model_)
        model_->RenderForward(rc);
}

void StaticModelRenderer::RenderTransparent(const RenderContext& rc)
{
    if (!IsEnabled())
        return;

    if (model_)
        model_->RenderTransparent(rc);
}

void StaticModelRenderer::DrawInspector()
{
    // Position / Rotation / Scale live in the GameObject's Transform
    // (this component copies it every Update).
    ImGui::TextDisabled("%s",
                        EditorGui::T("No editable properties", "編集できる項目はありません"));
}

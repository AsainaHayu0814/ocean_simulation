#include "skinned_model_renderer.h"

#include "engine/object/game_object.h"
#include "engine/renderer/render_context.h"

#include <imgui.h>
#include "engine/editor/editor_gui.h"

using namespace DirectX;

SkinnedModelRenderer::SkinnedModelRenderer(
    ID3D11Device* device,
    const std::string& filename,
    const char* name)
{
    model_ = std::make_unique<skinned_batch::SkinnedBatchModel>(
        device,
        filename,
        name);
}

void SkinnedModelRenderer::Update(float elapsed_time)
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
    UpdateAnimation(elapsed_time);
}

void SkinnedModelRenderer::UpdateAnimation(float elapsed_time)
{
    if (model_)
        model_->UpdateAnimation(elapsed_time);
}

void SkinnedModelRenderer::RenderShadow(
    const RenderContext& rc)
{
    if (!IsEnabled())
        return;

    if (model_)
        model_->RenderShadow(rc);
}

void SkinnedModelRenderer::RenderGBuffer(
    const RenderContext& rc)
{
    if (!IsEnabled())
        return;

    if (model_)
        model_->RenderGBuffer(rc);
}

void SkinnedModelRenderer::RenderForward(
    const RenderContext& rc)
{
    if (!IsEnabled())
        return;

    if (model_)
        model_->RenderForward(rc);
}

void SkinnedModelRenderer::DrawInspector()
{
    // Position / Rotation / Scale live in the GameObject's Transform
    // (this component copies it every Update).
    if (!model_)
        return;

    if (ImGui::Button(EditorGui::T("Play", "再生")))
        PlayAnimation();

    ImGui::SameLine();

    if (ImGui::Button(EditorGui::T("Stop", "停止")))
        StopAnimation();
}

void SkinnedModelRenderer::PlayAnimation()
{
    // 再生するアニメーション番号が決まった段階で実装する
}

void SkinnedModelRenderer::StopAnimation()
{
    if (model_)
        model_->StopAnimation();
}

void SkinnedModelRenderer::SetAnimationSpeed()
{
    // 速度を引数で受け取る API に変更する段階で実装する
}

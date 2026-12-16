#ifndef SKINNED_MODEL_RENDERER_COMPONENT_H_
#define SKINNED_MODEL_RENDERER_COMPONENT_H_

#include <d3d11.h>
#include <memory>
#include <string>

#include "engine/component/component.h"
#include "engine/renderer/irenderable.h"
#include "engine/editor/editor_gui.h"
#include "engine/model/skinned_batch/skinned_batch_model.h"
#include "engine/editor/ieditor_inspectable.h"

struct RenderContext;

class SkinnedModelRenderer
    : public Component,
      public IRenderable,
      public IEditorInspectable
{
public:
    SkinnedModelRenderer(
        ID3D11Device* device,
        const std::string& filename,
        const char* name);

    void Update(float elapsed_time) override;

    void RenderShadow(const RenderContext& rc) override;
    void RenderGBuffer(const RenderContext& rc) override;
    void RenderForward(const RenderContext& rc) override;

    const char* GetInspectorName() const override
    {
        return "Skinned Model Renderer";
    }
    void DrawInspector() override;

    void UpdateAnimation(float elapsed_time);
    void PlayAnimation();
    void StopAnimation();
    void SetAnimationSpeed();

private:
    std::unique_ptr<skinned_batch::SkinnedBatchModel> model_;
};

#endif // !SKINNED_MODEL_RENDERER_COMPONENT_H_

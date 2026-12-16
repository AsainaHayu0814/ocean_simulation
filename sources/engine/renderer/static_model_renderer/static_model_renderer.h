#ifndef STATIC_MODEL_RENDERER_COMPONENT_H_
#define STATIC_MODEL_RENDERER_COMPONENT_H_

#include <d3d11.h>
#include <memory>
#include <string>

#include "engine/component/component.h"
#include "engine/renderer/irenderable.h"
#include "engine/editor/editor_gui.h"
#include "engine/model/static_batch/static_batch_model.h"
#include "engine/editor/ieditor_inspectable.h"

struct RenderContext;

class StaticModelRenderer
    : public Component,
      public IRenderable,
      public IEditorInspectable
{
public:
    StaticModelRenderer(
        ID3D11Device* device,
        const std::string& filename,
        const char* name);

    void Update(float elapsed_time) override;

    void RenderShadow(const RenderContext& rc) override;
    void RenderGBuffer(const RenderContext& rc) override;
    void RenderForward(const RenderContext& rc) override;
    void RenderTransparent(const RenderContext& rc) override;

    const char* GetInspectorName() const override
    {
        return "Static Model Renderer";
    }
    void DrawInspector() override;

private:
    std::unique_ptr<static_batch::StaticBatchModel> model_;
};

#endif // !STATIC_MODEL_RENDERER_COMPONENT_H_

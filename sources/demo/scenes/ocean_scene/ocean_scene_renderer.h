#ifndef OCEAN_SCENE_RENDERER_H_
#define OCEAN_SCENE_RENDERER_H_

#include <d3d11.h>
#include <memory>

#include "engine/renderer/render_context.h"
#include "engine/resource/buffer/constants_buffer.h"
#include "engine/scene/scene_constants.h"
#include "engine/editor/ieditor_inspectable.h"

class OceanSystem;
class EnvironmentMap;
class GeometryBuffer;
class OceanGeometryBuffer;
class CascadedShadowMaps;
class FrameBuffer;
class PostEffectManager;
class FullscreenQuad;
class ShapeRenderer;
class RenderList;
class EnvironmentSystem;

class OceanSceneRenderer : public IEditorInspectable
{
public:
    OceanSceneRenderer(ID3D11Device* device, float width, float height,
                       EnvironmentSystem* environment_system);

    ~OceanSceneRenderer();

    OceanSceneRenderer(const OceanSceneRenderer&) = delete;
    OceanSceneRenderer& operator=(const OceanSceneRenderer&) = delete;

    void Render(RenderContext& rc, OceanSystem* ocean_system, const RenderList& scene);

    const char* GetInspectorName() const override
    {
        return "Ocean Renderer";
    }

    void DrawInspector() override;

    void DrawDemoGUI();

private:
    void CreateRenderTargets(ID3D11Device* device, float width, float height);
    void CreatePostEffects(ID3D11Device* device, float width, float height, EnvironmentSystem* environment_system);

    void UpdateSceneConstants(const RenderContext& rc);

    void RenderShadowPass(RenderContext& rc, const RenderList& scene);
    void RenderGeometryPass(RenderContext& rc, OceanSystem* ocean_system, const RenderList& scene);
    void RenderOceanGBufferPass(RenderContext& rc, OceanSystem* ocean_system);
    void RenderSceneGBufferPass(RenderContext& rc, const RenderList& scene);
    void RenderAmbientOcclusionPass(RenderContext& rc);
    void RenderLightingPass(RenderContext& rc);
    void RenderCausticsPass(RenderContext& rc);
    void RenderSSRPass(RenderContext& rc);
    void RenderDepthCompositePass(RenderContext& rc);
    void RenderCloudPass(RenderContext& rc);
    void RenderFinalPass(RenderContext& rc, OceanSystem* ocean_system, const RenderList& scene);
    void PostProcessPass(RenderContext& rc);
    void RenderPresentPass(const RenderContext& rc);

private:
    EnvironmentSystem* environment_system_;

    std::unique_ptr<ConstantBuffer<SceneConstants>> scene_cb_;

    std::unique_ptr<EnvironmentMap> environment_map_;
    std::unique_ptr<GeometryBuffer> geometry_buffer_;
    std::unique_ptr<OceanGeometryBuffer> ocean_geometry_buffer_;
    std::unique_ptr<CascadedShadowMaps> cascaded_shadowmaps_;
    std::unique_ptr<FrameBuffer> lighting_buffer_;
    std::unique_ptr<FrameBuffer> depth_composite_buffer_;
    std::unique_ptr<FrameBuffer> final_buffer_;
    std::unique_ptr<PostEffectManager> posteffect_manager_;
    std::unique_ptr<FullscreenQuad> fullscreen_quad_;
    std::unique_ptr<ShapeRenderer> shape_renderer_;
};

#endif // !OCEAN_SCENE_RENDERER_H_

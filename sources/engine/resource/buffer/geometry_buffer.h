#ifndef GEOMETRY_BUFFER_H_
#define GEOMETRY_BUFFER_H_

#include <d3d11.h>
#include <wrl.h>
#include <memory>

#include "depth_buffer.h"
#include "engine/renderer/fullscreen_quad.h"
#include "engine/renderer/render_context.h"

class GeometryBuffer
{
public:
    enum GBufferId
    {
        GB_BASECOLOR = 0,
        GB_EMISSIVE,
        GB_NORMAL,
        GB_PARAMETER,
        GB_DEPTH,

        GB_MAX,
    };

public:
    GeometryBuffer(ID3D11Device* device, UINT width, UINT height);
    ~GeometryBuffer() = default;

    void Clear(ID3D11DeviceContext* context);

    void DrawGUI();

    void BeginGeometryPass(ID3D11DeviceContext* context);
    void EndGeometryPass(ID3D11DeviceContext* context);

    void LightingPass(RenderContext& rc);

    ID3D11ShaderResourceView* GetRenderTargetSRV(int index) { return render_target_shader_resource_views_[index].Get(); }
    DepthBuffer* GetDepthBuffer() { return depth_buffer_.get(); }

private:
    std::unique_ptr<DepthBuffer> depth_buffer_;
    std::unique_ptr<FullscreenQuad> fullscreen_quad_;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> render_target_buffers_[GB_MAX];
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> render_target_views_[GB_MAX];
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> render_target_shader_resource_views_[GB_MAX];

    Microsoft::WRL::ComPtr<ID3D11Texture2D> scene_texture_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> scene_render_target_view_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> scene_shader_resource_view__;

    D3D11_VIEWPORT viewport_;

    UINT cached_viewport_count_ = {D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE};
    D3D11_VIEWPORT cached_viewports_[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];

    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> cached_render_target_views_[GB_MAX];
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> cached_depth_stencil_view_;
};
#endif // GEOMETRY_BUFFER_H_

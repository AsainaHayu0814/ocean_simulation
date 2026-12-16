#ifndef OCEAN_GEOMETRY_BUFFER_H_
#define OCEAN_GEOMETRY_BUFFER_H_

#include <d3d11.h>
#include <wrl.h>
#include <memory>

class DepthBuffer;
class FullscreenQuad;
struct RenderContext;

// 海面専用のGBuffer。通常シーンのGBufferとは別に持ち、後段の海面ライティング(ocean_lighting_ps)で使う
class OceanGeometryBuffer
{
  public:
    enum GBufferId
    {
        GB_NORMAL_LOD, // xyz:法線, w:LODスケール(未描画は-1)
        GB_SURFACE,    // R:turbulence, G:curvature, B:foam, A:crest_mask
        GB_DEPTH,      // 海面の深度(R32_FLOAT)
        GB_MAX,
    };

  public:
    OceanGeometryBuffer(ID3D11Device* device, UINT width, UINT height);
    ~OceanGeometryBuffer();
    void Clear(ID3D11DeviceContext* immediate_context);
    // Begin時に既存のRT/ビューポートを退避してGBufferへ切り替え、Endで元に戻す
    void BeginGeometryPass(ID3D11DeviceContext* immediate_context);
    void EndGeometryPass(ID3D11DeviceContext* immediate_context);
    void LightingPass(const RenderContext& rc);
    void DrawGUI();
    ID3D11ShaderResourceView* GetRenderTargetSRV(GBufferId id)
    {
        return render_target_shader_resource_views_[id].Get();
    }
    DepthBuffer* GetDepthBuffer() { return depth_buffer_.get(); }

  private:
    void CreateRenderTargets(ID3D11Device* device, UINT width, UINT height);
    void CreateDepthBuffer(ID3D11Device* device, UINT width, UINT height);
    void CreateViewport(UINT width, UINT height);

  private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> render_target_buffers_[GB_MAX];
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> render_target_views_[GB_MAX];
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> render_target_shader_resource_views_[GB_MAX];
    std::unique_ptr<DepthBuffer> depth_buffer_;
    std::unique_ptr<FullscreenQuad> fullscreen_quad_;
    D3D11_VIEWPORT viewport_{};
    // Begin時に退避した描画先・ビューポート(End時に復元)
    UINT cached_viewport_count_ = {D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE};
    D3D11_VIEWPORT cached_viewports_[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> cached_render_target_views_[GB_MAX];
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> cached_depth_stencil_view_;
};

#endif // OCEAN_GEOMETRY_BUFFER_H_
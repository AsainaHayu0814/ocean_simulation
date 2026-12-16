#ifndef FRAME_BUFFER_
#define FRAME_BUFFER_

#include <vector>
#include <memory>
#include "color_buffer.h"
#include "depth_buffer.h"

class FrameBuffer
{
public:
    FrameBuffer(
        ID3D11Device* device,
        UINT width,
        UINT height,
        bool use_depth = false);

    FrameBuffer(
        ID3D11Device* device,
        UINT width,
        UINT height,
        DXGI_FORMAT format,
        UINT color_buffer_count = 1,
        bool use_depth = false);
    FrameBuffer() = default;
    ~FrameBuffer() = default;

    void Clear(ID3D11DeviceContext* immediate_context, float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f);
    void Activate(ID3D11DeviceContext* immediate_context, ID3D11DepthStencilView* dsv = NULL);
    void Deactivate(ID3D11DeviceContext* immediate_context);
    void Bind(ID3D11DeviceContext* immediate_context);
    void Resize(ID3D11Device* device, UINT width, UINT height);

    ColorBuffer* GetColorBuffer(UINT index = 0) const { return color_buffers_.at(index).get(); }
    DepthBuffer* GetDepthBuffer() const { return depth_buffer_.get(); }

private:
    ID3D11Device* device_ = nullptr;

    std::vector<std::unique_ptr<ColorBuffer>> color_buffers_;
    std::unique_ptr<DepthBuffer> depth_buffer_;

    UINT viewport_count_ = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_VIEWPORT cached_viewports_[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> cached_Render_target_view_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> cached_depth_stencil_view_;
    D3D11_VIEWPORT viewport_;

    uint32_t width_;
    uint32_t height_;
};

#endif // FRAME_BUFFER_

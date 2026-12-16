#include "framebuffer.h"

FrameBuffer::FrameBuffer(ID3D11Device* device, UINT width, UINT height, bool use_depth)
    : FrameBuffer(device, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, 1, use_depth)
{
}

FrameBuffer::FrameBuffer(
    ID3D11Device* device,
    UINT width,
    UINT height,
    DXGI_FORMAT format,
    UINT color_buffer_count,
    bool use_depth)
    : width_(width), height_(height), device_(device)
{
    color_buffers_.reserve(color_buffer_count);

    for (UINT i = 0; i < color_buffer_count; ++i)
    {
        color_buffers_.push_back(std::make_unique<ColorBuffer>(device_, width_, height_, format));
    }

    if (use_depth)
    {
        depth_buffer_ = std::make_unique<DepthBuffer>(device_, width_, height_);
    }

    viewport_.Width = static_cast<float>(width_);
    viewport_.Height = static_cast<float>(height_);
    viewport_.MinDepth = 0.0f;
    viewport_.MaxDepth = 1.0f;
    viewport_.TopLeftX = 0.0f;
    viewport_.TopLeftY = 0.0f;
}

void FrameBuffer::Clear(ID3D11DeviceContext* immediate_context, float r, float g, float b, float a)
{
    const float color[4] = {r, g, b, a};

    for (auto& buffer : color_buffers_)
        buffer->Clear(immediate_context, color);
    ;

    if (depth_buffer_)
        depth_buffer_->Clear(immediate_context);
}

void FrameBuffer::Activate(
    ID3D11DeviceContext* immediate_context,
    ID3D11DepthStencilView* dsv)
{
    viewport_count_ = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;

    immediate_context->RSGetViewports(&viewport_count_, cached_viewports_);
    immediate_context->RSSetViewports(1, &viewport_);

    immediate_context->OMGetRenderTargets(1, cached_Render_target_view_.ReleaseAndGetAddressOf(), cached_depth_stencil_view_.ReleaseAndGetAddressOf());

    ID3D11DepthStencilView* use_dsv = nullptr;

    if (dsv)
    {
        use_dsv = dsv;
    }
    else if (depth_buffer_)
    {
        use_dsv = depth_buffer_->GetDepthStencilView();
    }

    std::vector<ID3D11RenderTargetView*> rtvs;

    for (auto& buffer : color_buffers_)
    {
        rtvs.push_back(buffer->GetRenderTargetView());
    }

    immediate_context->OMSetRenderTargets(static_cast<UINT>(rtvs.size()), rtvs.data(), use_dsv);
}

void FrameBuffer::Deactivate(ID3D11DeviceContext* immediate_context)
{
    immediate_context->RSSetViewports(viewport_count_, cached_viewports_);
    immediate_context->OMSetRenderTargets(1, cached_Render_target_view_.GetAddressOf(), cached_depth_stencil_view_.Get());
}

void FrameBuffer::Bind(ID3D11DeviceContext* immediate_context)
{
    ID3D11DepthStencilView* dsv = depth_buffer_ ? depth_buffer_->GetDepthStencilView() : nullptr;

    std::vector<ID3D11RenderTargetView*> rtvs;
    rtvs.reserve(color_buffers_.size());

    for (auto& color_buffer : color_buffers_)
    {
        rtvs.push_back(color_buffer->GetRenderTargetView());
    }

    immediate_context->OMSetRenderTargets(static_cast<UINT>(rtvs.size()), rtvs.data(), dsv);
}

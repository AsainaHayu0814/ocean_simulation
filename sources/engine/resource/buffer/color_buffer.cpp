#include "color_buffer.h"

#include "engine/system/utility/misc.h"

ColorBuffer::ColorBuffer(ID3D11Device* device, UINT width, UINT height, DXGI_FORMAT format)
{
    render_target_view_.Reset();

    D3D11_TEXTURE2D_DESC tex_desc = {};
    tex_desc.Width = width;
    tex_desc.Height = height;
    tex_desc.MipLevels = 1;
    tex_desc.ArraySize = 1;
    tex_desc.Format = format;
    tex_desc.SampleDesc.Count = 1;
    tex_desc.Usage = D3D11_USAGE_DEFAULT;
    tex_desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    HRESULT hr = device->CreateTexture2D(&tex_desc, nullptr, texture_.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    D3D11_RENDER_TARGET_VIEW_DESC rtv_desc = {};
    rtv_desc.Format = format;
    rtv_desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    hr = device->CreateRenderTargetView(texture_.Get(), &rtv_desc, render_target_view_.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.Format = format;
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Texture2D.MipLevels = 1;
    hr = device->CreateShaderResourceView(texture_.Get(), &srv_desc, shader_resource_view_.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
}

ColorBuffer::ColorBuffer(ID3D11Device* device, ID3D11Texture2D* back_buffer)
{
    HRESULT hr = device->CreateRenderTargetView(back_buffer, nullptr,
                                                render_target_view_.ReleaseAndGetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    shader_resource_view_ = nullptr;
}

void ColorBuffer::Clear(ID3D11DeviceContext* immediate_context, const float color[4])
{
    if (render_target_view_)
    {
        immediate_context->ClearRenderTargetView(render_target_view_.Get(), color);
    }
}

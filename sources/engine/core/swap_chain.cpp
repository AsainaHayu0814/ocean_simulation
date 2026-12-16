#include "swap_chain.h"

#include "engine/system/utility/misc.h"
#include "graphics.h"
#include <string>

SwapChain::SwapChain(
    HWND hwnd,
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext,
    IDXGIFactory6* dxgiFactory,
    UINT width, UINT height)
{
    HRESULT hr = S_OK;

    DXGI_SWAP_CHAIN_DESC swapchain_desc = {};
    {
        swapchain_desc.BufferDesc.Width = width;
        swapchain_desc.BufferDesc.Height = height;
        swapchain_desc.BufferDesc.RefreshRate.Numerator = 60;
        swapchain_desc.BufferDesc.RefreshRate.Denominator = 1;
        swapchain_desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swapchain_desc.BufferDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
        swapchain_desc.BufferDesc.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
        swapchain_desc.SampleDesc.Count = 1;
        swapchain_desc.SampleDesc.Quality = 0;
        swapchain_desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapchain_desc.BufferCount = 2;
        swapchain_desc.OutputWindow = hwnd;
        swapchain_desc.Windowed = TRUE;
        swapchain_desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swapchain_desc.Flags = 0;
    }

    D3D_FEATURE_LEVEL featureLevel;

    // デバイス＆スワップチェーンの生成
    hr = dxgiFactory->CreateSwapChain(device, &swapchain_desc, swap_chain_.ReleaseAndGetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    hr = dxgiFactory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // バックバッファを取得して保持
    hr = swap_chain_->GetBuffer(0, IID_PPV_ARGS(back_buffer_.GetAddressOf()));
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
}
void SwapChain::Present(UINT sync_interval)
{
    if (swap_chain_)
    {
        // vsync = false → 即時表示（ティアリングの可能性あり）
        HRESULT hr = swap_chain_->Present(sync_interval, 0);
        if (FAILED(hr))
        {
            HRESULT reason = Graphics::Instance().GetDevice()->GetDeviceRemovedReason();
            OutputDebugStringW((L"Device removed, reason: " + std::to_wstring(reason) + L"\n").c_str());
        }

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }
}

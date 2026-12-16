#ifndef PROJECT_SWAPCHAIN_H_
#define PROJECT_SWAPCHAIN_H_

#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

class SwapChain
{
public:
    SwapChain(
        HWND hwnd,
        ID3D11Device* device,
        ID3D11DeviceContext* immediateContext,
        IDXGIFactory6* dxgiFactory,
        UINT width, UINT height);
    ~SwapChain() = default;

    // 今後の拡張: ティアリング許可 (DXGI_PRESENT_ALLOW_TEARING) への対応
    void Present(UINT syncInterval);

    IDXGISwapChain* Get() const { return swap_chain_.Get(); }

    // バックバッファ取得
    ID3D11Texture2D* GetBackBuffer() const { return back_buffer_.Get(); }

private:
    Microsoft::WRL::ComPtr<IDXGISwapChain> swap_chain_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> back_buffer_; // バックバッファ保持
};

#endif // PROJECT_SWAPCHAIN_H_

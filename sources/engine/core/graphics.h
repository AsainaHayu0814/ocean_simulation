#ifndef GRAPHICS_H_
#define GRAPHICS_H_

#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <memory>

class SwapChain;
class RenderState;
class ColorBuffer;
class DepthBuffer;
class ResourceManager;

#include "engine/system/gpu_timer/gpu_timer.h"

class Graphics
{
public:
    static Graphics& Instance()
    {
        static Graphics instance;
        return instance;
    }

    bool Initialize(HWND hwnd);

    void ReportLiveObjects(const char* tag);
    void Finalize();

    void Clear(float r, float g, float b, float a);

    void Present(UINT syncInterval);

    void CreateDevice();

    void BindRenderTargets();

    ID3D11Device* GetDevice() const
    {
        return device_.Get();
    }

    ID3D11DeviceContext* GetDeviceContext() const
    {
        return immediate_context_.Get();
    }

    GPUProfiler& GetGpuProfiler()
    {
        return gpu_profiler_;
    }

    RenderState* GetRenderState() const
    {
        return render_state_.get();
    }

    D3D11_VIEWPORT GetViewPort() const
    {
        return viewport_;
    }

    float GetScreenWidth() const
    {
        return screen_width_;
    }

    float GetScreenHeight() const
    {
        return screen_height_;
    }

    ResourceManager& GetResourceManager();
    const ResourceManager& GetResourceManager() const;

private:
    // Constructorもcpp側で定義
    Graphics();
    ~Graphics();

    Graphics(const Graphics&) = delete;
    Graphics& operator=(const Graphics&) = delete;

    void AcquireHighPerformanceAdapter(
        IDXGIFactory6* dxgiFactory6,
        IDXGIAdapter3** dxgiAdapter3);

private:
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> immediate_context_;

    GPUProfiler gpu_profiler_;

    std::unique_ptr<SwapChain> swap_chain_;

    std::unique_ptr<ColorBuffer> color_buffer_;
    std::unique_ptr<DepthBuffer> depth_buffer_;

    std::unique_ptr<RenderState> render_state_;

    Microsoft::WRL::ComPtr<IDXGIAdapter3> adapter;
    Microsoft::WRL::ComPtr<IDXGIFactory6> dxgi_factory6;

    std::unique_ptr<ResourceManager> resource_manager_;

    D3D11_VIEWPORT viewport_{};

    float screen_width_ = 0.0f;
    float screen_height_ = 0.0f;
};

#endif

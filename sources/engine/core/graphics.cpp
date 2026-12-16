#include "graphics.h"

#include <string>
#include <cassert>

#include "swap_chain.h"
#include "render_state.h"

#include "engine/resource/buffer/color_buffer.h"
#include "engine/resource/buffer/depth_buffer.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/texture.h"

// Constructor
Graphics::Graphics() = default;

// Destructor
Graphics::~Graphics() = default;

bool Graphics::Initialize(HWND hwnd)
{
    // 画面のサイズを取得する。
    RECT rc;
    GetClientRect(hwnd, &rc);
    UINT screen_width = rc.right - rc.left;
    UINT screen_height = rc.bottom - rc.top;

    this->screen_width_ = static_cast<float>(screen_width);
    this->screen_height_ = static_cast<float>(screen_height);

    // デバイスとコンテキスト作成
    CreateDevice();

    // スワップチェイン作成
    swap_chain_ = std::make_unique<SwapChain>(hwnd, device_.Get(), immediate_context_.Get(), dxgi_factory6.Get(), screen_width, screen_height);

    // レンダーターゲットビューの生成
    color_buffer_ = std::make_unique<ColorBuffer>(device_.Get(), swap_chain_->GetBackBuffer());

    // 深度ステンシルビューの生成
    depth_buffer_ = std::make_unique<DepthBuffer>(device_.Get(), screen_width, screen_height);

    // ビューポート
    {
        viewport_.Width = static_cast<float>(screen_width);
        viewport_.Height = static_cast<float>(screen_height);
        viewport_.MinDepth = 0.0f;
        viewport_.MaxDepth = 1.0f;
        viewport_.TopLeftX = 0.0f;
        viewport_.TopLeftY = 0.0f;
    }

    render_state_ = std::make_unique<RenderState>(device_.Get(), immediate_context_.Get());

    resource_manager_ = std::make_unique<ResourceManager>();
    resource_manager_->Initialize(device_.Get(), immediate_context_.Get());

    return true;
}

void Graphics::ReportLiveObjects(const char* tag)
{
    OutputDebugStringA(tag);

    Microsoft::WRL::ComPtr<ID3D11Debug> debug;

    if (!device_ ||
        FAILED(device_.As(&debug)))
    {
        OutputDebugStringA("ID3D11Debug unavailable\n");
        return;
    }

    debug->ReportLiveDeviceObjects(D3D11_RLDO_DETAIL);
}

void Graphics::Finalize()
{
    ReleaseAllTextures();

    resource_manager_->Clear();

    render_state_.reset();

    depth_buffer_.reset();
    color_buffer_.reset();
    swap_chain_.reset();

    gpu_profiler_.Finalize();

    if (immediate_context_)
    {
        immediate_context_->ClearState();
        immediate_context_->Flush();
    }

    adapter.Reset();
    dxgi_factory6.Reset();

    immediate_context_.Reset();
    device_.Reset();
}

void Graphics::Clear(float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f)
{
    FLOAT clearColor[4] = {r, g, b, a};

    color_buffer_->Clear(immediate_context_.Get(), clearColor);
    depth_buffer_->Clear(immediate_context_.Get());
}

void Graphics::Present(UINT sync_interval)
{
    if (swap_chain_)
        swap_chain_->Present(sync_interval); // vsync有効ならtrue
}

void Graphics::CreateDevice()
{
    HRESULT hr = S_OK;

    UINT createFactoryFlags = 0;

    hr = CreateDXGIFactory2(createFactoryFlags, IID_PPV_ARGS(dxgi_factory6.GetAddressOf()));
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    AcquireHighPerformanceAdapter(dxgi_factory6.Get(), adapter.GetAddressOf());

    UINT create_device_flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifdef _DEBUG
    create_device_flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    D3D_FEATURE_LEVEL featureLevels = D3D_FEATURE_LEVEL_11_1;
    hr = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, 0, create_device_flags,
                           &featureLevels, 1, D3D11_SDK_VERSION, &device_, NULL, &immediate_context_);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
}

void Graphics::BindRenderTargets()
{
    immediate_context_->RSSetViewports(1, &viewport_);
    // 出力マージャにバインド
    immediate_context_->OMSetRenderTargets(1, color_buffer_->GetRenderTargetViewAddress(), depth_buffer_->GetDepthStencilView());
}

void Graphics::AcquireHighPerformanceAdapter(IDXGIFactory6* dxgiFactory6, IDXGIAdapter3** dxgiAdapter3)
{
    HRESULT result = S_OK;

    Microsoft::WRL::ComPtr<IDXGIAdapter3> enumerated_adapter;
    for (UINT adapter_index = 0; DXGI_ERROR_NOT_FOUND != dxgiFactory6->EnumAdapterByGpuPreference(adapter_index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(enumerated_adapter.ReleaseAndGetAddressOf())); ++adapter_index)
    {
        DXGI_ADAPTER_DESC1 adapter_desc;
        result = enumerated_adapter->GetDesc1(&adapter_desc);
        _ASSERT_EXPR(SUCCEEDED(result), HRTrace(result));

        if (adapter_desc.VendorId == 0x1002 /*AMD*/ || adapter_desc.VendorId == 0x10DE /*NVIDIA*/)
        {
            OutputDebugStringW((std::wstring(adapter_desc.Description) + L" has been selected.\n").c_str());
            OutputDebugStringA(std::string("\tVendorId:" + std::to_string(adapter_desc.VendorId) + '\n').c_str());
            OutputDebugStringA(std::string("\tDeviceId:" + std::to_string(adapter_desc.DeviceId) + '\n').c_str());
            OutputDebugStringA(std::string("\tSubSysId:" + std::to_string(adapter_desc.SubSysId) + '\n').c_str());
            OutputDebugStringA(std::string("\tRevision:" + std::to_string(adapter_desc.Revision) + '\n').c_str());
            OutputDebugStringA(std::string("\tDedicatedVideoMemory:" + std::to_string(adapter_desc.DedicatedVideoMemory) + '\n').c_str());
            OutputDebugStringA(std::string("\tDedicatedSystemMemory:" + std::to_string(adapter_desc.DedicatedSystemMemory) + '\n').c_str());
            OutputDebugStringA(std::string("\tSharedSystemMemory:" + std::to_string(adapter_desc.SharedSystemMemory) + '\n').c_str());
            OutputDebugStringA(std::string("\tAdapterLuid.HighPart:" + std::to_string(adapter_desc.AdapterLuid.HighPart) + '\n').c_str());
            OutputDebugStringA(std::string("\tAdapterLuid.LowPart:" + std::to_string(adapter_desc.AdapterLuid.LowPart) + '\n').c_str());
            OutputDebugStringA(std::string("\tFlags:" + std::to_string(adapter_desc.Flags) + '\n').c_str());
            break;
        }
    }
    *dxgiAdapter3 = enumerated_adapter.Detach();
}

ResourceManager& Graphics::GetResourceManager()
{
    assert(resource_manager_);
    return *resource_manager_;
}

const ResourceManager& Graphics::GetResourceManager() const
{
    assert(resource_manager_);
    return *resource_manager_;
}

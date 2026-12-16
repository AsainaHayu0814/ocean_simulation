#ifndef D3D11_HELPER_H_
#define D3D11_HELPER_H_

#include <d3d11.h>
#include <d3dcommon.h>
#include <DirectXMath.h>
#include <wrl.h>
#include <string>
#include <vector>
#include <filesystem>
#include "misc.h"

#include <DirectXTex.h>
#include <ScreenGrab.h>
#include <source_location>

// WKPDID_D3DDebugObjectName の実体
#pragma comment(lib, "dxguid.lib")

namespace D3D11Helper
{
//=============================================================================
// Debug Name
// ID3D11Resource / View はすべて ID3D11DeviceChild の派生なので、これ1つで足りる
//=============================================================================
inline void SetDebugName(ID3D11DeviceChild* obj, const std::string& name)
{
#if defined(_DEBUG)
    if (obj)
    {
        // DirectXTK のローダーが既に名前を付けている場合があるので、先に消す
        // (サイズ違いで上書きすると STATE_SETTING WARNING #55 が出る)
        obj->SetPrivateData(WKPDID_D3DDebugObjectName, 0, nullptr);
        obj->SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(name.size()), name.c_str());
    }
#else
    (void)obj;
    (void)name;
#endif
}

// name が指定されていればそれを、無ければ呼び出し元の "ファイル:行" を返す
inline std::string MakeDebugName(const char* name, const std::source_location& loc)
{
    if (name)
        return name;

    const std::string_view file = loc.file_name();
    const size_t separator = file.find_last_of("/\\");

    return std::string(file.substr(separator == std::string_view::npos ? 0 : separator + 1)) + ":" +
           std::to_string(loc.line());
}

//=============================================================================
// Texture Resource
//=============================================================================

struct Texture2DResource
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav;
};

struct Texture3DResource
{
    Microsoft::WRL::ComPtr<ID3D11Texture3D> texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav;
};

//=============================================================================
// Buffer Resource
//=============================================================================

struct BufferResource
{
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav;
};

//=============================================================================
// Create Texture2D + SRV + UAV
//=============================================================================
inline Texture2DResource CreateTexture2D(ID3D11Device* device, UINT width, UINT height, DXGI_FORMAT format,
                                         bool generate_mips = true, const char* name = nullptr,
                                         std::source_location loc = std::source_location::current())
{
    Texture2DResource resource;

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = generate_mips ? UINT(-1) : 1;
    desc.Format = format;
    desc.ArraySize = 1;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.CPUAccessFlags = 0;

    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;

    if (generate_mips)
    {
        desc.BindFlags |= D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags |= D3D11_RESOURCE_MISC_GENERATE_MIPS;
    }

    HRESULT hr = device->CreateTexture2D(&desc, nullptr, resource.texture.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.Format = desc.Format;
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Texture2D.MostDetailedMip = 0;
    srv_desc.Texture2D.MipLevels = desc.MipLevels;

    hr = device->CreateShaderResourceView(resource.texture.Get(), &srv_desc, resource.srv.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc = {};
    uav_desc.Format = desc.Format;
    uav_desc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
    uav_desc.Texture2D.MipSlice = 0;
    hr = device->CreateUnorderedAccessView(resource.texture.Get(), &uav_desc, resource.uav.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    {
        const std::string n = MakeDebugName(name, loc);
        SetDebugName(resource.texture.Get(), n + ".TEX");
        SetDebugName(resource.srv.Get(), n + ".SRV");
        SetDebugName(resource.uav.Get(), n + ".UAV");
    }

    return resource;
}

//=============================================================================
// Create Texture3D + SRV + UAV
//=============================================================================

inline Texture3DResource CreateTexture3D(ID3D11Device* device, UINT width, UINT height, UINT depth, DXGI_FORMAT format,
                                         bool generateMips = true, const char* name = nullptr,
                                         std::source_location loc = std::source_location::current())
{
    Texture3DResource resource;

    D3D11_TEXTURE3D_DESC desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.Depth = depth;
    desc.MipLevels = generateMips ? 0 : 1;
    desc.Format = format;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.CPUAccessFlags = 0;

    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;

    if (generateMips)
    {
        desc.BindFlags |= D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags |= D3D11_RESOURCE_MISC_GENERATE_MIPS;
    }

    HRESULT hr = device->CreateTexture3D(&desc, nullptr, resource.texture.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.Format = desc.Format;
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
    srv_desc.Texture3D.MostDetailedMip = 0;
    srv_desc.Texture3D.MipLevels = -1;

    hr = device->CreateShaderResourceView(resource.texture.Get(), &srv_desc, resource.srv.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc = {};
    uav_desc.Format = desc.Format;
    uav_desc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE3D;
    uav_desc.Texture3D.MipSlice = 0;
    uav_desc.Texture3D.FirstWSlice = 0;
    uav_desc.Texture3D.WSize = UINT(-1);

    hr = device->CreateUnorderedAccessView(resource.texture.Get(), &uav_desc, resource.uav.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    {
        const std::string n = MakeDebugName(name, loc);
        SetDebugName(resource.texture.Get(), n + ".TEX3D");
        SetDebugName(resource.srv.Get(), n + ".SRV");
        SetDebugName(resource.uav.Get(), n + ".UAV");
    }

    return resource;
}

//=============================================================================
// Create StructuredBuffer + SRV + UAV
//=============================================================================
template <class T>
inline BufferResource CreateStructuredBuffer(ID3D11Device* device, UINT element_count, bool create_srv = true,
                                             bool create_uav = true, UINT uav_flags = 0, const char* name = nullptr,
                                             std::source_location loc = std::source_location::current())
{
    BufferResource resource;

    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = sizeof(T) * element_count;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = 0;

    if (create_srv)
        desc.BindFlags |= D3D11_BIND_SHADER_RESOURCE;

    if (create_uav)
        desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;

    desc.CPUAccessFlags = 0;
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = sizeof(T);

    HRESULT hr = device->CreateBuffer(&desc, nullptr, resource.buffer.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    if (create_srv)
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
        srv_desc.Format = DXGI_FORMAT_UNKNOWN;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        srv_desc.Buffer.FirstElement = 0;
        srv_desc.Buffer.NumElements = element_count;

        hr = device->CreateShaderResourceView(resource.buffer.Get(), &srv_desc, resource.srv.GetAddressOf());

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    if (create_uav)
    {
        D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc = {};
        uav_desc.Format = DXGI_FORMAT_UNKNOWN;
        uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        uav_desc.Buffer.FirstElement = 0;
        uav_desc.Buffer.NumElements = element_count;
        uav_desc.Buffer.Flags = uav_flags;

        hr = device->CreateUnorderedAccessView(resource.buffer.Get(), &uav_desc, resource.uav.GetAddressOf());

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    {
        const std::string n = MakeDebugName(name, loc);
        SetDebugName(resource.buffer.Get(), n + ".BUF");
        SetDebugName(resource.srv.Get(), n + ".SRV");
        SetDebugName(resource.uav.Get(), n + ".UAV");
    }

    return resource;
}

// 初期データ付き
template <class T>
inline BufferResource CreateStructuredBuffer(ID3D11Device* device, const std::vector<T>& data, bool create_srv = true,
                                             bool create_uav = true, UINT uav_flags = 0, const char* name = nullptr,
                                             std::source_location loc = std::source_location::current())
{
    BufferResource resource;

    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = sizeof(T) * static_cast<UINT>(data.size());
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = 0;

    if (create_srv)
        desc.BindFlags |= D3D11_BIND_SHADER_RESOURCE;

    if (create_uav)
        desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;

    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = sizeof(T);

    D3D11_SUBRESOURCE_DATA init_data = {};
    init_data.pSysMem = data.data();

    HRESULT hr = device->CreateBuffer(&desc, &init_data, resource.buffer.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    if (create_srv)
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
        srv_desc.Format = DXGI_FORMAT_UNKNOWN;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        srv_desc.Buffer.FirstElement = 0;
        srv_desc.Buffer.NumElements = static_cast<UINT>(data.size());

        hr = device->CreateShaderResourceView(resource.buffer.Get(), &srv_desc, resource.srv.GetAddressOf());

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    if (create_uav)
    {
        D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc = {};
        uav_desc.Format = DXGI_FORMAT_UNKNOWN;
        uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        uav_desc.Buffer.FirstElement = 0;
        uav_desc.Buffer.NumElements = static_cast<UINT>(data.size());
        uav_desc.Buffer.Flags = uav_flags;

        hr = device->CreateUnorderedAccessView(resource.buffer.Get(), &uav_desc, resource.uav.GetAddressOf());

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    {
        const std::string n = MakeDebugName(name, loc);
        SetDebugName(resource.buffer.Get(), n + ".BUF");
        SetDebugName(resource.srv.Get(), n + ".SRV");
        SetDebugName(resource.uav.Get(), n + ".UAV");
    }

    return resource;
}

inline BufferResource CreateIndirectArgsBuffer(ID3D11Device* device, UINT byte_width, const char* name = nullptr,
                                               std::source_location loc = std::source_location::current())
{
    BufferResource resource;

    D3D11_BUFFER_DESC desc = {};
    desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    desc.ByteWidth = byte_width;
    desc.Usage = D3D11_USAGE_DEFAULT;

    desc.MiscFlags = D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS | D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;

    std::vector<UINT> initialize_buffer(byte_width / sizeof(UINT), 0);

    D3D11_SUBRESOURCE_DATA init_data = {};
    init_data.pSysMem = initialize_buffer.data();

    HRESULT hr = device->CreateBuffer(&desc, &init_data, resource.buffer.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc = {};
    uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    uav_desc.Format = DXGI_FORMAT_R32_TYPELESS;
    uav_desc.Buffer.FirstElement = 0;
    uav_desc.Buffer.NumElements = byte_width / sizeof(UINT);
    uav_desc.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;

    hr = device->CreateUnorderedAccessView(resource.buffer.Get(), &uav_desc, resource.uav.GetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    {
        const std::string n = MakeDebugName(name, loc);
        SetDebugName(resource.buffer.Get(), n + ".BUF");
        SetDebugName(resource.uav.Get(), n + ".UAV");
    }

    return resource;
}

//=============================================================================
// Dispatch Compute Shader Structured Buffer
//=============================================================================
inline void DispatchStructuredBuffer(ID3D11DeviceContext* context, ID3D11UnorderedAccessView* uav, UINT group_x,
                                     UINT group_y = 1, UINT group_z = 1)
{
    context->CSSetUnorderedAccessViews(0, 1, &uav, nullptr);
    context->Dispatch(group_x, group_y, group_z);

    ID3D11UnorderedAccessView* null_uav = nullptr;

    context->CSSetUnorderedAccessViews(0, 1, &null_uav, nullptr);
}

//=============================================================================
// DDS
//=============================================================================

inline bool SaveTextureToDDS(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Resource* resource,
                             const wchar_t* filename)
{
    DirectX::ScratchImage image;

    HRESULT hr = DirectX::CaptureTexture(device, context, resource, image);

    if (FAILED(hr))
        return false;

    hr = DirectX::SaveToDDSFile(image.GetImages(), image.GetImageCount(), image.GetMetadata(), DirectX::DDS_FLAGS_NONE,
                                filename);

    return SUCCEEDED(hr);
}

inline bool LoadDDSAsSRV(ID3D11Device* device, const wchar_t* filename, ID3D11ShaderResourceView** shader_resource_view)
{
    _ASSERT_EXPR(std::filesystem::exists(filename), filename);

    DirectX::TexMetadata metadata;
    DirectX::ScratchImage scratch_image;

    HRESULT hr = DirectX::LoadFromDDSFile(filename, DirectX::DDS_FLAGS_NONE, &metadata, scratch_image);

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    hr = DirectX::CreateShaderResourceViewEx(
        device, scratch_image.GetImages(), scratch_image.GetImageCount(), metadata, D3D11_USAGE_DEFAULT,
        D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_RENDER_TARGET, 0, 0,
        DirectX::CREATETEX_DEFAULT, shader_resource_view);

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    if (SUCCEEDED(hr) && shader_resource_view && *shader_resource_view)
    {
        // ファイル名を SRV と元テクスチャの両方に付ける
        const std::string n = std::filesystem::path(filename).filename().string();
        SetDebugName(*shader_resource_view, "SRV:" + n);

        Microsoft::WRL::ComPtr<ID3D11Resource> res;
        (*shader_resource_view)->GetResource(res.GetAddressOf());
        SetDebugName(res.Get(), "TEX:" + n);
    }

    return SUCCEEDED(hr);
}

//=============================================================================
// Release SRV
//=============================================================================

inline void ReleaseVSSrvs(ID3D11DeviceContext* immediate_context, UINT start_slot = 0, UINT count = 16)
{
    ID3D11ShaderResourceView* nullSRVs[16] = {};
    immediate_context->VSSetShaderResources(start_slot, count, nullSRVs);
}

inline void ReleasePSSrvs(ID3D11DeviceContext* immediate_context, UINT start_slot = 0, UINT count = 16)
{
    ID3D11ShaderResourceView* nullSRVs[16] = {};
    immediate_context->PSSetShaderResources(start_slot, count, nullSRVs);
}

inline void ReleaseGSSrvs(ID3D11DeviceContext* immediate_context, UINT start_slot = 0, UINT count = 16)
{
    ID3D11ShaderResourceView* nullSRVs[16] = {};
    immediate_context->GSSetShaderResources(start_slot, count, nullSRVs);
}

inline void ReleaseCSSrvs(ID3D11DeviceContext* immediate_context, UINT start_slot = 0, UINT count = 16)
{
    ID3D11ShaderResourceView* nullSRVs[16] = {};
    immediate_context->CSSetShaderResources(start_slot, count, nullSRVs);
}

//=============================================================================
// Release UAV
//=============================================================================

inline void ReleaseUavs(ID3D11DeviceContext* immediate_context, UINT start_slot = 0, UINT count = 16)
{
    ID3D11UnorderedAccessView* nullUAVs[16] = {};
    immediate_context->CSSetUnorderedAccessViews(start_slot, count, nullUAVs, nullptr);
}

//=============================================================================
// Release All SRV
//=============================================================================

inline void ReleaseAllSrvs(ID3D11DeviceContext* immediate_context, UINT count = 16)
{
    ReleaseVSSrvs(immediate_context, 0, count);
    ReleasePSSrvs(immediate_context, 0, count);
    ReleaseGSSrvs(immediate_context, 0, count);
    ReleaseCSSrvs(immediate_context, 0, count);
}

//=============================================================================
// Clear SRV
//=============================================================================
inline void ClearUavsFloat(ID3D11DeviceContext* immediate_context, ID3D11UnorderedAccessView* uav,
                           const DirectX::XMFLOAT4 clear_color = {})
{
    float clear[4] = {clear_color.x, clear_color.y, clear_color.z, clear_color.w};
    immediate_context->ClearUnorderedAccessViewFloat(uav, clear);
}

inline void ClearUavsUint(ID3D11DeviceContext* immediate_context, ID3D11UnorderedAccessView* uav,
                          const UINT clear_color[4] = {})
{
    immediate_context->ClearUnorderedAccessViewUint(uav, clear_color);
}
} // namespace D3D11Helper

#endif // D3D11_HELPER_H_

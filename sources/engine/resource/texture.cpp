#include <WICTextureLoader.h>
using namespace DirectX;

#include <wrl.h>
using namespace Microsoft::WRL;

#include <string>
#include <map>
using namespace std;
#include "engine/system/utility/misc.h"
#include "engine/system/utility/d3d11_helper.h"
#include <memory>

#include <filesystem>
#include <fstream>
#include <DDSTextureLoader.h>
#include "texture.h"

static map<wstring, ComPtr<ID3D11ShaderResourceView>> resources;

// wstring -> UTF-8 (path.string() は非ASCIIで例外が出ることがあるため自前で変換)
static std::string WideToUtf8(const std::wstring& w)
{
    if (w.empty())
        return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), len, nullptr, nullptr);
    return s;
}

HRESULT LoadTextureFromFile(
    ID3D11Device* device, const wchar_t* filename,
    ID3D11ShaderResourceView** srv, D3D11_TEXTURE2D_DESC* texture2d_desc)
{
    HRESULT hr = S_OK;
    ComPtr<ID3D11Resource> resource;

    auto it = resources.find(filename);

    if (it != resources.end())
    {
        *srv = it->second.Get();
        (*srv)->AddRef();
        (*srv)->GetResource(resource.GetAddressOf());
    }
    else
    {
        // テクスチャファイルの読み込み
        std::filesystem::path load_path(filename);
        load_path.replace_extension(L".dds");

        if (!std::filesystem::exists(load_path))
        {
            load_path = filename;
            hr = CreateWICTextureFromFile(device, load_path.c_str(), resource.GetAddressOf(), srv);
        }
        else
        {
            hr = CreateDDSTextureFromFile(device, load_path.c_str(), resource.GetAddressOf(), srv);
        }

        // 読み込み失敗時のエラー情報を出力
        if (FAILED(hr))
        {
            std::wstring debug = L"\n読み込みファイル: " + load_path.wstring() + L"\n絶対パス: " +
                                 std::filesystem::absolute(load_path).wstring() + L"\nファイル存在: " +
                                 (std::filesystem::exists(load_path) ? L"YES" : L"NO") + L"\nHRESULT: ";

            wchar_t hr_string[16];
            swprintf_s(hr_string, L"%08X", static_cast<unsigned int>(hr));
            debug += hr_string;
            debug += L"\n";

            OutputDebugStringW(debug.c_str());
            return hr;
        }

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        if (FAILED(hr))
        {
            OutputDebugStringW((L"Failed to load texture: " + std::wstring(filename) + L"\n").c_str());
            return hr;
        }

        // デバッグ名(リーク調査用)。キャッシュヒット時は付け済みなのでここだけ
        {
            const std::string name = WideToUtf8(filename);
            D3D11Helper::SetDebugName(resource.Get(), "TEX:" + name);
            D3D11Helper::SetDebugName(*srv, "SRV:" + name);
        }

        resources.insert(std::make_pair(std::wstring(filename), *srv));
    }

    if (!resource)
    {
        OutputDebugStringW((L"Resource is null: " + std::wstring(filename) + L"\n").c_str());
        return E_FAIL;
    }

    if (texture2d_desc)
    {
        ComPtr<ID3D11Texture2D> texture2d;

        hr = resource->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(texture2d.GetAddressOf()));

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        if (SUCCEEDED(hr) && texture2d)
        {
            texture2d->GetDesc(texture2d_desc);
        }
    }

    return hr;
}

void ReleaseAllTextures()
{
    resources.clear();
}

HRESULT LoadTextureFromMemory(ID3D11Device* device, const void* data, size_t size, ID3D11ShaderResourceView** srv)
{
    HRESULT hr = {S_OK};
    ComPtr<ID3D11Resource> resource;

    hr = CreateDDSTextureFromMemory(device, reinterpret_cast<const uint8_t*>(data),
                                    size, resource.GetAddressOf(), srv);
    if (hr != S_OK)
    {
        hr = CreateWICTextureFromMemory(device, reinterpret_cast<const uint8_t*>(data),
                                        size, resource.GetAddressOf(), srv);
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    if (SUCCEEDED(hr))
    {
        D3D11Helper::SetDebugName(resource.Get(), "TEX:FromMemory");
        D3D11Helper::SetDebugName(*srv, "SRV:FromMemory");
    }
    return hr;
}

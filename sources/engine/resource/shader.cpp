#include <WICTextureLoader.h>
using namespace DirectX;

#include <wrl.h>
using namespace Microsoft::WRL;

#include <string>
#include <map>
using namespace std;
#include "engine/system/utility/misc.h"
#include <memory>
#include "shader.h"

HRESULT CreateVSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11VertexShader** vertex_shader,
                        ID3D11InputLayout** input_layout, D3D11_INPUT_ELEMENT_DESC* input_element, UINT num_elements)
{
    FILE* fp = {nullptr};
    fopen_s(&fp, cso_filename, "rb");
    _ASSERT_EXPR_A(fp, "CSO File not found");

    fseek(fp, 0, SEEK_END);
    long csoSZ = {ftell(fp)};
    fseek(fp, 0, SEEK_SET);

    std::unique_ptr<unsigned char[]> csoData{std::make_unique<unsigned char[]>(csoSZ)};
    fread(csoData.get(), csoSZ, 1, fp);
    fclose(fp);

    HRESULT hr = S_OK;
    hr = device->CreateVertexShader(csoData.get(), csoSZ, nullptr, vertex_shader);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    if (input_layout)
    {
        hr = device->CreateInputLayout(input_element, num_elements,
                                       csoData.get(), csoSZ, input_layout);
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }
    return hr;
}

HRESULT CreatePSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11PixelShader** pixel_shader)
{
    FILE* fp = nullptr;
    fopen_s(&fp, cso_filename, "rb");
    _ASSERT_EXPR_A(fp, "CSO File not found");

    fseek(fp, 0, SEEK_END);
    long csoSZ = {ftell(fp)};
    fseek(fp, 0, SEEK_SET);

    std::unique_ptr<unsigned char[]> csoData{std::make_unique<unsigned char[]>(csoSZ)};
    fread(csoData.get(), csoSZ, 1, fp);
    fclose(fp);

    HRESULT hr = S_OK;
    hr = device->CreatePixelShader(csoData.get(), csoSZ, nullptr, pixel_shader);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    return hr;
}

HRESULT CreateGSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11GeometryShader** geometry_shader)
{
    FILE* fp = nullptr;
    fopen_s(&fp, cso_filename, "rb");
    _ASSERT_EXPR_A(fp, "CSO File not found");

    fseek(fp, 0, SEEK_END);
    long csoSz = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    std::unique_ptr<unsigned char[]> csoData = std::make_unique<unsigned char[]>(csoSz);
    fread(csoData.get(), csoSz, 1, fp);
    fclose(fp);

    HRESULT hr = S_OK;
    hr = device->CreateGeometryShader(csoData.get(), csoSz, nullptr, geometry_shader);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    return hr;
}

HRESULT CreateCSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11ComputeShader** compute_shader)
{
    FILE* fp = nullptr;
    fopen_s(&fp, cso_filename, "rb");
    _ASSERT_EXPR_A(fp, "CSO File not found");

    fseek(fp, 0, SEEK_END);
    long csoSz = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    std::unique_ptr<unsigned char[]> csoData = std::make_unique<unsigned char[]>(csoSz);
    fread(csoData.get(), csoSz, 1, fp);
    fclose(fp);

    HRESULT hr = S_OK;
    hr = device->CreateComputeShader(csoData.get(), csoSz, nullptr, compute_shader);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    return hr;
}

HRESULT CreateHSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11HullShader** hull_shader)
{
    FILE* fp = nullptr;
    fopen_s(&fp, cso_filename, "rb");
    _ASSERT_EXPR_A(fp, "CSO File not found");

    fseek(fp, 0, SEEK_END);
    long csoSz = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    std::unique_ptr<unsigned char[]> csoData = std::make_unique<unsigned char[]>(csoSz);
    fread(csoData.get(), csoSz, 1, fp);
    fclose(fp);

    HRESULT hr = S_OK;
    hr = device->CreateHullShader(csoData.get(), csoSz, nullptr, hull_shader);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    return hr;
}

HRESULT CreateDSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11DomainShader** domain_shader)
{
    FILE* fp = nullptr;
    fopen_s(&fp, cso_filename, "rb");
    _ASSERT_EXPR_A(fp, "CSO File not found");

    fseek(fp, 0, SEEK_END);
    long csoSz = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    std::unique_ptr<unsigned char[]> csoData = std::make_unique<unsigned char[]>(csoSz);
    fread(csoData.get(), csoSz, 1, fp);
    fclose(fp);

    HRESULT hr = S_OK;
    hr = device->CreateDomainShader(csoData.get(), csoSz, nullptr, domain_shader);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    return hr;
}

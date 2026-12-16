#ifndef CONSTANT_BUFFER_MANAGER_H_
#define CONSTANT_BUFFER_MANAGER_H_

#include <d3d11.h>
#include <wrl.h>
#include <unordered_map>
#include <string>
#include "engine/system/utility/misc.h"

#define CHECK_CBUFFER(T) \
    static_assert(sizeof(T) % 16 == 0, #T " must be 16-byte multiple")

// 0 : scene
// 1 : primitive
// 2 : joint
// 3 :
// 4 :
// 5 : post_effect

#define SCENE_CB_SLOT 0
#define PRIMITIVE_CB_SLOT 1
#define JOINT_CB_SLOT 2
#define OCEAN_OBJECT_CB_SLOT 3
#define OCEAN_WAVE_CB_SLOT 4

#define POST_PROCESS_CB_SLOT 5
#define WATER_QUERY_CB_SLOT 5

#define ENVIRONMENT_CB_SLOT 6
#define RIPPLE_CB_SLOT 7
#define SHADOW_CB_SLOT 8
#define COMPUTE_PARTICLE_CB_SLOT 9

template <typename T>
class ConstantBuffer
{
public:
    ConstantBuffer(ID3D11Device* device) : device_(device)
    {
        D3D11_BUFFER_DESC desc = {};
        desc.ByteWidth = (sizeof(T) + 0x0f) & ~0x0f;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        desc.MiscFlags = 0;
        desc.StructureByteStride = 0;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.CPUAccessFlags = 0;

        D3D11_SUBRESOURCE_DATA init = {};
        init.pSysMem = &data_;
        init.SysMemPitch = 0;
        init.SysMemSlicePitch = 0;

        HRESULT hr = device->CreateBuffer(&desc, &init, buffer_.GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    T* GetData() { return &data_; }

    // 定数バッファ更新
    void UpdateBuffer(ID3D11DeviceContext* immediate_context, UINT slot)
    {
        immediate_context->UpdateSubresource(buffer_.Get(), 0, nullptr, &data_, 0, 0);
        immediate_context->VSSetConstantBuffers(slot, 1, buffer_.GetAddressOf());
        immediate_context->PSSetConstantBuffers(slot, 1, buffer_.GetAddressOf());
        immediate_context->GSSetConstantBuffers(slot, 1, buffer_.GetAddressOf());
        immediate_context->CSSetConstantBuffers(slot, 1, buffer_.GetAddressOf());
    }

private:
    ID3D11Device* device_;
    T data_ = {};
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer_;
};

#endif // CONSTANT_BUFFER_MANAGER_H_

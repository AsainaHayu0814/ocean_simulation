#ifndef COMPUTE_PARTICLE_SYSTEM_H_
#define COMPUTE_PARTICLE_SYSTEM_H_

#include <d3d11.h>
#include <wrl.h>
#include <DirectXMath.h>

#include <vector>
#include <memory>

#include "engine/system/utility/d3d11_helper.h"

template <typename T>
class ConstantBuffer;

class ComputeParticleSystem
{
public:
    // パーティクル生成用構造体
    struct EmitParticleData
    {
        DirectX::XMFLOAT4 parameter;

        DirectX::XMFLOAT4 position = {0, 0, 0, 0};
        DirectX::XMFLOAT4 rotation = {0, 0, 0, 0};
        DirectX::XMFLOAT4 scale = {1, 1, 1, 0};

        DirectX::XMFLOAT4 velocity = {0, 0, 0, 0};
        DirectX::XMFLOAT4 acceleration = {0, 0, 0, 0};

        DirectX::XMFLOAT4 color = {1, 1, 1, 1};
    };

    // パーティクル構造体
    struct ParticleData
    {
        DirectX::XMFLOAT4 parameter;

        DirectX::XMFLOAT4 position;
        DirectX::XMFLOAT4 rotation;
        DirectX::XMFLOAT4 scale;

        DirectX::XMFLOAT4 velocity;
        DirectX::XMFLOAT4 acceleration;
        DirectX::XMFLOAT4 texcoord;
        DirectX::XMFLOAT4 color;
    };

    // 汎用情報定義
    struct ParticleConstants
    {
        DirectX::XMUINT2 texture_split_count;
        UINT system_num_particles;
        UINT total_emit_count;
    };

    enum BillboardType : uint32_t
    {
        BILLBOARD_SCREEN = 0,
        BILLBOARD_Y_AXIS,
        BILLBOARD_VELOCITY,
        BILLBOARD_STRETCH,
    };

    // DispatchIndirect用構造体
    using dispatch_indirect = DirectX::XMUINT3;

    // DrawIndirect用バッファ
    D3D11Helper::BufferResource indirect_data_buffer_resource_;

public:
    ComputeParticleSystem(
        ID3D11Device* device,
        UINT particles_count,
        const wchar_t* texture_path,
        DirectX::XMUINT2 split_count = DirectX::XMUINT2(1, 1));

    ~ComputeParticleSystem();

    void Emit(const EmitParticleData& data);

    void Update(
        ID3D11DeviceContext* immediate_context,
        float elapsed_time);

    void Render(ID3D11DeviceContext* immediate_context);

private:
    UINT num_particles_;
    UINT num_emit_particles_;

    bool one_shot_initialize_;

    DirectX::XMUINT2 texture_split_count_;

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>
        shader_resource_view_;

    std::vector<EmitParticleData> emit_particles_;

    std::unique_ptr<ConstantBuffer<ParticleConstants>> particle_cb_;

    // パーティクルバッファ
    D3D11Helper::BufferResource particle_data_buffer_resource_;

    // 未使用パーティクル番号を格納したAppend/Consumeバッファ
    D3D11Helper::BufferResource particle_append_consume_buffer_resource_;

    // パーティクル生成情報を格納したバッファ
    D3D11Helper::BufferResource particle_emit_buffer_resource_;
};

#endif // COMPUTE_PARTICLE_SYSTEM_H_

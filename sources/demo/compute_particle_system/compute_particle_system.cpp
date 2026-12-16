#include "compute_particle_system.h"

#include <algorithm>

#include "engine/core/graphics.h"

#include "engine/resource/texture.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/resource/buffer/constants_buffer.h"

#include "engine/system/utility/misc.h"

namespace
{
    // パーティクルスレッド数
    constexpr UINT kNumParticleThread = 1024;

    // 00バイト目：現在のパーティクル総数
    constexpr UINT kNumCurrentParticleOffset = 0;

    // 04バイト目：1フレーム前のパーティクル総数
    constexpr UINT kNumPreviousParticleOffset = kNumCurrentParticleOffset + sizeof(UINT);

    // 08バイト目：パーティクル破棄数
    constexpr UINT kNumDeadParticleOffset = kNumPreviousParticleOffset + sizeof(UINT);

    // 12バイト目：DispatchIndirect情報
    constexpr UINT kEmitDispatchIndirectOffset = kNumDeadParticleOffset + sizeof(UINT);

    constexpr UINT kDrawIndirectSize =
        kEmitDispatchIndirectOffset + sizeof(ComputeParticleSystem::dispatch_indirect);
}

ComputeParticleSystem::ComputeParticleSystem(
    ID3D11Device* device,
    UINT particles_count,
    const wchar_t* texture_path,
    DirectX::XMUINT2 split_count)
{
    HRESULT hr = S_OK;

    D3D11_TEXTURE2D_DESC desc = {};
    hr = LoadTextureFromFile(device, texture_path, shader_resource_view_.GetAddressOf(), &desc);

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // パーティクル数をスレッド数に合わせて制限
    num_particles_ = ((particles_count + (kNumParticleThread - 1)) / kNumParticleThread) * kNumParticleThread;
    num_emit_particles_ = std::min<UINT>(num_particles_, 10000u); // 1Fでの生成制限数はテキトーに決めているのでここは要調整
    texture_split_count_ = split_count;
    one_shot_initialize_ = false;

    // 定数バッファ
    particle_cb_ = std::make_unique<ConstantBuffer<ParticleConstants>>(device);

    // パーティクルバッファ生成
    particle_data_buffer_resource_ = D3D11Helper::CreateStructuredBuffer<ParticleData>(device, num_particles_);

    // パーティクルの生成/破棄番号をため込むバッファ生成
    particle_append_consume_buffer_resource_ =
        D3D11Helper::CreateStructuredBuffer<UINT>(
            device, num_particles_, false, true, D3D11_BUFFER_UAV_FLAG_APPEND);

    // パーティクルエミット用バッファ生成
    particle_emit_buffer_resource_ =
        D3D11Helper::CreateStructuredBuffer<EmitParticleData>(
            device, num_emit_particles_, true, false);

    // パーティクルの更新・描画数削減の止めのバッファ生成
    indirect_data_buffer_resource_ = D3D11Helper::CreateIndirectArgsBuffer(device, kDrawIndirectSize);
}

ComputeParticleSystem::~ComputeParticleSystem()
{
}

void ComputeParticleSystem::Emit(const EmitParticleData& data)
{
    if (emit_particles_.size() >= num_emit_particles_)
        return;

    emit_particles_.emplace_back(data);
}

void ComputeParticleSystem::Update(ID3D11DeviceContext* immediate_context, float elapsed_time)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

    // 定数バッファ設定
    {
        // 定数バッファ更新
        ParticleConstants* data = particle_cb_->GetData();
        data->texture_split_count = texture_split_count_;
        data->system_num_particles = num_particles_;
        data->total_emit_count = static_cast<UINT>(emit_particles_.size());
        particle_cb_->UpdateBuffer(immediate_context, COMPUTE_PARTICLE_CB_SLOT);
    }

    // SRV/UAV設定
    {
        immediate_context->CSSetShaderResources(0, 1, particle_emit_buffer_resource_.srv.GetAddressOf());

        ID3D11UnorderedAccessView* uavs[] =
            {
                particle_data_buffer_resource_.uav.Get(),
                particle_append_consume_buffer_resource_.uav.Get(),
                indirect_data_buffer_resource_.uav.Get(),
            };
        immediate_context->CSSetUnorderedAccessViews(0, _countof(uavs), uavs, nullptr);
    }

    // 初期化処理
    if (!one_shot_initialize_)
    {
        one_shot_initialize_ = true;
        sm.Bind("compute_particle_init_cs");
        immediate_context->Dispatch(num_particles_ / kNumParticleThread, 1, 1);
    }

    // フレーム開始時の処理
    {
        // 現在フレームでのパーティクル総数を算出
        // それに合わせて各種設定を行う
        sm.Bind("compute_particle_begin_frame_cs");
        immediate_context->Dispatch(1, 1, 1);
    }

    // エミット処理
    if (!emit_particles_.empty())
    {
        // エミットバッファ更新
        D3D11_BOX write_box = {};
        write_box.left = 0;
        write_box.right = static_cast<UINT>(emit_particles_.size() * sizeof(EmitParticleData));
        write_box.top = 0;
        write_box.bottom = 1;
        write_box.front = 0;
        write_box.back = 1;
        immediate_context->UpdateSubresource(particle_emit_buffer_resource_.buffer.Get(),
                                             0,
                                             &write_box,
                                             emit_particles_.data(),
                                             static_cast<UINT>(emit_particles_.size() *
                                                               sizeof(EmitParticleData)),
                                             0);
        sm.Bind("compute_particle_emit_cs");
        immediate_context->DispatchIndirect(indirect_data_buffer_resource_.buffer.Get(), kEmitDispatchIndirectOffset);
        emit_particles_.clear();
    }

    // 更新処理
    {
        sm.Bind("compute_particle_update_cs");
        immediate_context->Dispatch(num_particles_ / kNumParticleThread, 1, 1);
    }

    // フレーム終了時の処理
    {
        // 総パーティクル数を変動させる
        sm.Bind("compute_particle_end_frame_cs");
        immediate_context->Dispatch(1, 1, 1);
    }

    // UAV設定
    {
        ID3D11UnorderedAccessView* uavs[] = {
            nullptr,
            nullptr,
            nullptr,
            nullptr,
        };
        immediate_context->CSSetUnorderedAccessViews(0, _countof(uavs), uavs, nullptr);
    }
}

void ComputeParticleSystem::Render(ID3D11DeviceContext* immediate_context)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

    // 点描画設定
    immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);

    // シェーダー設定
    sm.Bind("compute_particle_render_vs");
    sm.Bind("compute_particle_render_gs");
    sm.Bind("compute_particle_render_ps");

    // 入力レイアウト設定
    immediate_context->IASetInputLayout(nullptr);

    // リソース設定
    immediate_context->PSSetShaderResources(0, 1, shader_resource_view_.GetAddressOf());
    immediate_context->GSSetShaderResources(0, 1, particle_data_buffer_resource_.srv.GetAddressOf());

    // バッファクリア
    ID3D11Buffer* clear_buffer[] = {nullptr};
    UINT strides[] = {0};
    UINT offsets[] = {0};
    immediate_context->IASetVertexBuffers(0, 1, clear_buffer, strides, offsets);
    immediate_context->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);

    // パーティクル情報分描画コール
    immediate_context->Draw(num_particles_, 0);

    // シェーダ無効化
    sm.UnBindAll();

    // リソースクリア
    D3D11Helper::ReleasePSSrvs(immediate_context, 0, 1);
    D3D11Helper::ReleaseGSSrvs(immediate_context, 0, 1);
}

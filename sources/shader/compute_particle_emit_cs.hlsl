#include "compute_particle_common.hlsli"

//  パーティクルを生成するCS
//  CPUが用意した生成情報(emit_particle_butter)を、未使用のパーティクルの枠へコピーして誕生させる。
//  1スレッドで1個のパーティクルを生成する。
//  起動数は compute_particle_begin_frame_cs が計算した値を DispatchIndirect で受け取るため、
//  総数の上限を超えた分は生成されない。

RWStructuredBuffer<ParticleData> particle_data_buffer     : register(u0);  //  パーティクル管理バッファ
ConsumeStructuredBuffer<uint> particle_pool_buffer        : register(u1);  //  パーティクル番号管理バッファ(末尾から取出専用)

StructuredBuffer<EmitParticleData> emit_particle_butter : register(t0); //  パーティクル生成情報バッファ

[numthreads(1, 1, 1)]
void main(uint3 dispatch_thread_id : SV_DispatchThreadID)
{
    //  未使用リストの末尾から未使用パーティクルのインデックスを取得
    //  Consume はスレッド間で重複せずに取り出せるため、同じ枠を取り合わない
    uint particle_index = particle_pool_buffer.Consume();
    uint emit_index = dispatch_thread_id.x;

    //  パーティクル生成処理
    //  parameter.z は生存フラグ(1.0 : 生存)。更新CSはこのフラグが立っているものだけ処理する
    particle_data_buffer[particle_index].parameter.x = emit_particle_butter[emit_index].parameter.x;
    particle_data_buffer[particle_index].parameter.y = emit_particle_butter[emit_index].parameter.y;
    particle_data_buffer[particle_index].parameter.z = 1.0f;
    particle_data_buffer[particle_index].parameter.w = emit_particle_butter[emit_index].parameter.w;

    particle_data_buffer[particle_index].position = emit_particle_butter[emit_index].position;
    particle_data_buffer[particle_index].rotation = emit_particle_butter[emit_index].rotation;
    particle_data_buffer[particle_index].scale = emit_particle_butter[emit_index].scale;
    particle_data_buffer[particle_index].velocity = emit_particle_butter[emit_index].velocity;
    particle_data_buffer[particle_index].acceleration = emit_particle_butter[emit_index].acceleration;
    particle_data_buffer[particle_index].color = emit_particle_butter[emit_index].color;
}

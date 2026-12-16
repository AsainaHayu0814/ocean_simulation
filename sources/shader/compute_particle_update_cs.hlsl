#include "compute_particle_common.hlsli"

#include "scene_common.hlsli"

//  パーティクルを1フレーム分更新するCS
//  生存しているパーティクルについて、寿命の消化、消滅判定、移動、
//  描画用のUVと透明度の計算を行う。1スレッドで1個のパーティクルを処理する。
//  消滅したパーティクルは、番号を未使用リストに戻して次の生成で再利用できるようにし、
//  消滅数をカウントする(総数の更新は compute_particle_end_frame_cs で行う)。

RWStructuredBuffer<ParticleData>   particle_data_buffer   : register(u0);   //  パーティクル管理バッファ
AppendStructuredBuffer<uint>       particle_unused_buffer : register(u1);   //  パーティクル番号管理バッファ(末尾への追加専用)
RWByteAddressBuffer                indirect_data_buffer   : register(u2);   //  インダイレクト用バッファ
RWStructuredBuffer<ParticleHeader> particle_header_buffer : register(u3);   //  パーティクルヘッダー管理バッファ

[numthreads(NUM_PARTICLE_THREAD, 1, 1)]
void main(uint3 dispatch_thread_id : SV_DispatchThreadID)
{
    uint index = dispatch_thread_id.x;

    //  有効フラグが立っているものだけ処理
    if (particle_data_buffer[index].parameter.z < 0.0f)
        return;

    //  残りの生存時間(parameter.y)を、経過した時間の分だけ減らす
    particle_data_buffer[index].parameter.y -= delta_time;
    if (particle_data_buffer[index].parameter.y < 0)
    {
        //  寿命が付きたら未使用リストに追加
        particle_data_buffer[index].parameter.z = -1.0f; //  生存フラグを初期化しておく
        particle_unused_buffer.Append(index);

        //  死亡数をカウントする
        //  多数のスレッドが同時に加算するため、InterlockedAdd で安全に足す
        uint dummy;

        indirect_data_buffer.InterlockedAdd(IndirectArgumentsNumDeadParticle, 1, dummy);
        return;
    }

    //  海面に落ちた場合の消滅 --------------------------
    //  寿命が残っていても、海面(Y = 0)以下になったら寿命切れと同じように消す
    //  ---------------------------------------------------
    const float SeaLevel = 0.0f;

    if (particle_data_buffer[index].position.y <= SeaLevel)
    {
        particle_data_buffer[index].parameter.z = -1.0f;

        particle_unused_buffer.Append(index);

        uint dummy;
        indirect_data_buffer.InterlockedAdd(
        IndirectArgumentsNumDeadParticle,
        1,
        dummy);

        return;
    }

    //  速度更新
    //  加速度で速度を、速度で位置を動かす(速度を先に更新してから位置を動かす)
    particle_data_buffer[index].velocity.xyz += particle_data_buffer[index].acceleration.xyz * delta_time;

    //  位置更新
    particle_data_buffer[index].position.xyz += particle_data_buffer[index].velocity.xyz * delta_time;

    //  切り取り座標を算出
    //  1枚のテクスチャを texture_split_count で碁盤の目に分割し、
    //  パーティクルの種類(parameter.x)に対応するコマを切り出すUV範囲を求める
    //  (uv : 切り出し開始位置, w, h : 1コマの大きさ)
    uint type = (uint) (particle_data_buffer[index].parameter.x + 0.5f);
    float w = 1.0 / texture_split_count.x;
    float h = 1.0 / texture_split_count.y;
    float2 uv = float2((type % texture_split_count.x) * w, (type / texture_split_count.x) * h);
    particle_data_buffer[index].texcoord.xy = uv;
    particle_data_buffer[index].texcoord.zw = float2(w, h);

    //  徐々に透明にしていく
    //  残り生存時間が1秒を切ると、残り時間に比例して透明になり、消える瞬間に急に途切れない
    particle_data_buffer[index].color.a = saturate(particle_data_buffer[index].parameter.y);
}

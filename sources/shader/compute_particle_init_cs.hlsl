#include "compute_particle_common.hlsli"

//  パーティクルの管理バッファを初期化するCS (最初の1回だけ実行)
//  全てのパーティクルを「未使用」にして、未使用リストに全ての番号を登録する。
//  以降は、生成時にリストから番号を取り出し、消滅時にリストへ戻す(プール方式)。
//  これにより、GPU上だけで、メモリの確保や解放をせずに生成と消滅を管理できる。

RWStructuredBuffer<ParticleData> particle_data_buffer : register(u0); //  パーティクル管理バッファ
AppendStructuredBuffer<int> particle_unused_buffer : register(u1); //  パーティクル番号管理バッファ(末尾への追加専用)

[numthreads(NUM_PARTICLE_THREAD, 1, 1)]
void main(uint3 dispatch_thread_id : SV_DispatchThreadID)
{
    int index = dispatch_thread_id.x;

    //  パーティクル情報初期化
    particle_data_buffer[index].parameter.z = -1.0f;

    //  未使用リスト(AppendStructuredBuffer)の末尾に追加
    particle_unused_buffer.Append(index);
}

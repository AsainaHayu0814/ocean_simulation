#include "compute_particle_common.hlsli"

//  フレーム終了時に、パーティクルの総数を確定させるCS
//  更新CS(compute_particle_update_cs)は、消滅したパーティクルの数を
//  多数のスレッドから InterlockedAdd で数えている。
//  ここでその数を総数から引き、次のフレームの開始時に使う総数にする。
//  カウンターを1か所で更新するだけなので、1スレッドで実行する。

RWByteAddressBuffer indirect_data_buffer : register(u2);

[numthreads(1, 1, 1)]
void main()
{
    //  死亡カウンターを取得&初期化
    uint destroy_counter = indirect_data_buffer.Load(IndirectArgumentsNumDeadParticle);
    indirect_data_buffer.Store(IndirectArgumentsNumDeadParticle, 0);

    //  現在フレームでのパーティクル総数を再計算
    uint current_num_particle = indirect_data_buffer.Load(IndirectArgumentsNumCurrentParticle);
    indirect_data_buffer.Store(IndirectArgumentsNumCurrentParticle, current_num_particle - destroy_counter);
}

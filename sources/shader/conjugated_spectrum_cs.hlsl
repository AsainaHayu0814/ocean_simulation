#include "spectrum_functions.hlsli"

#include "ocean_common.hlsli"
#include "utility.hlsli"

// h0(k) と、h0(-k) の複素共役を1枚のテクスチャにまとめるCS ----------------------
// 時刻 t の周波数成分は次の式で表される。
//   h(k, t) = h0(k) * e^(iωt) + conj(h0(-k)) * e^(-iωt)
// この式で必要な h0(k) と conj(h0(-k)) を、time_dependent_spectrum_cs が
// 1回の読み込みで取れるように、先に1枚へまとめておく (初期スペクトルは変化しないので1回だけでよい)。
// 2つの項を足す形にすることで、逆FFT後の海面の高さが虚数にならず、実数になる。
// -------------------------------------------------------------------------

RWTexture2D<float> debug : register(u3);

[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID)
{
    // 現在の周波数成分 h0(k)
    float2 h0k = h0k_tex[id.xy];

    // 対称位置にある周波数成分 h0(-k) を取得
    float2 h0_minus_k = h0k_tex[uint2(
    (fft_size - id.x) % fft_size,
    (fft_size - id.y) % fft_size)];

    // h0(k) と h0(-k)^* を1つのテクスチャに格納
    h0_tex[id.xy] = float4(h0k.x, h0k.y, h0_minus_k.x, -h0_minus_k.y);

}

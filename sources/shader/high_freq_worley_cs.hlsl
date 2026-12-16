#include "perlin_worley_noise.hlsli"

// 雲の細部(縁の削り込み)に使う高周波ノイズを3Dテクスチャに生成するCS --------
// 低周波ノイズ(low_freq_perlin_worley_cs)で作った基本形状は輪郭がなめらかなため、
// より細かいノイズで縁を削り、雲らしいモコモコした質感を出す。
// 計算が重いため、保存済みの .dds が無い初回起動時にだけ実行して .dds に保存し、
// 以降はそれを読み込んで使う (volumetric_cloudscapes.cpp)。
// 雲のレイマーチング側では、雲が存在する可能性がある場所でだけサンプリングされる
// (volumetric_cloud_common.hlsli)。
//
// R, G, B : 周波数を1倍・2倍・4倍にした Worley fbm
// ------------------------------------------------------------------------

// 計算結果の出力先
RWTexture3D<float4> low_freq_perlin_worley : register(u0);

#define HIGH_FREQ_WORLEY_DIMENSIONS 32
#define HIGH_FREQ_WORLEY_NUMTHREADS 8
[numthreads(HIGH_FREQ_WORLEY_NUMTHREADS, HIGH_FREQ_WORLEY_NUMTHREADS, HIGH_FREQ_WORLEY_NUMTHREADS)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    // ノイズの基準周波数 (テクスチャ内で繰り返すセル数) ---------------------
    // 端が繋がるノイズなので、テクスチャを繰り返して貼っても継ぎ目が出ない
    // -------------------------------------------------------------------
    const float freq = 4.0;

    // ボクセル座標を 0 から 1 のテクスチャ座標に変換
    float3 uvw = (float3) (dtid) / HIGH_FREQ_WORLEY_DIMENSIONS;

    // 周波数を変えた Worley fbm を R, G, B に格納 (細かさの異なる3段階の削り込み用)
    float4 color = 0;
    color.r = WorleyFBM(uvw, freq * 1.0);
    color.g = WorleyFBM(uvw, freq * 2.0);
    color.b = WorleyFBM(uvw, freq * 4.0);
    color.a = 1.0;

    low_freq_perlin_worley[dtid] = color;
}

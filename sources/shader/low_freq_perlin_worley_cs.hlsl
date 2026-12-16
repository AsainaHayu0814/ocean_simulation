#include "perlin_worley_noise.hlsli"

// 雲の基本形状に使う低周波ノイズを3Dテクスチャに生成するCS ------------------
// 雲の大まかな塊(形・密度)は、このテクスチャをレイマーチング中にサンプリングして決める。
// ノイズの計算は重いため、保存済みの .dds が無い初回起動時にだけ実行し、
// 結果を .dds に保存して以降はそれを読み込んで使う (volumetric_cloudscapes.cpp)。
// 手法は Andrew Schneider の "Real-Time Volumetric Cloudscapes" に基づく。
//
// R : Perlin-Worley ノイズ (雲の基本的な塊)
// G, B, A : 周波数を1倍・2倍・4倍にした Worley fbm
//           (雲のモコモコした形のばらつきを作る。3つを重み付けして合成して使う)
// -----------------------------------------------------------------------

// 計算結果の出力先
RWTexture3D<float4> low_freq_perlin_worley : register(u0);

#define LOW_FREQ_PERLIN_WORLEY_DIMENSIONS 128
#define LOW_FREQ_PERLIN_WORLEY_NUMTHREADS 8
[numthreads(LOW_FREQ_PERLIN_WORLEY_NUMTHREADS, LOW_FREQ_PERLIN_WORLEY_NUMTHREADS, LOW_FREQ_PERLIN_WORLEY_NUMTHREADS)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    // ノイズの基準周波数 (テクスチャ内で繰り返すセル数) ---------------------
    // ノイズは周波数を使って端が繋がるように作られているため、
    // 雲の描画時にテクスチャを繰り返して貼っても継ぎ目が出ない
    // -------------------------------------------------------------------
    const float freq = 4.0;

    // ボクセル座標を 0 から 1 のテクスチャ座標に変換
    float3 uvw = (float3) (dtid) / LOW_FREQ_PERLIN_WORLEY_DIMENSIONS;

    // Perlin fbm (7オクターブ) ---------------------------------------------
    // perlin_fbm は正負の値を返すため、lerp で 0 から 1 側に寄せる
    // さらに abs(2x - 1) で谷を折り返し、丸みのある山形(billowy)のノイズにする
    // -----------------------------------------------------------------------
    float pfbm = lerp(1.0, PerlinFBM(uvw, freq /*4.0*/, 7), 0.5);
    pfbm = abs(pfbm * 2.0 - 1.0); // billowy perlin noise

    // Worley fbm を周波数を変えて G, B, A に格納 -------------------------
    // 低い周波数の大きな塊から、高い周波数の細かな塊まで用意しておく
    // -----------------------------------------------------------------
    float4 color = 0;
    color.g = WorleyFBM(uvw, freq * 1.0);
    color.b = WorleyFBM(uvw, freq * 2.0);
    color.a = WorleyFBM(uvw, freq * 4.0);

    // Perlin-Worley ------------------------------------------------------------
    // Perlin ノイズの値域 [0, 1] を [Worley fbm, 1] に押し込む
    // Perlin の滑らかな広がりと、Worley の丸い塊の形を併せ持つ、雲の基本形状になる
    // ---------------------------------------------------------------------------
    color.r = Remap(pfbm, 0.0, 1.0, color.g, 1.0); // perlin-worley

    low_freq_perlin_worley[dtid] = color;
}

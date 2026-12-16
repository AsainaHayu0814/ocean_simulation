#include "ripple_common.hlsli"

// 波紋の高さを1フレーム分進める(波動方程式を解く)CS --------------------------
// 前フレームと現在フレームの高さから、次フレームの高さを計算する。
// ripple_spawn_cs で与えた高さが、周囲に波として伝わって広がり、
// 減衰して消えていく様子を再現する。
// 3枚のテクスチャ(前・現在・次)は、C++側で毎フレーム入れ替えて使い回す。
// -------------------------------------------------------------------------

// 1つ前のフレームの高さ
Texture2D<float> previous_height : register(t0);
Texture2D<float> current_height : register(t1);
RWTexture2D<float> next_height : register(u0);

[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID)
{
    uint width;
    uint height;
    next_height.GetDimensions(width, height);

    // テクスチャ範囲外のスレッドは処理しない
    if (id.x >= width || id.y >= height)
        return;

    int2 size = int2(width, height);
    int2 c = int2(id.x, id.y);

// 中心ピクセルの上下左右を取得する。端ではテクスチャ範囲内に制限する
    int2 l = max(c + int2(-1, 0), int2(0, 0));
    int2 r = min(c + int2(1, 0), size - 1);
    int2 d = max(c + int2(0, -1), int2(0, 0));
    int2 u = min(c + int2(0, 1), size - 1);

    // 1つ前と現在のフレームの水面高さを取得する
    float current = current_height[c];
    float previous = previous_height[c];

    // 周囲4点との差からラプラシアンを求め、水面の曲率に相当する変化を計算する
    float laplacian =
        current_height[l] +
        current_height[r] +
        current_height[u] +
        current_height[d] -
        current * 4.0f;

    // 波動方程式による次フレームの高さ ---------------------------------------
    // 2 * 現在 - 前回 : 勢い(速度)を保ったまま進める項
    // laplacian * 伝播速度 : 周囲より高い場所は下がり、低い場所は上がる力
    //                        (これが波を周囲へ伝える)
    // ---------------------------------------------------------------------
    float next = 2.0f * current - previous + laplacian * ripple_wave_speed;

    // 減衰係数を適用して、時間経過とともに波の振幅を小さくする
    next *= ripple_damping;

    // 次のフレームの水面高さを出力する
    next_height[id] = next;
}
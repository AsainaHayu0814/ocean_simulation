#include "ripple_common.hlsli"

// 雨粒などの波紋の発生源を、波紋の高さテクスチャへ書き込むCS ----------------
// CPU側が集めた発生源(位置・半径・強さ)のリストを受け取り、
// 各ピクセルで「そのピクセルに届く全ての発生源の影響」を足し合わせる。
// 書き込んだ高さは、ripple_update_cs の波動方程式によって外側へ広がっていく。
// ---------------------------------------------------------------------

// 波紋の発生源
struct RippleSource
{
    float2 world_position;
    float radius;
    float strength;
};

StructuredBuffer<RippleSource> ripple_sources : register(t0);
RWTexture2D<float> ripple_state : register(u0);

[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID)
{
    uint width;
    uint height;
    ripple_state.GetDimensions(width, height);

    // テクスチャ範囲外のスレッドは処理しない
    if (id.x >= width || id.y >= height)
        return;

    // ピクセル中心を基準にUVを求め、リップル領域内のワールド座標へ変換する
    float2 uv = (float2(id) + 0.5f) / float2(width, height);
    float2 world_position = ripple_center + (uv - 0.5f) * ripple_area;

    float ripple_height = 0.0f;

    uint source_count = min(ripple_source_count, 128u);
    // 各リップル発生源の影響を加算する
[loop]
    for (uint i = 0; i < source_count; ++i)
    {
        RippleSource source = ripple_sources[i];

        if (source.radius <= 0.0f)
            continue;
        
        // 発生源から現在のピクセルまでの距離を求める
        float dist = distance(world_position, source.world_position);

        // 影響半径の外側には波を発生させない
        if (dist > source.radius)
            continue;
        

        // 発生源の中心ほど強く、半径の端ほど弱くなる減衰を計算する
        float falloff = 1.0f - dist / source.radius;
        falloff *= falloff;

        // 減衰率を適用した波高を累積する
        ripple_height += falloff * source.strength;
    }

    // 既存の波高に各発生源からの波高を加算する
    ripple_state[id] += ripple_height;
}
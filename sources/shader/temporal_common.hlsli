#ifndef TEMPORAL_COMMON_HLSLI
#define TEMPORAL_COMMON_HLSLI

// ============================================================================
//  TAA (時間蓄積) 共通ヘッダー
//
//  TemporalAccumulator (C++) が b5 に書き込む定数と、
//  各エフェクトの TAA シェーダーで共通に使う処理をまとめる。
//
//  使い方:
//    #include "temporal_common.hlsli"
//    ...
//    float2 previous_uv;
//    if (!TemporalReprojectUV(world_pos, previous_uv)) return current;
//    ...
//    return lerp(history, current, TemporalBlendWeight(history_ok));
//
//  各エフェクト固有の部分 (アルファの扱い・クランプ方法・有効判定) は
//  それぞれのシェーダー側に残す。
// ============================================================================

// TemporalConstants (C++) と並びを一致させること (行列が先頭)
cbuffer TEMPORAL_CONSTANT_BUFFER : register(b5)
{
    row_major float4x4 previous_view_projection;

    float current_frame_weight; // 今フレームの混合率 (小さいほど履歴寄り)
    float history_valid; // 1: 履歴を使う / 0: 今フレームのみ
    float position_threshold; // 履歴を棄却する位置ズレの上限 (ワールド単位)
    float temporal_pad_;
};

// 今フレームのワールド位置を、前フレームの画面UVへ投影する。
// 前フレームで見えていない (カメラの後ろ・画面外) なら false を返す。
bool TemporalReprojectUV(float3 world_position, out float2 previous_uv)
{
    previous_uv = float2(0.0f, 0.0f);

    float4 previous_clip = mul(float4(world_position, 1.0f), previous_view_projection);

    // カメラの後ろ、または投影できない
    if (previous_clip.w <= 0.00001f)
        return false;

    previous_clip.xyz /= previous_clip.w;

    previous_uv.x = previous_clip.x * 0.5f + 0.5f;
    previous_uv.y = -previous_clip.y * 0.5f + 0.5f;

    // 前フレームの画面外
    if (previous_uv.x < 0.0f || previous_uv.x > 1.0f ||
        previous_uv.y < 0.0f || previous_uv.y > 1.0f)
    {
        return false;
    }

    return true;
}

// 今フレームと履歴の位置が近いか (同じ場所を見ているか)
bool TemporalIsPositionConsistent(float3 world_position, float3 history_world_position)
{
    float3 delta = world_position - history_world_position;
    return dot(delta, delta) <= position_threshold * position_threshold;
}

// 今フレームの混合率。履歴が使えないときは 1 (今フレームのみ)
float TemporalBlendWeight(bool history_ok)
{
    return (history_valid > 0.5f && history_ok) ? saturate(current_frame_weight) : 1.0f;
}

// 非プリマルチプライド (rgb, a) <-> プリマルチプライド (rgb*a, a)
float4 TemporalToPremultiplied(float4 c)
{
    return float4(c.rgb * c.a, c.a);
}

float4 TemporalFromPremultiplied(float4 c)
{
    float inv = c.a > 1e-4f ? rcp(c.a) : 0.0f;
    return float4(c.rgb * inv, c.a);
}

// 履歴を、プリマルチプライド空間で手動バイリニア補間して読む
// (履歴が非プリマルチプライドで保存されているとき、縁の色が滲まないようにする)
float4 TemporalSampleHistoryPremultiplied(Texture2D<float4> history_texture, float2 uv)
{
    float2 dims;
    history_texture.GetDimensions(dims.x, dims.y);

    float2 p = uv * dims - 0.5f;
    int2 base = int2(floor(p));
    float2 f = frac(p);

    int2 lo = int2(0, 0);
    int2 hi = int2(dims) - 1;

    float4 c00 = TemporalToPremultiplied(history_texture.Load(int3(clamp(base + int2(0, 0), lo, hi), 0)));
    float4 c10 = TemporalToPremultiplied(history_texture.Load(int3(clamp(base + int2(1, 0), lo, hi), 0)));
    float4 c01 = TemporalToPremultiplied(history_texture.Load(int3(clamp(base + int2(0, 1), lo, hi), 0)));
    float4 c11 = TemporalToPremultiplied(history_texture.Load(int3(clamp(base + int2(1, 1), lo, hi), 0)));

    return lerp(lerp(c00, c10, f.x), lerp(c01, c11, f.x), f.y);
}

#endif // TEMPORAL_COMMON_HLSLI

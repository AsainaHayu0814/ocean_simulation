// ============================================================================
//  海面 SSR 用 TAA (時間蓄積)
//
//  入力:
//   t0 : 今フレームのトレース結果 (rgb = 反射色, a = フェード)
//   t1 : 今フレームの海面ワールド位置 (xyz = 位置, w = 海面なら 1)
//   t2 : 前フレームの結果 (rgb = 反射色, a = フェード)  ※履歴カラー
//   t3 : 前フレームの海面ワールド位置                    ※履歴 aux
//
//  出力: t0 と同じ形式 (rgb = 反射色, a = フェード)。合成側は今までどおり使える。
//
//  共通処理 (リプロジェクト・位置判定・混合率) は temporal_common.hlsli。
//  このシェーダー固有の部分:
//   - 色は「rgb × a」(プリマルチプライド) で混ぜる。未ヒット(黒)が縁に滲まない。
//   - 3x3 近傍の最小/最大で履歴をクランプして、ゴーストを抑える。
// ============================================================================
#include "fullscreen_quad.hlsli"
#include "utility.hlsli"
#include "temporal_common.hlsli"

Texture2D<float4> current_ssr : register(t0);
Texture2D<float4> current_position : register(t1);

Texture2D<float4> history_ssr : register(t2);
Texture2D<float4> history_position : register(t3);

float4 main(VS_OUT pin) : SV_TARGET
{
    float2 dims;
    current_ssr.GetDimensions(dims.x, dims.y);

    int2 lo = int2(0, 0);
    int2 hi = int2(dims) - 1;

    int2 pixel = clamp(int2(pin.texcoord * dims), lo, hi);

    float4 current_raw = current_ssr.Load(int3(pixel, 0));
    float4 position = current_position.Load(int3(pixel, 0));

    // 海面でないピクセルは蓄積しない
    if (position.w < 0.5f)
        return current_raw;

    // 履歴が使えないとき (初回 / リセット直後)
    if (history_valid < 0.5f)
        return current_raw;

    // 今フレームの海面位置を、前フレームの画面へ投影
    float2 previous_uv;
    if (!TemporalReprojectUV(position.xyz, previous_uv))
        return current_raw;

    // 履歴側の海面位置で、同じ場所を見ているかを確認
    int2 history_pixel = clamp(int2(previous_uv * dims), lo, hi);
    float4 history_pos = history_position.Load(int3(history_pixel, 0));

    // 前フレームで海面でなかった
    if (history_pos.w < 0.5f)
        return current_raw;

    // 波の動きなどで位置が大きくズレた
    if (!TemporalIsPositionConsistent(position.xyz, history_pos.xyz))
        return current_raw;

    float4 current = TemporalToPremultiplied(current_raw);
    float4 history = TemporalSampleHistoryPremultiplied(history_ssr, previous_uv);

    // 3x3 近傍 (海面ピクセルのみ) の最小/最大で履歴をクランプ
    float4 min_color = current;
    float4 max_color = current;

    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            if (x == 0 && y == 0)
                continue;

            int2 p = clamp(pixel + int2(x, y), lo, hi);

            if (current_position.Load(int3(p, 0)).w < 0.5f)
                continue;

            float4 n = TemporalToPremultiplied(current_ssr.Load(int3(p, 0)));

            min_color = min(min_color, n);
            max_color = max(max_color, n);
        }
    }

    history = clamp(history, min_color, max_color);

    float4 result = lerp(history, current, TemporalBlendWeight(true));

    return TemporalFromPremultiplied(result);
}

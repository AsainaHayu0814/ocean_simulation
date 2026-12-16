#ifndef SSR_UPSAMPLE_HLSLI
#define SSR_UPSAMPLE_HLSLI

// 半解像度の SSR 結果を、フル解像度の海面深度で重み付けしてアップサンプルする。
// ocean_functions.hlsli から #include して使う。
//
// ssr_half        : 半解像度の SSR 結果 (rgb = 反射色, a = fade)
// depth_tex       : フル解像度の海面深度 (gbuffer_depth, 線形深度)
// center_depth    : 注目ピクセルの線形深度 (ocean.linear_depth)
// uv              : フル解像度側の UV

float4 UpsampleSSR(Texture2D<float4> ssr_half,
                   Texture2D<float> depth_tex,
                   float center_depth,
                   float2 uv)
{
    float2 hs;
    ssr_half.GetDimensions(hs.x, hs.y);

    float2 fs;
    depth_tex.GetDimensions(fs.x, fs.y);

    float2 hp = uv * hs - 0.5f;
    int2 base = int2(floor(hp));
    float2 f = frac(hp);

    float4 sum = 0.0f;
    float wsum = 0.0f;

    [unroll]
    for (int y = 0; y < 2; ++y)
    {
        [unroll]
        for (int x = 0; x < 2; ++x)
        {
            int2 p = clamp(base + int2(x, y), int2(0, 0), int2(hs) - 1);

            // 半解像度テクセル中心に対応するフル解像度ピクセルの深度
            float2 puv = (p + 0.5f) / hs;
            // gbuffer_depth はすでに線形深度なので変換しない
            float d = depth_tex.Load(int3(int2(puv * fs), 0)).r;

            // バイリニア重み
            float w = (x ? f.x : 1.0f - f.x) * (y ? f.y : 1.0f - f.y);

            // 深度差が大きいタップ (海面エッジをまたぐ) は重みを下げる
            w *= exp(-abs(d - center_depth) / (center_depth * 0.02f + 1e-4f));

            float4 s = ssr_half.Load(int3(p, 0));

            // fade で重み付け: 未ヒット(黒)の色が滲まない
            sum += float4(s.rgb * s.a, s.a) * w;
            wsum += w;
        }
    }

    // 全タップの重みがほぼ0なら、最も近い1タップにフォールバック
    if (wsum < 1e-4f)
    {
        int2 p = clamp(int2(uv * hs), int2(0, 0), int2(hs) - 1);
        return ssr_half.Load(int3(p, 0));
    }

    sum /= wsum;

    return float4(sum.rgb / max(sum.a, 1e-4f), sum.a);
}

#endif // SSR_UPSAMPLE_HLSLI

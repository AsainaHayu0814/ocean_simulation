#ifndef __FULLSCREEN_QUAD_HLSLI__
#define __FULLSCREEN_QUAD_HLSLI__

struct VS_OUT
{
    float4 position : SV_POSITION;
    float4 color    : COLOR;
    float2 texcoord : TEXCOORD;
};

float4 SampleWeightedBilinear(
    Texture2D<float4> tex,
    int2 size,
    float2 uv)
{
    int2 maxp = size - 1;

    float2 p = uv * size - 0.5f;
    int2 i0 = int2(floor(p));
    float2 f = p - float2(i0);

    float4 c00 = tex.Load(int3(clamp(i0 + int2(0, 0), int2(0, 0), maxp), 0));
    float4 c10 = tex.Load(int3(clamp(i0 + int2(1, 0), int2(0, 0), maxp), 0));
    float4 c01 = tex.Load(int3(clamp(i0 + int2(0, 1), int2(0, 0), maxp), 0));
    float4 c11 = tex.Load(int3(clamp(i0 + int2(1, 1), int2(0, 0), maxp), 0));

    float w00 = (1 - f.x) * (1 - f.y) * c00.a;
    float w10 = f.x * (1 - f.y) * c10.a;
    float w01 = (1 - f.x) * f.y * c01.a;
    float w11 = f.x * f.y * c11.a;

    float wsum = w00 + w10 + w01 + w11;

    if (wsum < 1e-4f)
        return float4(0, 0, 0, 0);

    float3 color =
        (c00.rgb * w00 +
         c10.rgb * w10 +
         c01.rgb * w01 +
         c11.rgb * w11) / wsum;

    return float4(color, saturate(wsum));
}

float ComputeSkyCoverage(
    Texture2D<float> depthTex,
    int2 pixel,
    int2 maxp,
    float threshold)
{
    if (depthTex.Load(int3(pixel, 0)) >= threshold)
        return 1.0f;

    float c = 0;

    [unroll]
    for (int y = -1; y <= 1; ++y)
    [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            int2 p = clamp(pixel + int2(x, y), int2(0, 0), maxp);
            c += depthTex.Load(int3(p, 0)) >= threshold;
        }

    return (c / 9.0f) * 0.5f;
}

#endif // __FULLSCREEN_QUAD_HLSLI__

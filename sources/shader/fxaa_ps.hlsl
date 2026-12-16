#include "fullscreen_quad.hlsli"
#include "utility.hlsli"

Texture2D<float4> src : register(t0);

static const float FXAA_REDUCE_MIN = 1.0f / 128.0f;
static const float FXAA_REDUCE_MUL = 1.0f / 8.0f;
static const float FXAA_SPAN_MAX = 8.0f;

float Luma(float3 c)
{
    return dot(c, float3(0.299f, 0.587f, 0.114f));
}

float4 Fetch(float2 uv)
{
    return src.SampleLevel(sampler_states[LINEAR_CLAMP], uv, 0);
}

float4 main(VS_OUT pin) : SV_TARGET
{
    uint w, h;
    src.GetDimensions(w, h);
    const float2 px = 1.0f / float2(w, h);
    const float2 uv = pin.texcoord;

    float4 m = Fetch(uv);
    float3 rgbNW = Fetch(uv + float2(-1, -1) * px).rgb;
    float3 rgbNE = Fetch(uv + float2(1, -1) * px).rgb;
    float3 rgbSW = Fetch(uv + float2(-1, 1) * px).rgb;
    float3 rgbSE = Fetch(uv + float2(1, 1) * px).rgb;

    float lumaNW = Luma(rgbNW);
    float lumaNE = Luma(rgbNE);
    float lumaSW = Luma(rgbSW);
    float lumaSE = Luma(rgbSE);
    float lumaM = Luma(m.rgb);

    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));

    float2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y = ((lumaNW + lumaSW) - (lumaNE + lumaSE));

    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * (0.25f * FXAA_REDUCE_MUL), FXAA_REDUCE_MIN);
    float rcpDirMin = 1.0f / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, -FXAA_SPAN_MAX, FXAA_SPAN_MAX) * px;

    float3 rgbA = 0.5f * (Fetch(uv + dir * (1.0f / 3.0f - 0.5f)).rgb +
                          Fetch(uv + dir * (2.0f / 3.0f - 0.5f)).rgb);
    float3 rgbB = rgbA * 0.5f + 0.25f * (Fetch(uv + dir * -0.5f).rgb +
                                         Fetch(uv + dir * 0.5f).rgb);

    float lumaB = Luma(rgbB);
    float3 result = (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;

    return float4(result, m.a);
}

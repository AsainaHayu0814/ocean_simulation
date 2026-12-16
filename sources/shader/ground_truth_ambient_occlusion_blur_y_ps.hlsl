#include "fullscreen_quad.hlsli"
#include "utility.hlsli"

Texture2D<float>  gtao_texture : register(t0);
Texture2D<float4> normal_map   : register(t1);
Texture2D<float>  depth_map    : register(t2);

float4 main(VS_OUT pin) : SV_TARGET
{
    float2 uv = pin.texcoord;

    float2 screen_size;
    gtao_texture.GetDimensions(screen_size.x, screen_size.y);

    float2 texel_size = 1.0f / screen_size;

    float center_depth = depth_map.SampleLevel(sampler_states[POINT], uv, 0);
    float3 center_normal =
    normal_map.SampleLevel(
        sampler_states[POINT],
        uv,
        0).xyz;

    if (length(center_normal) < 0.001f)
    {
        return float4(1, 1, 1, 1);
    }

    center_normal = normalize(center_normal);

    float ao = 0.0f;
    float weight_sum = 0.0f;

    [unroll]
    for (int y = -2; y <= 2; y++)
    {
        float2 offset = float2(0, y) * texel_size;

        float sample_ao = gtao_texture.SampleLevel(sampler_states[LINEAR], uv + offset, 0);

        float sample_depth = depth_map.SampleLevel(sampler_states[POINT], uv + offset, 0);
        float3 sample_normal = normalize(normal_map.SampleLevel(sampler_states[POINT], uv + offset, 0).xyz);

        float depth_weight = exp(-abs(sample_depth - center_depth) * 100.0f);
        float normal_weight = pow(saturate(dot(center_normal, sample_normal)), 32.0f);

        float weight = depth_weight * normal_weight;

        ao += sample_ao * weight;
        weight_sum += weight;
    }

    ao /= max(weight_sum, 0.0001f);

    return float4(ao.xxx, 1.0f);
}

#include "bloom.hlsli"
#include "fullscreen_quad.hlsli"

#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2

SamplerState sampler_states[5] : register(s0);

Texture2D hdr_color_buffer_texture : register(t0);
float4 main(VS_OUT pin) : SV_TARGET
{
    float4 sampled_color = hdr_color_buffer_texture.Sample(sampler_states[POINT], pin.texcoord);
    sampled_color = clamp(sampled_color, 0.0, 1.0);

    return float4(step(bloom_extraction_threshold, max(sampled_color.r, max(sampled_color.g, sampled_color.b))) * sampled_color.rgb, sampled_color.a);
}

#include "fullscreen_quad.hlsli"

#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2

SamplerState sampler_states[5] : register(s0);

Texture2D hdr_color_buffer_texture : register(t0);

float4 main(VS_OUT pin) : SV_TARGET
{
    return hdr_color_buffer_texture.Sample(sampler_states[LINEAR], pin.texcoord, 0.0);
}

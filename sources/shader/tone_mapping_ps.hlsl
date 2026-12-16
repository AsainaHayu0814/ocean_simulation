#include "fullscreen_quad.hlsli"
#include "tone_mapping_functions.hlsli"
#include "utility.hlsli"

Texture2D hdr_texture : register(t0);

cbuffer TONE_MAPPING_CONSTANT_BUFFER : register(b5)
{
    int tonemap_type;
    float exposure;
    float gamma;
    float pad__;
};

float4 main(VS_OUT pin) : SV_TARGET
{
    float3 hdr = hdr_texture.Sample(sampler_states[LINEAR], pin.texcoord).rgb;

    // Exposure
    hdr *= exposure;

    float3 ldr = ApplyToneMap(hdr, tonemap_type);

    // Gamma correction
    ldr = pow(saturate(ldr), 1.0f / gamma);

    return float4(ldr, 1.0f);
}

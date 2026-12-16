#ifndef __GBUFFER_FUNCIONS_HLSLI__
#define __GBUFFER_FUNCIONS_HLSLI__

#include "utility.hlsli"

float DecodeLinearDepth(Texture2D<float> depth_texture, SamplerState state, float2 uv)
{
    return depth_texture.SampleLevel(state, uv, 0);
}

float3 DecodeWorldPosition(float2 uv, float linear_depth, matrix inv_view_projection, float4 z_buffer_parameters)
{
    float4 position = float4(uv.xy * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f),
    ConvertLinearDepthToProjectionDepth(linear_depth, z_buffer_parameters), 1.0f);
    position = mul(position, inv_view_projection);
    return position.xyz / position.w;
}

float3 DecodeWorldNormal(Texture2D<float4> normal_texture, SamplerState state, float2 uv)
{
    return normalize(normal_texture.SampleLevel(state, uv, 0).rgb);
}

float3 DecodeBaseColor(Texture2D<float4> base_color_texture, SamplerState state, float2 uv)
{
    return base_color_texture.SampleLevel(state, uv, 0).rgb;
}

#endif // __GBUFFER_FUNCIONS_HLSLI__

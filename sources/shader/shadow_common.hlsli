#ifndef __SHADOW_COMMON_HLSLI__
#define __SHADOW_COMMON_HLSLI__

cbuffer CASCADED_SHADOWMAPS_CONSTANT_BUFFER : register(b8)
{
    row_major float4x4 cascaded_matrices[4];
    float4 cascaded_plane_distances;

    float3 shadow_color;
    float shadow_depth_bias;

    float4 light_near;
    float4 light_far;

    float4 cascade_texel_size;

    float shadow_attenuation;
    float light_size;
    float pcf_filter_radius;

    bool debug_draw;
};

#endif // !__SHADOW_COMMON_HLSLI__

#ifndef __PCSS_FUNCTIONS_HLSLI__
#define __PCSS_FUNCTIONS_HLSLI__

#include "scene_common.hlsli"
#include "shadow_common.hlsli"

#include "utility.hlsli"

static const int POISSON_COUNT = 32;
static const float2 POISSON_DISK[POISSON_COUNT] =
{
    float2(-0.613392, 0.617481),
    float2(0.170019, -0.040254),
    float2(-0.299417, 0.791925),
    float2(0.645680, 0.493210),
    float2(-0.651784, 0.717887),
    float2(0.421003, 0.027070),
    float2(-0.817194, -0.271096),
    float2(-0.705374, -0.668203),
    float2(0.977050, -0.108615),
    float2(0.063326, 0.142369),
    float2(0.203528, 0.214331),
    float2(-0.667531, 0.326090),
    float2(-0.098422, -0.295755),
    float2(-0.885922, 0.215369),
    float2(0.566637, 0.605213),
    float2(0.039766, -0.396100),
    float2(0.751946, 0.453352),
    float2(0.078707, -0.715323),
    float2(-0.075838, -0.529344),
    float2(0.724479, -0.580798),
    float2(0.222999, -0.215125),
    float2(-0.467574, -0.405438),
    float2(-0.248268, -0.814753),
    float2(0.354411, -0.887570),
    float2(0.175817, 0.382366),
    float2(0.487472, -0.063082),
    float2(-0.084078, 0.898312),
    float2(-0.667531, -0.326090),
    float2(-0.270647, -0.548133),
    float2(0.704886, -0.264286),
    float2(0.230533, 0.713445),
    float2(0.967650, 0.251286)
};

float ComputePCF(Texture2DArray shadow_map, float2 uv, float depth, int cascade_index)
{
    uint width, height, layers, mip_levels;

    shadow_map.GetDimensions(0, width, height, layers, mip_levels);
    float2 texel = 1.0f / float2(width, height);
    float shadow = 0.0f;

    [unroll]
    for (int i = 0; i < POISSON_COUNT; ++i)
    {
        float2 offset = POISSON_DISK[i] * texel * pcf_filter_radius;

        shadow += shadow_map.SampleCmpLevelZero(
        comparison_sampler_state, float3(uv + offset, cascade_index), depth);
    }
    return shadow / POISSON_COUNT;
}

float SampleCloudShadowPCF(
    Texture2D<float> shadow_map,
    float2 uv)
{
    uint width, height;
    shadow_map.GetDimensions(width, height);

    float2 texel =
        1.0f / float2(width, height);

    float sum = 0.0f;

    [unroll]
    for (int i = 0; i < POISSON_COUNT; ++i)
    {
        float2 offset =
            POISSON_DISK[i] *
            texel *
            pcf_filter_radius;

        sum += shadow_map.Sample(
            sampler_states[LINEAR_WRAP],
            uv + offset);
    }

    return sum / POISSON_COUNT;
}

float ComputeCascadeShadow(Texture2DArray cascade_shadowmaps, float3 world_position)
{
    static const uint NUM_CASCADES = 4;
    int cascade_index = NUM_CASCADES - 1;

    float view_depth = mul(float4(world_position, 1.0f), view).z;

    [unroll]
    for (uint i = 0; i < NUM_CASCADES; ++i)
    {
        if (view_depth < cascaded_plane_distances[i])
        {
            cascade_index = i;
            break;
        }
    }

    float4 shadow_pos = mul(float4(world_position, 1.0f), cascaded_matrices[cascade_index]);

    shadow_pos /= shadow_pos.w;

    shadow_pos.y = -shadow_pos.y;
    shadow_pos.xy = shadow_pos.xy * 0.5f + 0.5f;

    bool inside =
        shadow_pos.x >= 0.0f &&
        shadow_pos.x <= 1.0f &&
        shadow_pos.y >= 0.0f &&
        shadow_pos.y <= 1.0f &&
        shadow_pos.z >= 0.0f &&
        shadow_pos.z <= 1.0f;

    if (!inside)
        return 1.0f;

    return ComputePCF(cascade_shadowmaps, shadow_pos.xy, shadow_pos.z - shadow_depth_bias, cascade_index);
}

#endif // __PCSS_FUNCTIONS_HLSLI__

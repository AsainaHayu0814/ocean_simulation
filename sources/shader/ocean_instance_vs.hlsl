#include "ocean.hlsli"
#include "ocean_functions.hlsli"
#include "utility.hlsli"

VS_OUT main(VS_INSTANCE_IN vin)
{
    VS_OUT vout;

    float4x4 instance_world =
    {
        vin.world0,
        vin.world1,
        vin.world2,
        vin.world3
    };

    uint instance_lod = vin.lod_mode;

    float3 world_pos = mul(float4(vin.position, 1.0f), instance_world).xyz;

    float large_waves_bias = 0.0f;
    OCEAN_SAMPLE_DATA ocean = BuildOceanSampleData(world_pos, instance_lod);
    float3 displacement = SampleDisplacement(ocean, large_waves_bias);

    world_pos += displacement;

    float sss_factor =
        max(displacement.y - large_waves_bias * 0.8f - sss_base, 0.0f)
        / max(sss_scale, 0.0001f);

    vout.position = mul(float4(world_pos, 1.0f), view_projection);
    vout.world_position = world_pos;

    vout.lod_scales = float4(ocean.lod_c0, ocean.lod_c1, ocean.lod_c2, sss_factor);
    vout.lod_mode = instance_lod;

    vout.normal = normalize(vin.normal);
    vout.uv = vin.uv;

    return vout;
}

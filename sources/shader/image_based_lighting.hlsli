#ifndef __IMAGE_BASED_LIGHTING__
#define __IMAGE_BASED_LIGHTING__

#include "utility.hlsli"

Texture2D   skybox         : register(t32);
TextureCube diffuse_iem    : register(t33);
TextureCube speculer_pmrem : register(t34);
Texture2D   lut_ggx        : register(t35);

float4 SampleLutGGX(float2 brdf_sample_point)
{
    return lut_ggx.Sample(sampler_states[LINEAR], brdf_sample_point);
}
float4 SampleSkybox(float3 v, float roughness)
{
    uint width, height, numberOfLevels;
    skybox.GetDimensions(0, width, height, numberOfLevels);

    float lod = roughness * float(numberOfLevels - 1);

    v = normalize(v);

    //Blinn/Newell Latitude Mapping
    float2 sample_point;
    sample_point.x = (atan2(v.z, v.x) + PI) / (PI * 2.0f);
    sample_point.y = 1.0f - ((asin(v.y) + PI * 0.5) / PI);
    return skybox.SampleLevel(sampler_states[LINEAR], sample_point, lod);
}
float4 SampleDiffuseIem(float3 v)
{
    return diffuse_iem.Sample(sampler_states[LINEAR], v);
}
float4 SampleSpecularPmrem(float3 v, float roughness)
{
    uint width, height, number_of_levels;
    speculer_pmrem.GetDimensions(0, width, height, number_of_levels);

    float lod = roughness * float(number_of_levels - 1);

    return speculer_pmrem.SampleLevel(sampler_states[LINEAR], v, lod);
}

#endif // __IMAGE_BASED_LIGHTING__

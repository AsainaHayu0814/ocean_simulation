#ifndef __BIDIRECTIONAL_REFLECTANCE_DISTRIBUTION_FUNCTION_HLSL__
#define __BIDIRECTIONAL_REFLECTANCE_DISTRIBUTION_FUNCTION_HLSL__

#include "image_based_lighting.hlsli"

float3 FSchlick(float3 f0, float3 f90, float VoH)
{
    return f0 + (f90 - f0) * pow(clamp(1.0f - VoH, .0f, 1.0), 5.0);
}

float Vggx(float NoL, float NoV, float alpha_roughness)
{
    float alpha_roughness_sq = alpha_roughness * alpha_roughness;

    float ggxv = NoL * sqrt(NoV * NoV * (1.0f - alpha_roughness_sq) + alpha_roughness_sq);
    float ggxl = NoV * sqrt(NoL * NoL * (1.0f - alpha_roughness_sq) + alpha_roughness_sq);

    float ggx = ggxv + ggxl;
    return (ggx > .0f) ? .5f / ggx : .0f;
}

float Dggx(float NoH, float alpha_roughness)
{
    float alpha_roughness_sq = alpha_roughness * alpha_roughness;
    float f = (NoH * NoH) * (alpha_roughness_sq - 1.0f) + 1.0f;
    return alpha_roughness_sq / (PI * f * f);
}

float3 BRDFLambertian(float3 f0, float3 f90, float3 diffuse_color, float VoH)
{
    return (1.0f - FSchlick(f0, f90, VoH)) * (diffuse_color / PI);
}

float3 BRDFSpecularGGX(float3 f0, float3 f90, float alpha_roughness, float VoH, float NoL, float NoV, float NoH)
{
    float3 F = FSchlick(f0, f90, VoH);
    float Vis = Vggx(NoL, NoV, alpha_roughness);
    float D = Dggx(NoH, alpha_roughness);

    return F * Vis * D;
}

float3 IBLRadianceLambertian(float3 N, float3 V, float roughness, float3 diffuse_color, float3 f0)
{
    float NoV = clamp(dot(N, V), .0f, 1.0f);

    float2 brdf_sample_point = clamp(float2(NoV, roughness), .0f, 1.0f);
    float2 fab = SampleLutGGX(brdf_sample_point).rg;

    float3 irradiance = SampleDiffuseIem(N).rgb;

    float3 fr = max(1.0f - roughness, f0) - f0;
    float3 ks = f0 + fr * pow(1.0f - NoV, 5.0f);
    float3 fss_ess = ks * fab.x + fab.y;

    float ems = (1.0f - (fab.x + fab.y));
    float3 f_avg = (f0 + (1.0f - f0) / 21.0f);
    float3 fms_ems = ems * fss_ess * f_avg / (1.0f - f_avg * ems);
    float3 kd = diffuse_color * (1.0f - fss_ess + fms_ems);

    return (fms_ems + kd) * irradiance;
}
float3 IBLRadianceGGX(float3 N, float3 V, float roughness, float3 f0)
{
    float NoV = clamp(dot(N, V), .0f, 1.0f);

    float2 brdf_sample_point = clamp(float2(NoV, roughness), .0f, 1.0f);
    float2 fab = SampleLutGGX(brdf_sample_point).rg;

    float3 R = normalize(reflect(-V, N));
    float3 specular_light = SampleSpecularPmrem(R, roughness).rgb;

    float fr = max(1.0f - roughness, f0) - f0;
    float3 ks = f0 + fr * pow(1.0f - NoV, 5.0f);
    float3 fss_ess = ks * fab.x + fab.y;

    return specular_light * fss_ess;
}

#endif

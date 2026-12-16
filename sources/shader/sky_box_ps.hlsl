#include "sky_box.hlsli"

#include "scene_common.hlsli"
#include "utility.hlsli"

TextureCube specular_pmrem : register(t0);

float4 main(VS_OUT pin) : SV_TARGET
{
    float3 E = normalize(pin.world_position.xyz - camera_position.xyz);

    return specular_pmrem.SampleLevel(sampler_states[POINT], E, 0) * pin.color;
}

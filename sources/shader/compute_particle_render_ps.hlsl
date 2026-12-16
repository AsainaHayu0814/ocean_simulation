#include "compute_particle_common.hlsli"

#include "utility.hlsli"

Texture2D color_map : register(t0);

float4 main(PS_IN pin) : SV_TARGET0
{
    return color_map.Sample(sampler_states[ANISOTROPIC], pin.texcoord) * pin.color;
}

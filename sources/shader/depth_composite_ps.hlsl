#include "utility.hlsli"
#include "ocean_gbuffer.hlsli"
#include "fullscreen_quad.hlsli"

Texture2D<float> scene_depth_tex : register(t0);
Texture2D<float> ocean_depth_tex : register(t1);

float main(VS_OUT pin) : SV_Depth
{
    float2 uv = pin.texcoord;

    float scene_depth = scene_depth_tex.Sample(sampler_states[POINT], uv);
    float ocean_depth = ocean_depth_tex.Sample(sampler_states[POINT], uv);

    // 海が存在しない
    if (ocean_depth <= 0.0f)
        return scene_depth;

    return min(scene_depth, ocean_depth);
}

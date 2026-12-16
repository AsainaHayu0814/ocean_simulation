#include "fullscreen_quad.hlsli"
#include "scene_common.hlsli"
#include "utility.hlsli"
#include "gbuffer.hlsli"

Texture2D<float4> normal_map : register(t0);
Texture2D<float> depth_map : register(t1);

cbuffer GROUND_TRUTH_AMBIENT_OCCLUSION_CONSTANT_BUFFER : register(b5)
{
    float radius;
    float power;
};

static const int NUM_DIRECTIONS = 8;
static const int NUM_STEPS = 4;

float Falloff(float dist2)
{
    const float falloff_start2 = 0.16f;
    const float falloff_end2 = 4.0f;

    return 2.0f * saturate((dist2 - falloff_start2) / (falloff_end2 - falloff_start2));
}

float3 ReconstructViewPosition(float2 uv, float linearDepth)
{
    float4 clipPos;

    clipPos.xy = uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f);
    clipPos.z = ConvertLinearDepthToProjectionDepth(linearDepth, z_buffer_parameteres);
    clipPos.w = 1.0f;

    float4 viewPos = mul(clipPos, inv_projection);

    return viewPos.xyz / viewPos.w;
}

float4 main(VS_OUT pin) : SV_TARGET
{
    float2 uv = pin.texcoord;

    float3 world_normal = normalize(normal_map.SampleLevel(sampler_states[POINT], uv, 0).xyz);
    float linear_depth = depth_map.SampleLevel(sampler_states[POINT], uv, 0);

    float far_plane = camera_param.y;

    if (linear_depth <= 0.0f)
        return 1.0f;

    float3 center_view_position = ReconstructViewPosition(uv, linear_depth);

    float3 view_normal = normalize(mul((float3x3) view, world_normal));
    float3 view_dir = normalize(-center_view_position);

    float2 screen_size;
    depth_map.GetDimensions(screen_size.x, screen_size.y);

    float2 texel_size = 1.0f / screen_size;
    float screen_radius = radius / max(abs(center_view_position.z), 0.001f);

    float ao = 0.0f;

    [loop]
    for (int direction = 0; direction < NUM_DIRECTIONS; direction++)
    {
        float phi = PI * ((float) direction / (float) NUM_DIRECTIONS);

        float2 dir = float2(cos(phi), sin(phi));
        float2 horizons = float2(-1.0f, -1.0f);

        float current_step = 1.0f;

        [loop]
        for (int step = 0; step < NUM_STEPS; step++)
        {
            float2 offset =
                round(dir * current_step);

            {
                float2 sample_uv =
                    uv + offset * texel_size * screen_radius;

                if (all(sample_uv >= 0.0f) && all(sample_uv <= 1.0f))
                {
                    float sample_depth = depth_map.SampleLevel(sampler_states[POINT], sample_uv, 0);;
                    float3 sample_view = ReconstructViewPosition(sample_uv, sample_depth);

                    float3 ws = sample_view - center_view_position;

                    float dist2 = dot(ws, ws);
                    float inv_dist = rsqrt(max(dist2, 1e-5f));

                    float cosh = inv_dist * dot(ws, view_dir);
                    float falloff = Falloff(dist2);

                    horizons.x = max(horizons.x, cosh - falloff);
                }
            }

            {
                float2 sample_uv = uv - offset * texel_size * screen_radius;

                if (all(sample_uv >= 0.0f) && all(sample_uv <= 1.0f))
                {
                    float sample_depth = depth_map.SampleLevel(sampler_states[POINT], sample_uv, 0);
                    float3 sample_view = ReconstructViewPosition(sample_uv, sample_depth);

                    float3 ws = sample_view - center_view_position;

                    float dist2 = dot(ws, ws);
                    float inv_dist = rsqrt(max(dist2, 1e-5f));

                    float cosh = inv_dist * dot(ws, view_dir);

                    float falloff = Falloff(dist2);

                    horizons.y = max(horizons.y, cosh - falloff);
                }
            }

            current_step += screen_radius / NUM_STEPS;
        }

        horizons = acos(saturate(horizons));

        float3 bitangent = normalize(cross(float3(dir, 0.0f), view_dir));

        float3 tangent = cross(view_dir, bitangent);

        float3 nx = view_normal - bitangent * dot(view_normal, bitangent);
        float nnx = length(nx);

        float invnnx = 1.0f / max(nnx, 1e-5f);
        float cosxi = dot(nx, tangent) * invnnx;

        float gamma = acos(cosxi) - HALF_PI;
        float cosgamma = dot(nx, view_dir) * invnnx;

        float singamma2 = -2.0f * cosxi;

        horizons.x = gamma + max(-horizons.x - gamma, -HALF_PI);
        horizons.y = gamma + min(horizons.y - gamma, HALF_PI);

        ao += nnx * 0.25f *
        (
            (horizons.x * singamma2 + cosgamma - cos(2.0f * horizons.x - gamma)) +
            (horizons.y * singamma2 + cosgamma - cos(2.0f * horizons.y - gamma))
        );
    }

    ao /= NUM_DIRECTIONS;
    ao = saturate(ao);
    ao = pow(ao, power);

    return float4(ao.xxx, 1.0f);
}

#include "utility.hlsli"
#include "fullscreen_quad.hlsli"
#include "scene_common.hlsli"

#include "gbuffer.hlsli"

Texture2D scene_map : register(t0);
Texture2D depth_map : register(t1);

cbuffer DEPTH_OF_FIELD_CONSTANT_BUFFER : register(b5)
{
    float focus_distance; // ピント距離[m]
    float focal_length_mm;   // 焦点距離[mm]
    float f_stop;         // F値

    float blur_amount;           // 全体倍率
    float sensor_to_pixel_scale; // mm→pixel変換
    float max_blur_radius;       // 最大半径

    float near_plane;
    float far_plane;
};

float ComputeCoC(
    float depth,
    float focus_distance,
    float focal_length_mm,
    float f_stop,
    float sensor_to_pixel_scale,
    float blur_amount,
    float max_blur_radius)
{
    float focal_length = max(focal_length_mm * 0.001f, 0.000001f);
    float subjectDistance = max(depth, 0.0001f);

    float denominator = max(f_stop * subjectDistance * max(focus_distance - focal_length, 0.000001f), 0.000001f);
    float coc_meters = (focal_length * focal_length * abs(subjectDistance - focus_distance)) / denominator;
    float coc_pixels = coc_meters * sensor_to_pixel_scale * blur_amount;

    return clamp(coc_pixels, 0.0f, max_blur_radius);
}

static const float GOLDEN_ANGLE = 2.39996323f;
float2 VogelDiskSample(uint sample_index, uint sample_count)
{
    float r = sqrt((sample_index + 0.5f) / sample_count);
    float theta = sample_index * GOLDEN_ANGLE;
    return float2(cos(theta), sin(theta)) * r;
}

float ComputeOcclusionWeight(
    float center_depth,
    float sample_depth,
    float center_coc,
    float sample_coc)
{
    float depthDelta = sample_depth - center_depth;

    float foreground_penalty = (sample_depth + 0.0005f < center_depth
    && sample_coc + 0.5f < center_coc) ? 0.15f : 1.0f;

    float coc_similarity = 1.0f - saturate(abs(sample_coc - center_coc) / max(center_coc, 1.0f));
    float background_boost = depthDelta >= 0.0f ? 1.0f : 0.8f;
    return max(0.05f, coc_similarity) * foreground_penalty * background_boost;
}

float3 GatherDOF(
    float2 uv,
    float2 texel_size,
    float center_depth,
    float center_coc)
{
    const uint SAMPLE_COUNT = 16;

    float3 center_color =
        scene_map.Sample(
            sampler_states[LINEAR],
            uv).rgb;

    if (center_coc <= 0.75f)
    {
        return center_color;
    }

    float radius = max(1.0f, center_coc);

    float3 accumulated_color = center_color;
    float accumulated_weight = 1.0f;

    [unroll]
    for (uint i = 0; i < SAMPLE_COUNT; i++)
    {
        float2 offset = VogelDiskSample(i, SAMPLE_COUNT);

        float2 sample_uv = saturate(uv + offset * radius * texel_size);
        float3 sample_color = scene_map.Sample(sampler_states[LINEAR], sample_uv).rgb;
        float sample_depth = depth_map.Sample(sampler_states[LINEAR], sample_uv).r;
        float sample_linear_depth = ConvertProjectionDepthToLinearDepth(sample_depth, z_buffer_parameteres);

        float sample_coc = ComputeCoC(sample_linear_depth, focus_distance,
        focal_length_mm, f_stop, sensor_to_pixel_scale, blur_amount, max_blur_radius);

        float coc_weight = saturate(sample_coc / max(center_coc, 1.0f));

        float sample_weight = coc_weight * coc_weight
        * ComputeOcclusionWeight(center_depth, sample_linear_depth, center_coc, sample_coc);

        accumulated_color += sample_color * sample_weight;
        accumulated_weight += sample_weight;
    }

    return accumulated_color / max(accumulated_weight, 0.0001f);
}

float4 main(VS_OUT pin) : SV_TARGET
{

    uint width;
    uint height;
    scene_map.GetDimensions(width, height);

    // 深度取得
    float2 texel_size = 1.0f / float2(width, height);

    float depth = depth_map.Sample(sampler_states[LINEAR], pin.texcoord).r;
    float linear_depth = ConvertProjectionDepthToLinearDepth(depth, z_buffer_parameteres);

    // CoC計算
    float coc = ComputeCoC(linear_depth, focus_distance, focal_length_mm,
    f_stop, sensor_to_pixel_scale, blur_amount, max_blur_radius);

    // 元画像
    float3 original = scene_map.Sample(sampler_states[LINEAR], pin.texcoord).rgb;

    // ピント面付近はスキップ
    if (coc <= 0.75f)
    {
        return float4(original, 1.0f);
    }

    // DOF Gather
    float3 dof_color = GatherDOF(pin.texcoord, texel_size, linear_depth, coc);
    return float4(dof_color, 1.0f);
}

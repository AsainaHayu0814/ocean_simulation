#ifndef __EXPONENTIAL_HEIGHT_FOG__
#define __EXPONENTIAL_HEIGHT_FOG__

#include "fullscreen_quad.hlsli"

#include "utility.hlsli"
#include "gbuffer.hlsli"
#include "scene_common.hlsli"
#include "atmosphere_common.hlsli"

Texture2D<float4> scene_color_map : register(t0);
Texture2D<float> scene_depth_map : register(t1);

cbuffer FOG_CONSTANT_BUFFER : register(b5)
{
    float4 fog_tint;

    float fog_density;
    float height_fallout;
    float fog_height;
    float start_distance;

    float max_opacity;
    float cutoff_distance;
    float sky_color_blend; // ★0=fog_color固定, 1=完全に空の色
    float horizon_flatten; // ★0=視線そのまま, 1=水平方向に固定
};

// f(x) = (1 - exp(-x)) / x
float IntegralFactor(float x)
{
    if (abs(x) < 0.01)
        return 1.0 - 0.5 * x + x * x / 6.0;
    return (1.0 - exp(-x)) / x;
}

float ComputeFogOpacity(float3 camera_pos, float3 world_pos)
{
    // カメラからピクセルまでの距離と高さの変化
    float3 V = world_pos - camera_pos;
    float dist = length(V);
    float height_delta = world_pos.y - camera_pos.y;

    // フォグの適用距離
    float fog_dist = max(dist - start_distance, 0.0);

    // 最大距離で打ち切る
    fog_dist = min(fog_dist, cutoff_distance);

    if (fog_dist <= 0.0 || fog_density <= 0.0)
        return 0.0;

    // 適用開始距離を考慮した高さの変化
    float height_rate = dist > 0.0001
        ? height_delta / dist : 0.0;

    float start_t = dist > 0.0001
        ? min(start_distance / dist, 1.0) : 0.0;

    float start_height = camera_pos.y + height_delta * start_t;

    float density_at_start = fog_density * exp(-height_fallout * (start_height - fog_height));

    // 経路に沿った密度変化を積分
    float x = height_fallout * height_rate * fog_dist;

    float optical_depth = density_at_start * fog_dist * IntegralFactor(x);

    // 光学的な厚さから不透明度を求める
    float opacity = 1.0 - exp(-max(optical_depth, 0.0));

    return saturate(min(opacity, max_opacity));
}

float3 ComputeFogColor(float3 camera_pos, float3 world_pos)
{
    float3 view_dir = normalize(world_pos - camera_pos);

    // 太陽に近い視線ほど 1 になる
    float3 to_sun = GetSunLightDirection();
    float sun_proximity = pow(saturate(dot(view_dir, to_sun)), 4.0);

    // 太陽の近くでは地平線寄せを弱めて、散乱光の形を円状に保つ
    float flatten = horizon_flatten * (1.0 - sun_proximity);

    float xz_len = length(view_dir.xz);
    float3 horizon_dir = xz_len > 1e-4
        ? float3(view_dir.x / xz_len, 0.05, view_dir.z / xz_len)
        : float3(0.0, 1.0, 0.0);

    float3 sample_dir = lerp(view_dir, normalize(horizon_dir), flatten);
    sample_dir.y = max(sample_dir.y, 0.0);
    sample_dir = normalize(sample_dir);

    float3 sky = AtmosphereForFog(sample_dir);
    float3 sky_fog = sky * fog_tint.rgb;

    return lerp(fog_tint.rgb, sky_fog, sky_color_blend);
}

float4 main(VS_OUT pin) : SV_TARGET
{
    // シーンカラー取得
    float4 scene_color = scene_color_map.Sample(sampler_states[LINEAR], pin.texcoord);

    // 投影深度取得
    float projection_depth = scene_depth_map.SampleLevel(
        sampler_states[POINT],
        pin.texcoord,
        0);

    // 投影深度からリニアデプスへ変換
    float linear_depth = ConvertProjectionDepthToLinearDepth(
        projection_depth,
        z_buffer_parameteres);

    // ワールド座標復元
    float3 world_position = DecodeWorldPosition(
        pin.texcoord,
        linear_depth,
        inv_view_projection,
        z_buffer_parameteres);

    // カメラからピクセルまでのフォグの不透明度
    float opacity = ComputeFogOpacity(camera_position.xyz, world_position);
    float3 fog_color = ComputeFogColor(camera_position.xyz, world_position);

    // フォグ合成
    float3 final_color = lerp(scene_color.rgb, fog_color, opacity);

    return float4(final_color, 1.0f);
}

#endif // !__EXPONENTIAL_HEIGHT_FOG__

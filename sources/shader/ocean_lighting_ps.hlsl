
#include "fullscreen_quad.hlsli"
#include "ocean_gbuffer.hlsli"
#include "ocean_functions.hlsli"

#include "bidirectional_reflectance_distribution_function.hlsli"
#include "shadow_functions.hlsli"

// ============================================================
// Textures
// ============================================================

Texture2D<float4> scene_color : register(t0);
Texture2D<float> scene_depth : register(t1);
Texture2D<float4> gbuffer_normal : register(t2);
Texture2D<float4> gbuffer_data : register(t3);
Texture2D<float> gbuffer_depth : register(t4);

Texture2DArray cascade_shadowmaps : register(t5);
Texture2D ssr_tex : register(t6);

// ============================================================
// Foam Noise
// ============================================================

float Hash(float2 p)
{
    p = frac(p * 0.3183099f + float2(0.1f, 0.1f));
    p *= 17.0f;
    return frac(p.x * p.y * (p.x + p.y));
}

float FoamNoise(float2 uv)
{
    float2 cell = floor(uv);
    float2 local = frac(uv);

    float min_dist = 1.0f;

    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            float2 offset = float2(x, y);

            float2 p = offset + float2(
                Hash(cell + offset),
                Hash(cell + offset + 37.0f));

            min_dist = min(min_dist, length(local - p));
        }
    }

    return saturate(1.0f - min_dist);
}

OCEAN_GBUFFER_DATA LoadOceanData(float2 uv)
{
    PS_OCEAN_GBUFFER_TEXTURES gbuffer;

    gbuffer.normal = gbuffer_normal;
    gbuffer.fft_data = gbuffer_data;
    gbuffer.depth = gbuffer_depth;
    gbuffer.state = sampler_states[POINT];

    return DecodeOceanGBuffer(
        gbuffer, uv, inv_view_projection, z_buffer_parameteres);
}

// ============================================================
// Scene Depth
// ============================================================

bool ValidateOceanPixel(float2 uv, float ocean_depth,
    out float scene_depth_linear, out float3 terrain_position)
{
    float scene_depth_raw = scene_depth.Sample(
        sampler_states[POINT], uv);

    scene_depth_linear = ConvertProjectionDepthToLinearDepth(
        scene_depth_raw, z_buffer_parameteres);

    const float OCEAN_DEPTH_BIAS = 0.05f;

    if (scene_depth_linear < ocean_depth - OCEAN_DEPTH_BIAS)
        return false;

    terrain_position = DecodeWorldPosition(
        uv, scene_depth_linear,
        inv_view_projection, z_buffer_parameteres);

    return true;
}

// ============================================================
// Shore Foam
// ============================================================

float ComputeShoreFoam(OCEAN_GBUFFER_DATA ocean,
    float3 world_position, float3 terrain_position)
{
    // 地形との高低差
    float water_depth = max(
        world_position.y - terrain_position.y,
        0.0f);

    // 水深に応じた泡の発生量
    float shallow_mask = 1.0f - smoothstep(
        shore_foam_depth_range.x,
        shore_foam_depth_range.y,
        water_depth);

    // 遠方でのフェード
    float distance_fade = 1.0f - smoothstep(
        shore_foam_fade_range.x,
        shore_foam_fade_range.y,
        ocean.linear_depth);

    
// 風速に応じた岸泡の発生量
    float wind_mask = saturate(
    (wind_speed - 2.0f) / (15.0f - 2.0f));

// 弱風でも少量の泡を維持
    float intensity = lerp(0.3f, 1.0f, smoothstep(0.0f, 1.0f, wind_mask));

    // ノイズスクロール
    float2 wind_dir = normalize(wind_direction + 0.0001f);

    float2 large_uv = world_position.xz
    * shore_foam_noise_scale
    * shore_foam_large_noise_scale;

    float2 small_uv = world_position.xz
    * shore_foam_noise_scale;

    large_uv += wind_dir * total_time * shore_foam_scroll_speed.x;
    small_uv += wind_dir * total_time * shore_foam_scroll_speed.y;

    float large_noise = FoamNoise(large_uv + 17.3f);
    float small_noise = FoamNoise(small_uv);

    // ノイズを合成して泡の境界を不規則化
    float noise =
        (large_noise - 0.5f) * 1.5f
        + (small_noise - 0.5f) * 0.6f;

    float distorted_depth = water_depth + noise;

    float shore_bias = foam_bias * 0.1f;
    float shore_scale = lerp(0.8f, 1.2f, saturate(foam_scale / 20.0f));

    float shore_foam = 1.0f - smoothstep(
    shore_foam_depth_range.x - shore_bias,
    shore_foam_depth_range.y,
    distorted_depth);

    shore_foam *= shallow_mask * distance_fade * intensity;

    return saturate(shore_foam);
}

float ComputeFoamMask(
    OCEAN_GBUFFER_DATA ocean,
    float3 world_position,
    float3 terrain_position)
{
    float shore_foam = ComputeShoreFoam(
        ocean, world_position, terrain_position);

    return saturate(max(ocean.foam_mask, shore_foam));
}

// ============================================================
// Refraction
// ============================================================

REFRACTION_RESULT ComputeRefraction(
    Texture2D<float> depth_texture,
    float2 screen_uv,
    float3 normal,
    float ocean_depth)
{
    REFRACTION_RESULT result;

    float2 offset = normal.xz
        * water_refraction_strength
        * enable_refraction;

    offset.y *= screen_size.x / screen_size.y;

    float2 refract_uv = AlignWithGrabTexel(screen_uv + offset, screen_size);

    refract_uv = saturate(refract_uv);

    float refract_depth = ConvertProjectionDepthToLinearDepth(
        depth_texture.Sample(sampler_states[LINEAR], refract_uv).r, z_buffer_parameteres);

    float depth_delta = refract_depth - ocean_depth;

    // 深度差に応じて屈折量を制限
    offset *= saturate(depth_delta * 0.1f);

    refract_uv = AlignWithGrabTexel(screen_uv + offset, screen_size);

    refract_uv = saturate(refract_uv);

    refract_depth = ConvertProjectionDepthToLinearDepth(
    depth_texture.Sample(sampler_states[LINEAR], refract_uv).r, z_buffer_parameteres);

    depth_delta = refract_depth - ocean_depth;

    // 海面より手前の物体を参照しない
    result.uv = depth_delta < 0.0f
        ? screen_uv
        : refract_uv;

    result.depth_delta = depth_delta;

    return result;
}

float3 ComputeOceanRefraction(float2 uv, float3 N, float3 V,
    float ocean_depth, float crest_mask, float shadow_factor, out float fresnel)
{
    REFRACTION_RESULT refraction = ComputeRefraction(
        scene_depth, uv, N, ocean_depth);

    float3 color = scene_color.Sample(
        sampler_states[LINEAR_BORDER_WHITE], refraction.uv).rgb;

    // 水中での光の吸収
    color = ApplyWaterAbsorption(color, max(refraction.depth_delta, 0.0f));

    // フレネル反射率
    fresnel = ComputeWaterFresnel(N, V);

    // 太陽光・月光による散乱光
    float3 sun_sss = ComputeWaterSSS(V, GetSunLightDirection(),
        N, crest_mask, shadow_factor) * GetSunLightIntensity();

    float3 moon_sss = ComputeWaterSSS(V, GetMoonLightDirection(),
    N, crest_mask, shadow_factor) * GetMoonLightIntensity() * 0.15f;

    color += (sun_sss + moon_sss) * enable_sss;

    return color;
}

float3 ComputeFoamLighting(float3 N, float3 V, float shadow_factor)
{
    float wind_factor = saturate(
    (wind_speed - 2.0f) / (15.0f - 2.0f));

    float3 current_foam_color = lerp(
    foam_color.rgb, float3(1.0f, 1.0f, 1.0f), wind_factor * 0.3f);
    
    float sun_term = saturate(
    dot(N, GetSunLightDirection())) * GetSunLightIntensity();

    float moon_term = saturate(
        dot(N, GetMoonLightDirection())) * GetMoonLightIntensity();

    float foam_fresnel = pow(1.0f - saturate(dot(N, V)), 2.0f);

    float foam_shadow = lerp(0.5f, 1.0f, shadow_factor);

    float3 lighting = current_foam_color * 0.1f;

    lighting += (GetSunLightColor() * sun_term
        + GetMoonLightColor() * moon_term)
        * foam_shadow * 0.03f;

    lighting *= lerp(0.7f, 1.5f, foam_fresnel);

    return current_foam_color * lighting;
}

float3 ComputeOceanReflection(OCEAN_GBUFFER_DATA ocean,
    float2 uv, float3 N, float3 V, float3 world_position, float fresnel)
{
    return ComputeWaterReflection(
        ssr_tex,
        gbuffer_depth,
        ocean.linear_depth,
        uv,
        N,
        V,
        world_position,
        fresnel);
}

float3 CompositeOceanColor(float3 refracted_color, float3 reflection,
    float3 foam_lighting, float fresnel, float foam_mask)
{
    float3 water_color =
        refracted_color * (1.0f - fresnel)
        + reflection;

    return lerp(water_color, foam_lighting, foam_mask * enable_foam);
}

float4 main(VS_OUT pin) : SV_TARGET
{
    // 海面情報を取得
    OCEAN_GBUFFER_DATA ocean = LoadOceanData(pin.texcoord);

    if (ocean.lod_mode == -1)
        discard;

    // デバッグ表示
    if (is_debug)
        return float4(0.0f, 0.12f, 0.18f, 1.0f);

    // 海面の位置・法線・視線方向
    float3 world_position = ocean.world_position;
    float3 N = ocean.world_normal;
    float3 V = normalize(camera_position.xyz - world_position);

    // 海面下の地形情報を取得
    float scene_depth_linear;
    float3 terrain_position;

    if (!ValidateOceanPixel(
        pin.texcoord, ocean.linear_depth, scene_depth_linear, terrain_position))
    {
        discard;
    }

    // 泡の発生量
    float foam_mask = ComputeFoamMask(ocean, world_position, terrain_position);

    // 影
    float shadow_factor = ComputeCascadeShadow(cascade_shadowmaps, world_position);

    // 屈折
    float fresnel;

    float3 refracted_color = ComputeOceanRefraction(
    pin.texcoord, N, V, ocean.linear_depth, ocean.crest_mask, shadow_factor, fresnel);

    // 反射
    float3 reflection = ComputeOceanReflection(
        ocean, pin.texcoord, N, V, world_position, fresnel);

    // 泡のライティング
    float3 foam_lighting = ComputeFoamLighting(N, V, shadow_factor);

    // 最終合成
    float3 final_color = CompositeOceanColor(
        refracted_color, reflection, foam_lighting, fresnel, foam_mask);

    return float4(final_color, sea_color.a);
}

// References:
// https://catlikecoding.com/unity/tutorials/flow/looking-through-water/
// https://www.youtube.com/watch?v=kGEqaX4Y4bQ

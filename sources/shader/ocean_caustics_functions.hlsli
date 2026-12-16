#include "ocean_functions.hlsli"

cbuffer CUASTICS_CONSTANT_BUFFER : register(b5)
{
    // コースティクスの色と全体の強度
    float3 caustics_color;
    float intensity;

    // 乱流による集光模様の抽出範囲
    float2 turbulence_range;
    float curvature_scale;
    float focus_power;

    // 曲率による集光倍率・太陽光の影響・明暗のコントラスト
    float focus_multiplier;
    float sun_power;
    float intensity_power;
    float depth_fade_distance;
};

// 海面と水中の描画位置の高低差から水深を求め、
// 深くなるほどコースティクスの強度を減衰させる。
float SampleWaterDepth(float3 world_pos)
{
    float depth = SampleOceanHeight(world_pos) - world_pos.y;
    if (depth <= 0.0f)
        return 0.0f; // ← 水面上は強度ゼロ
    return saturate(1.0f - depth / depth_fade_distance);
}

// 波面の乱流と曲率から集光強度を計算する。
float EvaluateCausticsIntensity(OCEAN_SAMPLE_DATA ocean, float attenuation)
{
    // 波面の乱流から集光模様を抽出する。
    float turbulence = saturate(SampleTurbulence(ocean));
    turbulence = smoothstep(turbulence_range.x, turbulence_range.y, turbulence);

    // 波面の曲率から集光の強さを求める。
    float curvature = saturate(SampleCurvature(ocean) * curvature_scale);
    float focus = pow(curvature, focus_power);

    // 乱流・曲率・減衰率を合成して集光強度を求める。
    float caustics = turbulence * lerp(1.0f, focus_multiplier, focus) * attenuation;

    return pow(caustics, intensity_power);
}

float3 EvaluateCaustics(float3 world_pos, float3 caustics_color, float caustics_intensity)
{
    OCEAN_SAMPLE_DATA ocean = BuildOceanSampleData(world_pos, 0);

    // 水深による減衰
    float depth_fade = SampleWaterDepth(world_pos);

    // 太陽光の入射角による補正
    float4 d = SampleDerivatives(ocean);
    float3 ocean_normal = normalize(float3(-d.x, 1.0f, -d.y));
    float NoL = saturate(dot(ocean_normal, normalize(-sun_direction)));
    float sun_factor = pow(NoL, sun_power);

    // 共通の集光強度計算
    float caustics = EvaluateCausticsIntensity(ocean, depth_fade * sun_factor);
    return caustics_color * caustics * caustics_intensity;
}

float3 EvaluateCaustics(float3 scene_world_position, float3 scene_world_normal, float3 caustics_color, float caustics_intensity)
{
    // --------------------------------------------------------
    // 光の投影位置
    // --------------------------------------------------------

    float3 L = normalize(-sun_direction);
    float ocean_height = ocean_world._42;

    float3 ocean_normal = float3(0.0f, 1.0f, 0.0f);
    const float eta = 1.0f / 1.333f;
    float3 refract_dir = normalize(refract(L, ocean_normal, eta));

    float t = (ocean_height - scene_world_position.y) / max(-refract_dir.y, 0.001f);
    float3 ocean_hit = scene_world_position + refract_dir * t;

    // --------------------------------------------------------
    // 波面による屈折
    // --------------------------------------------------------

    OCEAN_SAMPLE_DATA ocean = BuildOceanSampleData(ocean_hit, float4(1, 1, 1, 1), 0);

    float4 derivatives = SampleDerivatives(ocean);
    ocean_normal = normalize(float3(-derivatives.x, 1.0f, -derivatives.y));
    refract_dir = normalize(refract(-L, ocean_normal, eta));

    // --------------------------------------------------------
    // 水深と地形への投影
    // --------------------------------------------------------

    float depth_fade = SampleWaterDepth(scene_world_position);

    float projection = 0.3f + 0.7f * abs(dot(scene_world_normal, -refract_dir));
    projection = pow(projection, sun_power);

    // 共通の集光強度計算
    float caustics = EvaluateCausticsIntensity(ocean, depth_fade * projection);
    return caustics_color * caustics * caustics_intensity;
}
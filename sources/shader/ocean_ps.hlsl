#include "fullscreen_quad.hlsli"
#include "ocean_gbuffer.hlsli"
#include "ocean_functions.hlsli"

#include "bidirectional_reflectance_distribution_function.hlsli"
#include "shadow_functions.hlsli"

// ============================================================
// Textures
// ============================================================

Texture2D<float4> scene_color : register(t0);
Texture2D<float>  scene_depth : register(t1);
Texture2D<float4> gbuffer_normal : register(t2);
Texture2D<float4> gbuffer_data : register(t3);
Texture2D<float>  gbuffer_depth : register(t4);

Texture2DArray cascade_shadowmaps : register(t5);
Texture2D ssr_tex : register(t6);

// 海面のGBufferから位置・法線・波の状態などを復元する。
// 後続の屈折・反射・ライティング計算で共通して使用する。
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

// シーン深度と海面深度を比較し、海面の背後に描画対象が存在するか判定する。
// 有効な場合は背景のワールド座標も復元する。
bool ValidateOceanPixel(float2 uv, float ocean_depth,
    out float scene_depth_linear, out float3 terrain_position)
{
    float scene_depth_raw = scene_depth.Sample(sampler_states[POINT], uv);

    scene_depth_linear = ConvertProjectionDepthToLinearDepth(
        scene_depth_raw, z_buffer_parameteres);

    const float OCEAN_DEPTH_BIAS = 0.05f;

    if (scene_depth_linear < ocean_depth - OCEAN_DEPTH_BIAS)
        return false;

    terrain_position = DecodeWorldPosition(uv, scene_depth_linear, 
        inv_view_projection, z_buffer_parameteres);

    return true;
}

// 法線方向に画面UVをずらし、水面越しに見える背景を歪ませる。
// 屈折先の深度を確認してオフセット量を調整し、
// 海面より手前の物体を参照しないようにする。
REFRACTION_RESULT ComputeRefraction(Texture2D<float> depth_texture,
    float2 screen_uv, float3 normal, float ocean_depth)
{
    REFRACTION_RESULT result;

    float2 offset = normal.xz
    * water_refraction_strength * enable_refraction;
    offset.y *= screen_size.x / screen_size.y;

    float2 refract_uv = AlignWithGrabTexel(screen_uv + offset, screen_size);

    refract_uv = saturate(refract_uv);

    // 仮の屈折先の深度を取得する。
    float refract_depth = ConvertProjectionDepthToLinearDepth(
        depth_texture.Sample(sampler_states[LINEAR], refract_uv).r, z_buffer_parameteres);

    float depth_delta = refract_depth - ocean_depth;

    // 深度差に応じて屈折量を調整する。
    offset *= saturate(depth_delta * 0.1f);

    refract_uv = AlignWithGrabTexel(screen_uv + offset, screen_size);
    refract_uv = saturate(refract_uv);

    // 調整後の屈折先で深度を再取得する。
    refract_depth = ConvertProjectionDepthToLinearDepth(
        depth_texture.Sample(sampler_states[LINEAR], refract_uv).r, z_buffer_parameteres);

    depth_delta = refract_depth - ocean_depth;

    // 海面より手前の物体を参照する場合は屈折を無効化する。
    result.uv = depth_delta < 0.0f ? screen_uv : refract_uv;
    result.depth_delta = depth_delta;

    return result;
}

// 屈折先の背景色を取得し、水中での光の吸収を適用する。
// フレネル反射率も計算し、反射・屈折の合成に使用する。
float3 ComputeOceanRefraction(float2 uv,
    float3 N, float3 V, float ocean_depth, out float fresnel)
{
    REFRACTION_RESULT refraction =
    ComputeRefraction(scene_depth, uv, N, ocean_depth);

    float3 color = scene_color.Sample(
        sampler_states[LINEAR_BORDER_WHITE], refraction.uv).rgb;

    // 水中を通過する距離に応じて光を吸収する。
    color = ApplyWaterAbsorption(
        color, max(refraction.depth_delta, 0.0f));

    // 視線角度に応じたフレネル反射率を計算する。
    fresnel = ComputeWaterFresnel(N, V);

    return color;
}

// GGXを利用して直接光による鏡面反射を計算する。
// 法線・視線方向・光源方向からハーフベクトルを求め、
// BRDFと光源の強度を組み合わせる。
float3 ComputeDirectSpecular(float3 N, float3 V, float3 L,
    float roughness, float3 light_color, float light_intensity, float shadow_factor)
{
    float NoL = saturate(dot(N, L));
    float NoV = saturate(dot(N, V));

    // 光源が水面の裏側にある場合は反射しない。
    if (NoL <= 0.0f || NoV <= 0.0f)
        return 0.0f;

    float3 H = normalize(V + L);

    float VoH = saturate(dot(V, H));
    float NoH = saturate(dot(N, H));

    // 水の誘電体としてのF0。
    const float3 F0 = float3(0.02f, 0.02f, 0.02f);
    const float3 F90 = float3(1.0f, 1.0f, 1.0f);

    // GGXの粗さパラメータ。
    float alpha_roughness = roughness * roughness;

    // GGX BRDFによる鏡面反射を計算する。
    float3 specular = BRDFSpecularGGX(
        F0, F90, alpha_roughness, VoH, NoL, NoV, NoH);

    // 入射光の強度と影を反映する。
    return specular * light_color * light_intensity * NoL * shadow_factor;
}

// 太陽光・月光による鏡面反射と水面内部の散乱光を計算する。
// 波の傾斜に応じて粗さを変化させ、
// 水面の形状に沿った鏡面反射を表現する。
float3 ComputeOceanLighting(float3 N, float3 V, float crest_mask,
    float foam_mask, float shadow_factor, out float roughness)
{
    // 水面の傾斜に応じて粗さを変化させる。
    float slope_factor = saturate(length(N.xz));
    roughness = lerp(0.015f, 0.20f, slope_factor);

    // 泡が存在する部分は粗さを増加させる。
    roughness = lerp(roughness, 0.45f, foam_mask);

    // 太陽光による鏡面反射。
    float3 sun_specular = ComputeDirectSpecular(
        N, V, GetSunLightDirection(), roughness,
        GetSunLightColor(), GetSunLightIntensity(), shadow_factor);

    // 月光による鏡面反射。
    float3 moon_specular = ComputeDirectSpecular(
        N, V, GetMoonLightDirection(), roughness,
        GetMoonLightColor(), GetMoonLightIntensity(), shadow_factor);

    // 太陽光による水面内部の散乱光。
    float3 sun_sss = ComputeWaterSSS(
        V, GetSunLightDirection(), N, crest_mask,
        shadow_factor) * GetSunLightIntensity();

    // 月光による水面内部の散乱光。
    float3 moon_sss = ComputeWaterSSS(
        V, GetMoonLightDirection(), N, crest_mask,
        shadow_factor) * GetMoonLightIntensity() * 0.15f;

    // 直接光による鏡面反射と散乱光を合成する。
    float3 specular = sun_specular + moon_specular;
    float3 sss = (sun_sss + moon_sss) * enable_sss;

    return specular + sss;
}

// SSRから周囲の景色の反射を取得する。
// フレネル反射率を利用して視線角度に応じた反射を表現する。
float3 ComputeOceanReflection(
    OCEAN_GBUFFER_DATA ocean,
    float2 uv,
    float3 N,
    float3 V,
    float3 world_position,
    float fresnel)
{
    return ComputeWaterReflection(
        ssr_tex, gbuffer_depth, ocean.linear_depth,
        uv, N, V, world_position, fresnel);
}

// 泡に対する独立したライティングを計算する。
// 太陽光・月光・視線角度・影を利用して泡の明るさを調整する。
float3 ComputeFoamLighting(float3 N, float3 V, float shadow_factor)
{
    float sun_term = saturate(dot(N, GetSunLightDirection())) * GetSunLightIntensity();
    float moon_term = saturate(dot(N, GetMoonLightDirection())) * GetMoonLightIntensity();

    float foam_fresnel = pow(1.0f - saturate(dot(N, V)), 2.0f);
    float foam_shadow = lerp(0.5f, 1.0f, shadow_factor);

    float3 lighting = foam_color.rgb * 0.1f;

    lighting += (
        GetSunLightColor() * sun_term
        + GetMoonLightColor() * moon_term)
        * foam_shadow * 0.03f;

    lighting *= lerp(0.7f, 1.5f, foam_fresnel);

    return foam_color.rgb * lighting;
}

// 屈折・SSR・直接光・泡を合成して最終的な海面の色を生成する。
float3 CompositeOceanColor(float3 refracted_color, float3 reflection,
    float3 direct_lighting, float3 foam_lighting, float fresnel, float foam_mask)
{
    // フレネル反射率に基づいて屈折と反射を合成する。
    float3 water_color = refracted_color * (1.0f - fresnel) + reflection;

    // 直接光による鏡面反射と散乱光を加算する。
    water_color += direct_lighting;

    // 泡のライティングを最終合成する。
    return lerp(water_color, foam_lighting, foam_mask * enable_foam);
}

float4 main(VS_OUT pin) : SV_TARGET
{
    // 海面情報を取得する。
    OCEAN_GBUFFER_DATA ocean = LoadOceanData(pin.texcoord);

    if (ocean.lod_mode == 0)
        discard;

    // デバッグ表示。
    if (is_debug)
        return float4(0.0f, 0.12f, 0.18f, 1.0f);

    // 海面の位置・法線・視線方向を取得する。
    float3 world_position = ocean.world_position;
    float3 N = normalize(ocean.world_normal);
    float3 V = normalize(camera_position.xyz - world_position);

    // 波頭情報を取得する。
    float crest_mask = saturate(ocean.crest_mask);

    // 泡マスクを取得する。
    float foam_mask = saturate(max(
        ocean.foam_mask, crest_mask * 0.5f));

    // 海面下の地形情報を取得する。
    float scene_depth_linear;
    float3 terrain_position;

    if (!ValidateOceanPixel(pin.texcoord, ocean.linear_depth,
        scene_depth_linear, terrain_position))
    {
        discard;
    }

    // カスケードシャドウマップから影を取得する。
    float shadow_factor = ComputeCascadeShadow(
        cascade_shadowmaps, world_position);

    // Refraction ------------------------------------------

    // 背景色を取得し、水中での光の吸収を適用する。
    float fresnel;

    float3 refracted_color = ComputeOceanRefraction(
        pin.texcoord, N, V, ocean.linear_depth, fresnel);

    // Direct Lighting ------------------------------------------

    // GGXによる鏡面反射と水面内部の散乱光を計算する。
    float roughness;

    float3 direct_lighting = ComputeOceanLighting(
        N, V, crest_mask, foam_mask, shadow_factor, roughness);

    // SSR ------------------------------------------

    // スクリーンスペース上の情報から周囲の景色を反射する。
    float3 reflection = ComputeOceanReflection(
        ocean, pin.texcoord, N, V, world_position, fresnel);

    // Foam Lighting ------------------------------------------

    // 泡に対する独立したライティングを計算する。
    float3 foam_lighting = 
    ComputeFoamLighting(N, V, shadow_factor);

    // Final Composite ------------------------------------------

    // 屈折・反射・直接光・泡を合成する。
    float3 final_color = CompositeOceanColor(
        refracted_color, reflection, direct_lighting,
        foam_lighting, fresnel, foam_mask);

    return float4(final_color, sea_color.a);
}

// References:
// https://catlikecoding.com/unity/tutorials/flow/looking-through-water/
// https://github.com/gasgiant/FFT-Ocean/tree/main/Assets/Scripts
// https://www.youtube.com/watch?v=kGEqaX4Y4bQ
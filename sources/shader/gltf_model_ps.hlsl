#include "gltf_model_common.hlsli"

#include "primitive_common.hlsli"

#include "shadow_functions.hlsli"
#include "bidirectional_reflectance_distribution_function.hlsli"
#include "ocean_caustics_functions.hlsli"
#include "gbuffer.hlsli"

#define BASECOLOR_TEXTURE          0
#define METALLIC_ROUGHNESS_TEXTURE 1
#define NORMAL_TEXTURE             2
#define EMISSIVE_TEXTURE           3
#define OCCLUSION_TEXTURE          4
Texture2D<float4> material_textures[5] : register(t1);
Texture2DArray cascade_shadowmaps : register(t6);
Texture2D<float> ocean_depth : register(t7);

#include "material.hlsli"
StructuredBuffer<MaterialConstants> materials : register(t0);

static const uint NUM_CASCADES = 4;

float4 main(VS_OUT pin, bool is_front_face : SV_IsFrontFace) : SV_TARGET
{
    const float GAMMA = 2.2;

    MaterialConstants m = materials[material];

    // --- BaseColor ---------------------------------------------------------
    float4 base_color_factor = m.pbr_metallic_roughness.base_color_factor;

    if (m.pbr_metallic_roughness.base_color_texture.index > -1)
    {
        float4 sampled = material_textures[BASECOLOR_TEXTURE].Sample(sampler_states[ANISOTROPIC], pin.texcoord);
        sampled.rgb = pow(sampled.rgb, GAMMA);
        base_color_factor *= sampled;
    }
    if (m.alpha_mode == 0 /*OPAQUE*/)
    {
        base_color_factor.a = 1.0;
    }
    else if (m.alpha_mode == 1 /*MASK*/ || m.alpha_mode == 2 /*BLEND*/)
    {
        clip(base_color_factor.a - m.alpha_cutoff);
    }

    // --- Emissive ----------------------------------------------------------
    float3 emissive_factor = m.emissive_factor;

    if (m.emissive_texture.index > -1)
    {
        float4 sampled = material_textures[EMISSIVE_TEXTURE].Sample(sampler_states[ANISOTROPIC], pin.texcoord);
        sampled.rgb = pow(sampled.rgb, GAMMA);
        emissive_factor *= sampled.rgb;
    }

    // --- Metallic / Roughness ----------------------------------------------
    float roughness_factor = saturate(m.pbr_metallic_roughness.roughness_factor);
    float metallic_factor = saturate(m.pbr_metallic_roughness.metallic_factor);

    if (m.pbr_metallic_roughness.metallic_roughness_texture.index > -1)
    {
        float4 sampled = material_textures[METALLIC_ROUGHNESS_TEXTURE].Sample(sampler_states[LINEAR], pin.texcoord);
        roughness_factor *= sampled.g;
        metallic_factor *= sampled.b;
    }

    roughness_factor = saturate(roughness_factor);
    metallic_factor = saturate(metallic_factor);

    // --- Occlusion ---------------------------------------------------------
    float occlusion_factor = 1.0f;
    if (m.occlusion_texture.index > -1)
    {
        float4 sampled = material_textures[OCCLUSION_TEXTURE].Sample(sampler_states[LINEAR], pin.texcoord);
        occlusion_factor = sampled.r;
    }

    float occlusion_strength = m.occlusion_texture.strength;
    occlusion_strength = saturate(occlusion_strength);

    // --- Fresnel / BRDF 係数 ----------------------------------------------
    const float3 f0 = lerp(0.04f, base_color_factor.rgb, metallic_factor);
    const float3 f90 = 1.0f;
    const float alpha_roughness = roughness_factor * roughness_factor;
    const float3 c_diff = lerp(base_color_factor.rgb, .0f, metallic_factor);

    // --- View / Normal / Tangent space -------------------------------------
    const float3 P = pin.world_normal.xyz;
    const float3 V = normalize(camera_position.xyz - pin.world_position.xyz);

    float3 N = normalize(pin.world_normal.xyz);
    float3 T = has_tangent ? normalize(pin.world_tangent.xyz) : float3(1, 0, 0);
    float sigma = has_tangent ? pin.world_tangent.w : 1.0f;
    T = normalize(T - N * dot(N, T));
    float3 B = normalize(cross(N, T) * sigma);

    // double_sided / front-face 対応
    if (!is_front_face && m.double_sided != 0)
    {
        N = -N;
        T = -T;
        B = -B;
    }

    // Normal map
    if (m.normal_texture.index > -1)
    {
        float4 sampled = material_textures[NORMAL_TEXTURE].Sample(
            sampler_states[LINEAR], pin.texcoord);

        float3 normal_factor = sampled.xyz * 2.0f - 1.0f;
        normal_factor = normalize(
            normal_factor * float3(m.normal_texture.scale,
                                   m.normal_texture.scale,
                                   1.0f));

        float3 N_ts = normal_factor;
        float3 N_ws = normalize(N_ts.x * T + N_ts.y * B + N_ts.z * N);

        // 極端に壊れないように
        if (all(N_ws == 0))
            N_ws = N;
        N = N_ws;
    }

// --- Direct Lighting ----------------------------------------------------
    float3 direct_diffuse = 0.0f;
    float3 direct_specular = 0.0f;

    float NoV = max(0.0f, dot(N, V));

    if (NoV > 0.0f)
    {
    // 太陽光
    {
            float3 L = GetSunLightDirection();
            float3 Li = GetSunLightColor();

            float NoL = max(0.0f, dot(N, L));

            if (NoL > 0.0f)
            {
                float3 H = normalize(V + L);
                float NoH = max(0.0f, dot(N, H));
                float HoV = max(0.0f, dot(H, V));

                direct_diffuse += Li * NoL *
                BRDFLambertian(f0, f90, c_diff, HoV);

                direct_specular += Li * NoL *
                BRDFSpecularGGX(
                    f0, f90, alpha_roughness,
                    HoV, NoL, NoV, NoH);
            }
        }

    // 月光
    {
            float3 L = GetMoonLightDirection();
            float3 Li = GetMoonLightColor();

            float NoL = max(0.0f, dot(N, L));

            if (NoL > 0.0f)
            {
                float3 H = normalize(V + L);
                float NoH = max(0.0f, dot(N, H));
                float HoV = max(0.0f, dot(H, V));

                direct_diffuse += Li * NoL *
                BRDFLambertian(f0, f90, c_diff, HoV);

                direct_specular += Li * NoL *
                BRDFSpecularGGX(
                    f0, f90, alpha_roughness,
                    HoV, NoL, NoV, NoH);
            }
        }
    }

    int cascade_index = NUM_CASCADES - 1;

    float4 view_pos = mul(float4(pin.world_position.xyz, 1.0f), view);
    float view_depth = view_pos.z;

[unroll]
    for (int i = 0; i < NUM_CASCADES; i++)
    {
        if (view_depth < cascaded_plane_distances[i])
        {
            cascade_index = i;
            break;
        }
    }

    // ライトから見たNDC座標を計算
    float4 wvp_pos = mul(float4(pin.world_position.xyz, 1.0f), cascaded_matrices[cascade_index]);

    // NDC座標からUV座標を算出する
    wvp_pos /= wvp_pos.w;
    wvp_pos.y = -wvp_pos.y;
    wvp_pos.xy = 0.5f * wvp_pos.xy + 0.5f;

    float shadow_factor = 0.0f;

    // シャドウマップのUV範囲内か、深度値が範囲内化を判定する
    if (wvp_pos.z >= 0 && wvp_pos.z <= 1 &&
                    wvp_pos.x >= 0 && wvp_pos.x <= 1 &&
                    wvp_pos.y >= 0 && wvp_pos.y <= 1)
    {
        shadow_factor = ComputePCF(cascade_shadowmaps, wvp_pos.xy, wvp_pos.z - shadow_depth_bias, cascade_index);

        // 深度値を比較して影かどうかを判定する
        if (debug_draw)
        {
            float3 debug_color[4] = {
                float3(1, 0, 0),
                float3(0, 1, 0),
                float3(0, 0, 1),
                float3(1, 1, 0)
            };
            
            direct_diffuse *= debug_color[cascade_index];
            direct_specular *= debug_color[cascade_index];
        }
        else
        {
            float3 shadow_tint = lerp(shadow_color.rgb, 1.0f.xxx, shadow_factor);

            direct_diffuse *= shadow_tint;
            direct_specular *= shadow_factor;
        }
    }

    // --- Image Based Lighting ----------------------------------------------
    float3 ibl_diffuse = IBLRadianceLambertian(N, V, roughness_factor, c_diff, f0) * ibl_diffuse_intensity;
    float3 ibl_specular = IBLRadianceGGX(N, V, roughness_factor, f0) * ibl_specular_intensity;

    // --- Occlusion 適用 --------------------
    float3 emmisive = emissive_factor;
    ibl_diffuse *= lerp(1.0f, occlusion_factor, occlusion_strength);
    ibl_specular *= lerp(1.0f, occlusion_factor, occlusion_strength);

    float3 diffuse = direct_diffuse + ibl_diffuse;
    float3 specular = direct_specular + ibl_specular;

    float3 Lo = diffuse + specular + emmisive;

    float2 screen_uv = pin.position.xy / screen_size;
    float ocean_linear_depth = DecodeLinearDepth(ocean_depth,
        sampler_states[POINT], screen_uv);

    float3 ocean_world_position = DecodeWorldPosition(screen_uv,
        ocean_linear_depth, inv_view_projection, z_buffer_parameteres);

    if (pin.world_position.y < ocean_world_position.y)
    {
        Lo += EvaluateCaustics(
        pin.world_position.xyz,
        pin.world_normal.xyz,
        caustics_color,
        intensity);
    }

    return float4(Lo, base_color_factor.a);
}

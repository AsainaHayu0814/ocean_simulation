#include "fullscreen_quad.hlsli"

#include "utility.hlsli"
#include "gbuffer.hlsli"

#include "bidirectional_reflectance_distribution_function.hlsli"
#include "shadow_functions.hlsli"
#include "ocean_functions.hlsli"
#include "environment_common.hlsli"

Texture2D<float4> gbuffer_base_color     : register(t0);
Texture2D<float4> gbuffer_emissive_color : register(t1);
Texture2D<float4> gbuffer_normal         : register(t2);
Texture2D<float4> gbuffer_parameter      : register(t3);
Texture2D<float>  gbuffer_depth          : register(t4);

Texture2D<float> ao_map           : register(t5);
Texture2DArray   cascade_shadowmaps : register(t6);
Texture2D<float> cloud_shadowmap    : register(t7);

static const uint NUM_CASCADES = 4;
float3 FresnelSchlickRoughness(
    float cosTheta,
    float3 F0,
    float roughness)
{
    return F0 + (max(float3(1.0 - roughness, 1.0 - roughness, 1.0 - roughness),
    F0) - F0) * pow(1.0 - cosTheta, 5.0);
}

float4 main(VS_OUT pin) : SV_TARGET
{
    PS_GBUFFER_TEXTURES gbuffer_textures;
    gbuffer_textures.base_color = gbuffer_base_color;
    gbuffer_textures.emissive_color = gbuffer_emissive_color;
    gbuffer_textures.normal = gbuffer_normal;
    gbuffer_textures.parameter = gbuffer_parameter;
    gbuffer_textures.depth = gbuffer_depth;
    gbuffer_textures.state = sampler_states[POINT];
    GBUFFER_DATA data;
    data = DecodeGBuffer(gbuffer_textures, pin.texcoord, inv_view_projection, z_buffer_parameteres);

    const float3 f0 = lerp(0.04, data.base_color, data.metalness);
    const float3 f90 = 1.0;
    const float alpha_roughness = data.roughness * data.roughness;
    const float3 c_diff = lerp(data.base_color, 0.0, data.metalness);

    const float3 N = data.world_normal;
    const float3 V = normalize(camera_position.xyz - data.world_position);

    float3 diffuse = 0;
    float3 specular = 0;

    // Loop for shading process for each light
    float3 L = GetMainLightDirection();
    float3 Li = GetMainLightColor();
    const float NoL = max(0.0, dot(N, L));
    const float NoV = max(0.0, dot(N, V));

    if (NoL > 0.0f/* && NoV > 0.0f*/)
    {
        const float3 R = reflect(-L, N);
        const float3 H = normalize(V + L);

        const float NoH = max(0.0, dot(N, H));
        const float HoV = max(0.0, dot(H, V));

        diffuse += Li * NoL * BRDFLambertian(f0, f90, c_diff, HoV);
        specular += Li * NoL * BRDFSpecularGGX(f0, f90, alpha_roughness, HoV, NoL, NoV, NoH);
    }

    int cascade_index = NUM_CASCADES - 1;

    float4 view_pos = mul(float4(data.world_position, 1.0f), view);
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
    float4 wvp_pos = mul(float4(data.world_position, 1.0f), cascaded_matrices[cascade_index]);

    // NDC座標からUV座標を算出する
    wvp_pos /= wvp_pos.w;
    wvp_pos.y = -wvp_pos.y;
    wvp_pos.xy = 0.5f * wvp_pos.xy + 0.5f;

    // シャドウマップのUV範囲内か、深度値が範囲内化を判定する
    if (wvp_pos.z >= 0 && wvp_pos.z <= 1 &&
                    wvp_pos.x >= 0 && wvp_pos.x <= 1 &&
                    wvp_pos.y >= 0 && wvp_pos.y <= 1)
    {
        float shadow = ComputePCF(cascade_shadowmaps, wvp_pos.xy, wvp_pos.z - shadow_depth_bias, cascade_index);

        if (debug_draw)
        {
            float3 debug_color[4] = {
                float3(1, 0, 0),
                float3(0, 1, 0),
                float3(0, 0, 1),
                float3(1, 1, 0)
            };
            
            diffuse = diffuse * debug_color[cascade_index];
            specular = specular * debug_color[cascade_index];
        }
        else
        {
        
        // 深度値を比較して影かどうかを判定する
            diffuse = diffuse * lerp(shadow_color, 1.0f, shadow);
            specular *= shadow;
        }
    }

    float3 direct_diffuse = diffuse;
    float3 direct_specular = specular;

    // 影が見づらいから一旦移動
    // Image based lighting
    float3 F = FresnelSchlickRoughness(NoV, f0, data.roughness);
    float3 kS = F;
    float3 kD = (1.0 - kS) * (1.0 - data.metalness);
    float3 ambient_diffuse = IBLRadianceLambertian(N, V, data.roughness, c_diff, f0) * kD * ibl_diffuse_intensity;
    float3 ambient_specular = IBLRadianceGGX(N, V, data.roughness, f0) * kS * ibl_specular_intensity;

    //// --- Occlusion 適用 --------------------
    diffuse = lerp(diffuse, diffuse * data.occlusion_factor, data.occlusion_strength);
    specular = lerp(specular, specular * data.occlusion_factor, data.occlusion_strength);

    //  GTAO による遮蔽処理

    float ao_factor = ao_map.Sample(sampler_states[LINEAR], pin.texcoord).r;;
    ambient_diffuse *= ao_factor;

    float specular_ao = saturate(pow(NoV + ao_factor, exp2(-16.0 * data.roughness - 1.0)) - 1.0 + ao_factor);
    ambient_specular *= specular_ao;

    float3 Lo = direct_diffuse + direct_specular
    + ambient_diffuse + ambient_specular + data.emissive_color;

    return float4(Lo, 1);

}

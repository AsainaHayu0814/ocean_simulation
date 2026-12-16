#include "gltf_model_common.hlsli"

#include "scene_common.hlsli"
#include "primitive_common.hlsli"

#include "utility.hlsli"
#include "gbuffer.hlsli"

#include "material.hlsli"
StructuredBuffer<MaterialConstants> materials : register(t0);

// UNIT.36
#define BASECOLOR_TEXTURE 0
#define METALLIC_ROUGHNESS_TEXTURE 1
#define NORMAL_TEXTURE 2
#define EMISSIVE_TEXTURE 3
#define OCCLUSION_TEXTURE 4
Texture2D<float4> material_textures[5] : register(t1);

PS_GBUFFER_OUT main(VS_OUT pin, bool is_front_face : SV_IsFrontFace)
{
    const float GAMMA = 2.2;

    const MaterialConstants m = materials[material];

    float4 base_color = m.pbr_metallic_roughness.base_color_factor;
    const int basecolor_texture = m.pbr_metallic_roughness.base_color_texture.index;
    if (basecolor_texture > -1)
    {
        float4 sampled = material_textures[BASECOLOR_TEXTURE].Sample(sampler_states[ANISOTROPIC], pin.texcoord);
        sampled.rgb = pow(sampled.rgb, GAMMA);
        base_color *= sampled;
    }
    if (m.alpha_mode == 0 /*OPAQUE*/)
    {
        base_color.a = 1.0;
    }
    else if (m.alpha_mode == 1 /*MASK*/ || m.alpha_mode == 2 /*BLEND*/)
    {
        clip(base_color.a - m.alpha_cutoff);
    }

    float3 emisive_color = m.emissive_factor;
    const int emissive_texture = m.emissive_texture.index;
    if (emissive_texture > -1)
    {
        float4 sampled = material_textures[EMISSIVE_TEXTURE].Sample(sampler_states[ANISOTROPIC], pin.texcoord);
        sampled.rgb = pow(sampled.rgb, GAMMA);
        emisive_color *= sampled.rgb;
    }

    float roughness = m.pbr_metallic_roughness.roughness_factor;
    float metalness = m.pbr_metallic_roughness.metallic_factor;
    const int metallic_roughness_texture = m.pbr_metallic_roughness.metallic_roughness_texture.index;
    if (metallic_roughness_texture > -1)
    {
        float4 sampled = material_textures[METALLIC_ROUGHNESS_TEXTURE].Sample(sampler_states[LINEAR], pin.texcoord);
        roughness *= sampled.g;
        metalness *= sampled.b;
    }

    float occlusion_factor = 1.0;
    const int occlusion_texture = m.occlusion_texture.index;
    if (occlusion_texture > -1)
    {
        float4 sampled = material_textures[OCCLUSION_TEXTURE].Sample(sampler_states[LINEAR], pin.texcoord);
        occlusion_factor *= sampled.r;
    }
    const float occlusion_strength = m.occlusion_texture.strength;

    float3 N = normalize(pin.world_normal.xyz);
    float3 T = has_tangent ? normalize(pin.world_tangent.xyz) : float3(1, 0, 0.0001);
    float sigma = has_tangent ? pin.world_tangent.w : 1.0;
    T = normalize(T - N * dot(N, T));
    float3 B = normalize(cross(N, T) * sigma);
    // For a back-facing surface, the tangential basis vectors are negated.
    //    T = -T;
    //    B = -B;
    //    N = -N;

    if (!is_front_face && m.double_sided != 0)
    {
        T = -T;
        B = -B;
        N = -N;
    }

    const int normal_texture = m.normal_texture.index;
    if (normal_texture > -1)
    {
        float4 sampled = material_textures[NORMAL_TEXTURE].Sample(sampler_states[LINEAR], pin.texcoord);
        float3 normal_factor = sampled.xyz;
        normal_factor = (normal_factor * 2.0) - 1.0;
        normal_factor = normalize(normal_factor * float3(m.normal_texture.scale, m.normal_texture.scale, 1.0));
        N = normalize((normal_factor.x * T) + (normal_factor.y * B) + (normal_factor.z * N));
    }

    //  GBufferDataに出力情報をまとめる
    GBUFFER_DATA data;
    data.base_color = base_color.rgb;
    data.shading_model = 0;
    data.emissive_color = emisive_color;
    data.world_normal = N;
    data.world_position = pin.world_position.xyz;

    //  data.depth はEncode時はいらない
    data.roughness = roughness;
    data.metalness = metalness;
    data.occlusion_factor = occlusion_factor;
    data.occlusion_strength = occlusion_strength;
    
#if 0 // 頂点カラー確認用
    if (wind_type > 0)
    {
        //data.base_color = pin.color;
    }
#endif

    return EncodeGBuffer(data, view_projection, z_buffer_parameteres);
}

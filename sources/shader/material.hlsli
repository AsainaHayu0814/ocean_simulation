#ifndef MATERIAL_HLSLI
#define MATERIAL_HLSLI

struct TextureInfo
{
    int index;
    int texcoord;
};

struct NormalTextureInfo
{
    int index;
    int texcoord;
    float scale;
};

struct OcclusionTextureInfo
{
    int index;
    int texcoord;
    float strength;
};

struct PBRMetallicRoughness
{
    float4 base_color_factor;

    TextureInfo base_color_texture;

    float metallic_factor;
    float roughness_factor;

    TextureInfo metallic_roughness_texture;
};

struct MaterialConstants
{
    float3 emissive_factor;
    int alpha_mode;

    float alpha_cutoff;
    int double_sided;    
    int padding;

    PBRMetallicRoughness pbr_metallic_roughness;

    NormalTextureInfo normal_texture;
    OcclusionTextureInfo occlusion_texture;
    TextureInfo emissive_texture;
};

#endif

#ifndef __GBUFFER_HLSLI__
#define __GBUFFER_HLSLI__

#include "utility.hlsli"
#include "gbuffer_functions.hlsli"

//  ピクセルシェーダーへの出力用構造体
struct PS_GBUFFER_OUT
{
    float4 base_color     : SV_TARGET0;
    float4 emissive_color : SV_TARGET1;
    float4 normal         : SV_TARGET2;
    float4 parameter      : SV_TARGET3;
    float  depth          : SV_TARGET4;
};
struct GBUFFER_DATA
{
    float3 base_color; //  ベースカラー
    int    shading_model; //  シェーディング方式
    float3 emissive_color; //  自己発光色
    float3 world_normal; //  ワールド法線
    float3 world_position; //  ワールド座標
    float  linear_depth; //  線形深度(Decode時のみ)
    float  roughness; //  粗さ
    float  metalness; //  金属質
    float  occlusion_factor; //  遮蔽値
    float  occlusion_strength; //  遮蔽強度
};

//  GBufferテクスチャ受け渡し用構造体
struct PS_GBUFFER_TEXTURES
{
    Texture2D<float4> base_color;
    Texture2D<float4> emissive_color;
    Texture2D<float4> normal;
    Texture2D<float4> parameter;
    Texture2D<float>  depth;
    SamplerState state;
};

//  UV空間上の速度計算用関数
float2 CalculateUVspaceVelocity(float4 current_clip_position, float4 previous_clip_position)
{
    current_clip_position /= current_clip_position.w;
    previous_clip_position /= previous_clip_position.w;
    current_clip_position.xy = current_clip_position.xy * float2(0.5f, -0.5f) + 0.5f;
    previous_clip_position.xy = previous_clip_position.xy * float2(0.5f, -0.5f) + 0.5f;
    return (current_clip_position.xy - previous_clip_position.xy);
}

PS_GBUFFER_OUT EncodeGBuffer(in GBUFFER_DATA data, matrix view_projection, float4 z_buffer_parameteres)
{
    PS_GBUFFER_OUT ret = (PS_GBUFFER_OUT) 0;
    ret.base_color.rgb = data.base_color;
    ret.base_color.a = data.shading_model / 32.0f;
    ret.emissive_color.rgb = data.emissive_color;
    ret.emissive_color.a = 1;
    ret.normal.rgb = data.world_normal;
    ret.normal.a = 1;
    ret.parameter.r = data.roughness;
    ret.parameter.g = data.metalness;
    ret.parameter.b = data.occlusion_factor;
    ret.parameter.a = data.occlusion_strength;
    float4 position = mul(float4(data.world_position, 1.0f), view_projection);
    ret.depth = ConvertProjectionDepthToLinearDepth(position.z / position.w, z_buffer_parameteres);

    return ret;
};

GBUFFER_DATA DecodeGBuffer(PS_GBUFFER_TEXTURES textures, float2 uv, matrix inverse_view_projection_transform, float4 z_buffer_parameteres)
{
    float4 base_color = textures.base_color.SampleLevel(textures.state, uv, 0);
    float4 emissive_color = textures.emissive_color.SampleLevel(textures.state, uv, 0);
    float4 parameter = textures.parameter.SampleLevel(textures.state, uv, 0);
    float linear_depth = DecodeLinearDepth(textures.depth, textures.state, uv);

    GBUFFER_DATA ret = (GBUFFER_DATA) 0;
    ret.base_color = DecodeBaseColor(textures.base_color, textures.state, uv);
    ret.shading_model = (int) (base_color.a * 32.0f + 0.5f);
    ret.emissive_color = emissive_color.rgb;
    ret.world_normal = DecodeWorldNormal(textures.normal, textures.state, uv);
    ret.roughness = parameter.r;
    ret.metalness = parameter.g;
    ret.occlusion_factor = parameter.b;
    ret.occlusion_strength = parameter.a;
    ret.linear_depth = linear_depth;
    ret.world_position = DecodeWorldPosition(uv, linear_depth, inverse_view_projection_transform, z_buffer_parameteres);
    return ret;
}

#endif  //  __GBUFFER_HLSLI__

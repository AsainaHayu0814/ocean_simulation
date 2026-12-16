#ifndef __GLTF_MODEL_COMMON_HLSL__
#define __GLTF_MODEL_COMMON_HLSL__

struct VS_OUT
{
    float4 position       : SV_POSITION;
    float4 world_position : POSITION;
    float4 world_normal   : NORMAL;
    float4 world_tangent  : TANGENT;
    float2 texcoord       : TEXCOORD;
    float3 shadow_texcoord        : TEXCOORD1;
    float4 current_clip_position  : CLIP_POSITION0;
    float4 previous_clip_position : CLIP_POSITION1;

    float4 color : COLOR;
};

#endif

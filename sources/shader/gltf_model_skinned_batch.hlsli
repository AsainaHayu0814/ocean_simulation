#ifndef __GLTF_MODEL_SKINNED_BATCH_HLSLI__
#define __GLTF_MODEL_SKINNED_BATCH_HLSLI__

struct VS_IN
{
    float4 position : POSITION;
    float4 normal   : NORMAL;
    float4 tangent  : TANGENT;
    float2 texcoord : TEXCOORD;
    float4 color    : COLOR;
    uint4 joints    : JOINTS;
    float4 weights  : WEIGHTS;
};

#endif // __GLTF_MODEL_SKINNED_BATCH_HLSLI__

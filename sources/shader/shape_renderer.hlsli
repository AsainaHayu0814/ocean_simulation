#ifndef __SHAPE_RENDERER_HLSLI__
#define __SHAPE_RENDERER_HLSLI__

struct VS_OUT
{
    float4 position : SV_POSITION;
    float4 color : COLOR;
};

cbuffer MESH_DATA_CONSTANT_BUFFER : register(b1)
{
    row_major float4x4 worldViewProjection;
    float4 color;
};

#endif // __SHAPE_RENDERER_HLSLI__

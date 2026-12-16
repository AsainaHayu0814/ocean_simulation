#ifndef __OCEAN_HLSLI__
#define __OCEAN_HLSLI__

#include "ocean_functions.hlsli"

struct VS_IN
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD;
    float4 color    : COLOR;
};

struct VS_INSTANCE_IN
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD;
    float4 color : COLOR;

    float4 world0 : INSTANCE_WORLD0;
    float4 world1 : INSTANCE_WORLD1;
    float4 world2 : INSTANCE_WORLD2;
    float4 world3 : INSTANCE_WORLD3;

    uint lod_mode : INSTANCE_LOD;
};

struct VS_OUT
{
    float4 position : SV_POSITION;
    float3 world_position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;

    float4 lod_scales : TEXCOORD1;

    nointerpolation uint lod_mode : TEXCOORD2;
};

#endif // __OCEAN_HLSLI__

#ifndef __SKY_BOX_HLSLI__
#define __SKY_BOX_HLSLI__

struct VS_IN
{
    float4 position       : POSITION;
    float4 color          : COLOR;
    float4 texcoord       : TEXCOORD;
};

struct VS_OUT
{
    float4 position       : SV_POSITION;
    float4 color          : COLOR;
    float4 world_position : WORLD_POSITION;
    float2 texcoord       : TEXCOORD;
};

#endif // __SKY_BOX_HLSLI__

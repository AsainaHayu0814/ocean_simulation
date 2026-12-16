#ifndef __CASCADED_SHADOW_HLSLI__
#define __CASCADED_SHADOW_HLSLI__

struct VS_OUT_CSM
{
    float4 position  : SV_POSITION;
    float2 texcoord  : TEXCOORD0;
    uint instance_id : INSTANCEID;
};
struct GS_OUT_CSM
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    uint render_target_array_index : SV_RENDERTARGETARRAYINDEX;
};

#endif // __CASCADED_SHADOW_HLSLI__

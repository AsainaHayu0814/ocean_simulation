#ifndef __SCENE_COMMON_HLSLI__
#define __SCENE_COMMON_HLSLI__

cbuffer SCENE_CONSTANT_BUFFER : register(b0)
{
    float4 camera_position;
    float4 camera_param;

    row_major float4x4 view;
    row_major float4x4 projection;
    row_major float4x4 view_projection;

    row_major float4x4 inv_view;
    row_major float4x4 inv_projection;
    row_major float4x4 inv_view_projection;

    float4 z_buffer_parameteres;

    float2 screen_size;

    float delta_time;
    float total_time;
};
#endif // __SCENE_COMMON_HLSLI__

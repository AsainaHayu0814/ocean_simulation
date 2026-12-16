#ifndef __UTILITY_HLSLI__
#define __UTILITY_HLSLI__

#define POINT               0
#define LINEAR              1
#define ANISOTROPIC         2

#define LINEAR_BORDER_BLACK 3
#define LINEAR_BORDER_WHITE 4
#define LINEAR_CLAMP        5
#define LINEAR_WRAP         6
#define LINEAR_MIRROR       7

#define POINT_CLAMP         8
#define POINT_WRAP          9
#define POINT_MIRROR        10

#define MIN_MAG_LINEAR_MIP_POINT 11
#define MIN_MAG_POINT_MIP_LINEAR 12

SamplerState sampler_states[13] : register(s0);
SamplerComparisonState comparison_sampler_state : register(s13);

#define PI      3.14159265359f
#define TWO_PI  6.28318530718f
#define HALF_PI 1.57079632679f
#define GRAVITY 9.81f

// 非線形深度から線形深度へ変換
float ConvertProjectionDepthToLinearDepth(float depth, float4 z_buffer_parameteres)
{
    return 1.0f / (z_buffer_parameteres.x * depth + z_buffer_parameteres.y);
}

// 線形深度から非線形深度へ変換
float ConvertLinearDepthToProjectionDepth(float depth, float4 z_buffer_parameteres)
{
    return (1.0f / depth - z_buffer_parameteres.y) / z_buffer_parameteres.x;
}

#endif // __UTILITY_HLSLI__

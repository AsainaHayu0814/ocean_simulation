#ifndef __RIPPLE_COMMON__HLSLI__
#define __RIPPLE_COMMON__HLSLI__

cbuffer RIPPLE_CONSTANT_BUFFER : register(b7)
{
    float2 ripple_center;

    float ripple_area;
    float ripple_wave_speed;
    float ripple_damping;
    float ripple_radius;

    float ripple_strength;

    uint ripple_source_count;
    int offset_x;
    int offset_y;

    float pad7__;
};

#endif // !__RIPPLE_COMMON__HLSLI__

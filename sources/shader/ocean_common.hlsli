#ifndef __OCEAN_COMMON_HLSLI__
#define __OCEAN_COMMON_HLSLI__

cbuffer OCEAN_OBJECT_CONSTANT_BUFFER : register(b3)
{
    row_major float4x4 ocean_world;

    int lod_mode;
    int is_debug;
    float2 padding;
}

cbuffer OCEAN_WAVE_CONSTANT_BUFFER : register(b4)
{
    //==============================================================
    // 海面の基本色
    //==============================================================

    float4 sea_color;
    float4 absorption_color;
    float4 foam_color;

    //==============================================================
    // 水面表現
    //==============================================================

    float water_refraction_strength;
    float water_depth_fade_strength;
    float sea_depth;
    float lambda;

    // SSS
    float4 sss_color;
    float sss_base;
    float sss_strength;
    float sss_scale;
    float water_pad1__;

    //==============================================================
    // 泡
    //==============================================================

    float foam_bias;
    float foam_scale;
    float foam_fade;
    float foam_pad__;

    // 岸泡
    float2 shore_foam_depth_range; // x: 発生開始水深, y: 発生終了水深
    float2 shore_foam_fade_range; // x: フェード開始距離, y: フェード終了距離

    float shore_foam_noise_scale;
    float shore_foam_large_noise_scale;
    float2 shore_foam_scroll_speed; // x: 大きなノイズ, y: 小さなノイズ

    //==============================================================
    // カスケード・LOD
    //==============================================================

    float lod_scale;
    int cascade_index;
    int2 lod_pad__;

    int3 length_scale;
    float cutoff_high;

    float cutoff_low;

    //==============================================================
    // FFT制御
    //==============================================================

    uint fft_size;
    uint fft_stage;
    uint ping_pong;
    float fft_pad__;

    //==============================================================
    // 表示切り替え
    //==============================================================

    float enable_refraction;
    float enable_sss;
    float enable_foam;    
};
#endif // !__OCEAN_COMMON_HLSLI__

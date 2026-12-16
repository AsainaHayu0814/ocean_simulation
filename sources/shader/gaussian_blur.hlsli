#ifndef GAUSSIAN_BLUR_HLSLI
#define GAUSSIAN_BLUR_HLSLI

#include "fullscreen_quad.hlsli"

#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2
#define LINEAR_BORDER_BLACK 3
#define LINEAR_BORDER_WHITE 4
SamplerState sampler_states[5] : register(s0);

Texture2D hdr_color_buffer_texture : register(t0);

// 5-tap (線形サンプリング利用) ガウシアンブラー。
// direction: (1,0) で水平、(0,1) で垂直。
// 参考: http://rastergrid.com/blog/2010/09/efficient-gaussian-blur-with-linear-sampling/
float4 GaussianBlur(float2 texcoord, float2 direction)
{
    uint mip_level = 0, width, height, number_of_levels;
    hdr_color_buffer_texture.GetDimensions(mip_level, width, height, number_of_levels);
    const float2 texel_size = float2(width, height);

    const float offset[3] = { 0.0, 1.3846153846, 3.2307692308 };
    const float weight[3] = { 0.2270270270, 0.3162162162, 0.0702702703 };

    float4 sampled_color = hdr_color_buffer_texture.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord) * weight[0];
    for (int i = 1; i < 3; i++)
    {
        const float2 delta = offset[i] * direction / texel_size;
        sampled_color += hdr_color_buffer_texture.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + delta) * weight[i];
        sampled_color += hdr_color_buffer_texture.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord - delta) * weight[i];
    }
    return sampled_color;
}

#endif

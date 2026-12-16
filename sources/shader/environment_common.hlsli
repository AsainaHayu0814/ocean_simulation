#ifndef __ENVIRONMENT_HLSL__
#define __ENVIRONMENT_HLSL__

cbuffer ENVIRONMENT_CONSTANT_BUFFER : register(b6)
{
    float4 sky_sunset_tint_and_unused; // xyz: 太陽側の地平線付近に乗算する色
    float4 sky_twilight_tint_and_width; // xyz: 薄明時の空全体の色味, w: 薄明とみなす太陽高度(sin)の幅
    float4 sky_overcast_color_and_darken; // xyz: 曇天の基本色(昼),     w: 雨のとき最大でどこまで暗くするか (1.0=暗くしない)
    float4 sky_overcast_dusk_and_turbid; // xyz: 曇天の基本色(夕方),   w: 雨のときturbidityを何倍にするか

    // 太陽
    float3 sun_direction; // 太陽方向
    float sun_intensity; // 太陽光強度

    // 月
    float3 moon_direction; // 月方向
    float moon_intensity; // 月光強度

    // xyz : 色
    // w   : 予備
    float4 sun_color;
    float4 moon_color;

    // 時間・天候
    float time_of_day; // 時刻(0～24)
    float weather_blend; // 天候補間係数
    float cloud_coverage_scale; // 雲量
    float cloud_density; // 雲密度

    // 天候
    float rain_cloud_absorption_scale; // 雨量
    float fog_amount; // 霧量
    float2 wind_direction; // 風向

    // 風
    float wind_speed; // 風速
    float wind_gust_factor; // 突風係数

    float ibl_diffuse_intensity;
    float ibl_specular_intensity;

    float wind_time; // 植生の揺れ用の時間 (風が強いほど速く進む)
    float3 wind_padding;
};

float3 GetSunLightDirection()
{
    return normalize(-sun_direction);
}

float3 GetMoonLightDirection()
{
    return normalize(-moon_direction);
}

float3 GetSunLightColor()
{
    return sun_color.xyz * sun_intensity;
}

float3 GetMoonLightColor()
{
    return moon_color.xyz * moon_intensity;
}

bool IsDayTime()
{
    return sun_direction.y < 0.0f;
}

float3 GetMainLightDirection()
{
    return IsDayTime() ? GetSunLightDirection() : GetMoonLightDirection();
}

float3 GetMainLightColor()
{
    return IsDayTime() ? GetSunLightColor() : GetMoonLightColor();
}

float GetSunLightIntensity()
{
    return sun_intensity;
}

float GetMoonLightIntensity()
{
    return moon_intensity;
}

float GetMainLightIntensity()
{
    return IsDayTime() ? GetSunLightIntensity() : GetMoonLightIntensity();
}

#endif

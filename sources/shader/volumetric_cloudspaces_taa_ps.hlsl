#include "fullscreen_quad.hlsli"
#include "utility.hlsli"
#include "temporal_common.hlsli"

Texture2D<float4> current_cloud_color : register(t0);
Texture2D<float4> current_cloud_position : register(t1);

Texture2D<float4> history_cloud_color : register(t2);
Texture2D<float4> history_cloud_position : register(t3);

float4 main(VS_OUT pin) : SV_TARGET
{
    float3 world_pos = current_cloud_position.Sample(sampler_states[LINEAR_CLAMP], pin.texcoord).xyz;

    float4 current = current_cloud_color.Sample(sampler_states[LINEAR_CLAMP], pin.texcoord);

    // 雲がないピクセル (位置が 0)
    if (dot(world_pos, world_pos) < 0.0001f)
    {
        return current;
    }

    // 前フレームの画面へ投影 (カメラの後ろ・画面外なら今フレームのみ)
    float2 previous_uv;
    if (!TemporalReprojectUV(world_pos, previous_uv))
    {
        return current;
    }

    float4 history = history_cloud_color.Sample(sampler_states[LINEAR_CLAMP], previous_uv);
    float3 history_pos = history_cloud_position.Sample(sampler_states[LINEAR_CLAMP], previous_uv).xyz;

    bool history_ok = true;

    // 履歴に雲がなかった
    if (dot(history_pos, history_pos) < 0.0001f)
    {
        history_ok = false;
    }

    // 履歴がマスク領域(アルファ<1)にかかっていたら捨てる
    if (history.a < 0.999f)
    {
        history_ok = false;
    }

    // 位置が大きくズレた
    if (!TemporalIsPositionConsistent(world_pos, history_pos))
    {
        history_ok = false;
    }

    float3 min_color = current.rgb * 0.75f;
    float3 max_color = current.rgb * 1.25f;

    history.rgb = clamp(history.rgb, min_color, max_color);
    history.a = current.a; // アルファは履歴で薄めない

    return lerp(history, current, TemporalBlendWeight(history_ok));
}

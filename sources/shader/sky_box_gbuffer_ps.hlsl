#include "sky_box.hlsli"

#include "scene_common.hlsli"

#include "utility.hlsli"
#include "gbuffer.hlsli"

Texture2D texture0 : register(t0);

float4 SampleSkybox(Texture2D tex, SamplerState samp, float3 direction)
{
    float latitude = (1.0f / (2.0f * PI)) * atan2(direction.z, direction.x) + 0.5f;
    float longitude = (1.0f / PI) * atan2(direction.y, length(direction.xz)) + 0.5f;
    return tex.SampleLevel(samp, float2(1.0f - saturate(latitude), 1.0f - saturate(longitude)), 0);
}

PS_GBUFFER_OUT main(VS_OUT pin)
{
    // 視線ベクトル
    float3 E = normalize(pin.world_position.xyz - camera_position.xyz);

    //  スカイボックスから色を取得する
    float3 base_color = SampleSkybox(texture0, sampler_states[POINT], E);

    //  環境光の色を適応しておく

    //  GBufferDataに出力情報をまとめる
    GBUFFER_DATA data = (GBUFFER_DATA) 0;
    data.emissive_color =base_color.rgb * pin.color.rgb; //  空は自己発光扱い
    data.world_position = pin.world_position.xyz; //  一応ワールド座標を入れておく
    data.world_normal= -E; //  一応法線は視線方向としておく

    return EncodeGBuffer(data, view_projection, z_buffer_parameteres);
}

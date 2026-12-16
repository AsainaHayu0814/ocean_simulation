#include "fullscreen_quad.hlsli"

#include "ocean_gbuffer.hlsli"
#include "ocean_caustics_functions.hlsli"

Texture2D<float4> gbuffer_scene_color : register(t0);
Texture2D<float4> gbuffer_scene_normal : register(t1);
Texture2D<float> gbuffer_scene_depth : register(t2);
Texture2D<float4> gbuffer_ocean_normal : register(t3);
Texture2D<float4> gbuffer_ocean_data : register(t4);
Texture2D<float> gbuffer_ocean_depth : register(t5);

float4 main(VS_OUT pin) : SV_TARGET
{
    float scene_linear_depth = DecodeLinearDepth(
        gbuffer_scene_depth,
        sampler_states[POINT],
        pin.texcoord);

    // シーン GBuffer の深度は 0 でクリアされる。0(未描画) と far 付近(空)は対象外。
    // ※この判定より前に DecodeWorldPosition すると 1/0 で inf/NaN になる。
    bool has_scene = scene_linear_depth > 0.0f && scene_linear_depth < camera_param.y - 1.0f;
    if (!has_scene)
        return float4(0.0f, 0.0f, 0.0f, 1.0f);

    float3 scene_world_position = DecodeWorldPosition(
        pin.texcoord,
        scene_linear_depth,
        inv_view_projection,
        z_buffer_parameteres);

    // その位置の真上の海面より下にある場合だけコースティクスを計算
    // (画面上の同じピクセルに映る海面とは比較しない)
    float3 caustics = 0.0f;

    if (IsBelowSurface(scene_world_position))   // ← 末尾に ; を付けない
    {
        caustics = EvaluateCaustics(scene_world_position, caustics_color, intensity);
    }

    return float4(caustics, 1.0f);
}

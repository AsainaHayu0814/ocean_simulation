#include "sky_box.hlsli"

#include "scene_common.hlsli"

VS_OUT main(VS_IN vin)
{
    VS_OUT vout;
    vin.position.z = 1.0f;
    vout.position = float4(vin.position.xyz, 1.0f);
    vout.color = vin.color;

    //  NDC座標からワールド座標へ変換
    vout.world_position = mul(float4(vin.position.xyz, 1.0f), inv_view_projection);
    vout.world_position /= vout.world_position.w;

    vout.texcoord = vin.texcoord;

    return vout;
}

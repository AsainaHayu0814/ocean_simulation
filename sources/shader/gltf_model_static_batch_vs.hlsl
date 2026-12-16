#include "utility.hlsli"

#include "primitive_common.hlsli"

#include "gltf_model_static_batch.hlsli"
#include "gltf_model_common.hlsli"

#include "foliage_wind.hlsli"
#include "material.hlsli"

StructuredBuffer<MaterialConstants> materials : register(t0);

VS_OUT main(VS_IN vin)
{
    VS_OUT vout;

    MaterialConstants m = materials[material];

    float3 world_normal = normalize(mul(vin.normal.xyz, (float3x3) world));

    // 先にワールド空間へ変換してから風オフセットを加える。
    // (オフセットは風向・法線などワールド空間の量で計算しているため、
    //  ローカル空間に足すと回転/スケールのあるオブジェクトで向きや量がずれる)
    float4 world_position = mul(vin.position, world);
    world_position.xyz += CalculateFoliageOffset(
        world_position.xyz, world[3].xyz, vin.color, world_normal, wind_type);

    float4 view_position = ApplyFoliageExpansion(world_position, world_normal, vin.texcoord);

    vout.position = mul(view_position, projection);
    vout.world_position = world_position;

    vin.normal.w = 0;
    vout.world_normal = normalize(mul(vin.normal, world));

    float sigma = vin.tangent.w;
    vin.tangent.w = 0;
    vout.world_tangent = normalize(mul(vin.tangent, world));
    vout.world_tangent.w = sigma;

    vout.texcoord = vin.texcoord;
    vout.color = vin.color;

    return vout;
}

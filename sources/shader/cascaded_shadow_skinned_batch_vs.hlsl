#include "utility.hlsli"
#include "primitive_common.hlsli"
#include "gltf_model_skinned_batch.hlsli"
#include "gltf_model_common.hlsli"
#include "foliage_wind.hlsli"
#include "material.hlsli"

StructuredBuffer<MaterialConstants> materials : register(t0);

struct VS_OUT_CSM
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    nointerpolation uint instance_id : INSTANCEID;
};

VS_OUT_CSM main(VS_IN vin, uint instance_id : SV_InstanceID)
{
    VS_OUT_CSM vout = (VS_OUT_CSM) 0;

    MaterialConstants m = materials[material];

    float4 local_position = vin.position;
    float3 local_normal = vin.normal.xyz;

    if (skin != 0)
    {
        float sum = dot(vin.weights, float4(1, 1, 1, 1));

        if (sum > 1e-4f)
        {
            float4 w = vin.weights / sum;
            float4 p = float4(local_position.xyz, 1.0f);

            local_position =
                mul(p, joint_matrices[vin.joints.x].joint_matrix) * w.x +
                mul(p, joint_matrices[vin.joints.y].joint_matrix) * w.y +
                mul(p, joint_matrices[vin.joints.z].joint_matrix) * w.z +
                mul(p, joint_matrices[vin.joints.w].joint_matrix) * w.w;
        }
    }

    float4 world_position = mul(local_position, world);
    float3 world_normal = normalize(mul(local_normal, (float3x3) world));

    world_position.xyz += CalculateFoliageOffset(
        world_position.xyz, world[3].xyz, vin.color, world_normal, wind_type);

    // GSでライト空間へ変換する構成なら、ここではワールド座標を渡す。
    vout.position = world_position;
    vout.texcoord = vin.texcoord;
    vout.instance_id = instance_id;

    return vout;
}

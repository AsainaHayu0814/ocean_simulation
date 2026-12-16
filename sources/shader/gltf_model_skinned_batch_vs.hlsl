#include "utility.hlsli"
#include "primitive_common.hlsli"

#include "gltf_model_skinned_batch.hlsli"
#include "gltf_model_common.hlsli"

#include "foliage_wind.hlsli"
#include "material.hlsli"

StructuredBuffer<MaterialConstants> materials : register(t0);

VS_OUT main(VS_IN vin)
{
    VS_OUT vout = (VS_OUT) 0;

    // 頂点に対応するマテリアル情報を取得する
    MaterialConstants m = materials[material];

    float4 local_position = vin.position;
    float3 local_normal = vin.normal.xyz;
    float3 local_tangent = vin.tangent.xyz;

    // Skinning
    // ボーンのウェイトに応じて頂点を変形し、アニメーション後の位置・法線・接線を求める
    if (skin != 0)
    {
        float sum = dot(vin.weights, float4(1.0f, 1.0f, 1.0f, 1.0f));

        if (sum > 1e-4f)
        {
            // ウェイトの合計を1に正規化する
            float4 weights = vin.weights / sum;

            float4 position = float4(local_position.xyz, 1.0f);
            float4 normal = float4(local_normal, 0.0f);
            float4 tangent = float4(local_tangent, 0.0f);

            // 影響する4つのボーンの変換結果をウェイトで合成する
            float4 skinned_position =
                mul(position, joint_matrices[vin.joints.x].joint_matrix) * weights.x +
                mul(position, joint_matrices[vin.joints.y].joint_matrix) * weights.y +
                mul(position, joint_matrices[vin.joints.z].joint_matrix) * weights.z +
                mul(position, joint_matrices[vin.joints.w].joint_matrix) * weights.w;

            float3 skinned_normal =
                mul(normal, joint_matrices[vin.joints.x].joint_matrix).xyz * weights.x +
                mul(normal, joint_matrices[vin.joints.y].joint_matrix).xyz * weights.y +
                mul(normal, joint_matrices[vin.joints.z].joint_matrix).xyz * weights.z +
                mul(normal, joint_matrices[vin.joints.w].joint_matrix).xyz * weights.w;

            float3 skinned_tangent =
                mul(tangent, joint_matrices[vin.joints.x].joint_matrix).xyz * weights.x +
                mul(tangent, joint_matrices[vin.joints.y].joint_matrix).xyz * weights.y +
                mul(tangent, joint_matrices[vin.joints.z].joint_matrix).xyz * weights.z +
                mul(tangent, joint_matrices[vin.joints.w].joint_matrix).xyz * weights.w;

            // スキニング結果を以降のワールド変換に使用する
            local_position = skinned_position;
            local_normal = normalize(skinned_normal);
            local_tangent = normalize(skinned_tangent);
        }
    }

    // Object -> World
    // ローカル空間の頂点・法線をワールド空間へ変換する
    float3 world_normal = normalize(mul(local_normal, (float3x3) world));
    float4 world_position = mul(local_position, world);

    // Foliage wind
    // 頂点カラーに設定されたウェイトや位相を使い、風による葉・枝の揺れを適用する
    world_position.xyz += CalculateFoliageOffset(world_position.xyz, world[3].xyz, vin.color, world_normal, wind_type);

    // Foliage expansion
    // 法線やテクスチャ座標を使って葉の板ポリゴンがどこから見てもボリュームの出るようにする
    float4 view_position = ApplyFoliageExpansion(world_position, world_normal, vin.texcoord);

    // 投影変換を行い、ラスタライズ用の座標と後続シェーダーに渡す情報を出力する
    vout.position = mul(view_position, projection);
    vout.world_position = world_position;

    vout.world_normal = float4(world_normal, 0.0f);

    float3 world_tangent = normalize(mul(local_tangent, (float3x3) world));

    vout.world_tangent = float4(world_tangent, vin.tangent.w);
    vout.texcoord = vin.texcoord;

    return vout;
}
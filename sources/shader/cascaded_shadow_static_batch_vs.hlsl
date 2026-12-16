#include "cascaded_shadow.hlsli"

#include "primitive_common.hlsli"
#include "shadow_common.hlsli"

#include "gltf_model_static_batch.hlsli"
#include "foliage_wind.hlsli"

struct CascadedShadowmaps
{
    row_major float4x4 cascaded_matrices[4];
    float4 cascaded_plane_distances;
};

VS_OUT_CSM main(VS_IN vin, uint instance_id : SV_INSTANCEID)
{
    CascadedShadowmaps csm_data;

    for (int i = 0; i < 4; ++i)
        csm_data.cascaded_matrices[i] = cascaded_matrices[i];

    csm_data.cascaded_plane_distances = cascaded_plane_distances;

    VS_OUT_CSM vout;

    // World position only: the GS applies cascaded_matrices[instance_id].
    // (Applying it here too would transform twice. Same as the skinned VS.)
    vin.position.w = 1;
    float4 world_position = mul(vin.position, world);

    // 描画パスと同じ風オフセットを加え、影も一緒に揺らす
    float3 world_normal = normalize(mul(vin.normal.xyz, (float3x3) world));
    world_position.xyz += CalculateFoliageOffset(
        world_position.xyz, world[3].xyz, vin.color, world_normal, wind_type);

    vout.position = world_position;
    vout.texcoord = vin.texcoord;
    vout.instance_id = instance_id;

    return vout;
}

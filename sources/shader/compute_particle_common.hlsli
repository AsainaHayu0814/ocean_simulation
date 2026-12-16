#ifndef __COMPUTE_PARTICLE_COMMON_HLSLI__
#define __COMPUTE_PARTICLE_COMMON_HLSLI__

cbuffer COMPUTE_PARTICLE_COMMON_CONSTANT_BUFFER : register(b9)
{
    uint2 texture_split_count;
    uint system_num_particles;
    uint total_emit_count; // 生成予定のパーティクル数
};

//  パーティクルスレッド数
static const int NUM_PARTICLE_THREAD = 1024;

//  生成パーティクル構造体
struct EmitParticleData
{
    float4 parameter; // x : パーティクル処理タイプ, y : 生存時間, zw : 空き

    float4 position; // 生成座標
    float4 rotation; // 拡縮情報
    float4 scale; // 回転情報

    float4 velocity; // 初速
    float4 acceleration; // 加速度

    float4 color; // 色情報
};

//  パーティクル構造体
struct ParticleData
{
    float4 parameter; // x : パーティクル処理タイプ, y : 生存時間, z : 生存フラグ, w : 空き

    float4 position; // 生成座標
    float4 rotation; // 回転情報
    float4 scale; // 拡縮情報

    float4 velocity; // 初速
    float4 acceleration; // 加速度
    float4 texcoord; //  UV座標
    float4 color; // 色情報
};

struct ParticleHeader
{
    uint alive;
    uint particle_index;
    float depth;
    uint dummy;
};

//  indirect_data_bufferへのアクセス用バイトオフセット
static const uint IndirectArgumentsNumCurrentParticle = 0;
static const uint IndirectArgumentsNumPreviousParticle = 4;
static const uint IndirectArgumentsNumDeadParticle = 8;
static const uint IndirectArgumentsEmitParticleDispatchIndirect = 12;

// DrawInstanced用DrawIndirect用構造体
struct draw_indirect
{
    uint vertex_count_per_instance;
    uint instance_count;
    uint start_vertex_location;
    uint start_instance_location;
};
static const uint IndirectArgumentsUpdateParticleDispatchIndirect = 24;
static const uint IndirectArgumentsNumEmitParticleIndex = 36;
static const uint IndirectArgumentsDrawIndirect = 40;

//=========================================================================================
//  頂点シェーダーからジオメトリシェーダーに転送する情報
struct GS_IN
{
    uint vertex_id : VERTEX_ID;
};

//  ジオメトリシェーダーからピクセルシェーダーに転送する情報
struct PS_IN
{
    float4 position : SV_POSITION;
    float4 color : COLOR;
    float2 texcoord : TEXCOORD;
};

#endif // __COMPUTE_PARTICLE_COMMON_HLSLI__

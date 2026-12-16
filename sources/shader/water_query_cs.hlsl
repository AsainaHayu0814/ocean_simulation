#include "ocean_functions.hlsli"
#include "utility.hlsli"

// 指定した矩形の四隅の「波で動いた後の水面位置」を求めるCS ---------------------
// ボートなどの物体は、自分の四隅の位置で水面の高さを知ることで、
// 波に合わせた浮力や傾きを計算できる。
// 水面の位置はGPU上のFFT結果(displacement)にしかないため、
// CPUに大きなテクスチャを読み戻さず、必要な点だけをここで計算して結果を返す。
// 1スレッドにつき1つのクエリを処理する。
// -------------------------------------------------------------------------

// CPU側から渡される問い合わせ(矩形の中心と大きさ)
struct WaterQueryGPU
{
    float2 center;
    float half_length;
    float half_width;
};

struct WaterQueryResult
{
    float4 front_left;
    float4 front_right;
    float4 back_left;
    float4 back_right;
};

cbuffer WaterQueryCB : register(b5)
{
    uint query_count;
    float3 pad5__;
};

StructuredBuffer<WaterQueryGPU> queries : register(t0);
RWStructuredBuffer<WaterQueryResult> results : register(u0);

// 水面の変位を取得するための関数
// 一番小さい周波数の変位のみを取得することで、水面の変位を簡易的に表現する
float3 SampleQueryDisplacement(float2 world)
{
    float2 uv0 = world / length_scale[0];
    float3 d0 = displacement_c0.SampleLevel(sampler_states[LINEAR], uv0, 0);
    return d0;
}

// 変位後のワールド座標を取得するための関数
// 返り値: ワールド座標 (x, y, z, w)
float4 GetWorldPosition(float2 world)
{
    float3 displacement = SampleQueryDisplacement(world);
    
    // x, z は変位を加算し、y は水面の高さを返す
    return float4(world.x + displacement.x, ocean_world._42 + displacement.y, world.y + displacement.z, 1.0f);
}

[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint index = id.x;

    // クエリの数を超えた場合は処理を終了
    if (index >= query_count)
        return;

    // クエリを取得
    WaterQueryGPU q = queries[index];

    float2 size = float2(q.half_width, q.half_length);
    
    // クエリの4つの角のワールド座標を計算
    float2 fl = q.center + float2(-size.x, size.y);
    float2 fr = q.center + float2(size.x, size.y);
    float2 bl = q.center + float2(-size.x, -size.y);
    float2 br = q.center + float2(size.x, -size.y);

    WaterQueryResult result;    

    // 波の変位を考慮したワールド座標を取得
    result.front_left = GetWorldPosition(fl);
    result.front_right = GetWorldPosition(fr);
    result.back_left = GetWorldPosition(bl);
    result.back_right = GetWorldPosition(br);

    results[index] = result;
}

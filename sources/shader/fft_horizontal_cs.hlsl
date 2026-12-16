#include "ocean_functions.hlsli"

// バタフライ演算用の事前計算データ
Texture2D<float4> precompute_data : register(t0);

// 計算結果を交互に読み書きするバッファ
RWTexture2D<float2> buffer0 : register(u0);
RWTexture2D<float2> buffer1 : register(u1);

// 複素数の掛け算
// (a + bi) * (c + di) = (ac - bd) + (ad + bc)i
float2 ComplexMult(float2 a, float2 b)
{
    return float2(a.r * b.r - a.g * b.g, a.r * b.g + a.g * b.r);
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    // FFTの段階と処理位置に対応する事前計算データを取得 ------------------
    // data.rg : バタフライ演算に使用する複素数の回転係数
    // data.ba : 参照する2つの入力位置
    // ----------------------------------------------------------------
    float4 data = precompute_data[uint2(fft_stage, id.x)];

    // バタフライ演算で使用する2つの入力位置を取得
    uint2 input = (uint2) data.ba;

    // 読み込み元と書き込み先を切り替えて計算
    if (ping_pong)
    {
        // buffer0から2つの複素数を読み込む ------------------------------
        // 片方に回転係数を掛け、もう片方と加算してbuffer1に保存
        // A + W * B
        // -------------------------------------------------------------
        buffer1[id.xy] = buffer0[uint2(input.x, id.y)]
            + ComplexMult(float2(data.r, -data.g), buffer0[uint2(input.y, id.y)]);
    }
    else
    {
        // buffer1から2つの複素数を読み込む ------------------------------
        // 片方に回転係数を掛け、もう片方と加算してbuffer0に保存
        // A + W * B
        // -------------------------------------------------------------
        buffer0[id.xy] = buffer1[uint2(input.x, id.y)]
            + ComplexMult(float2(data.r, -data.g), buffer1[uint2(input.y, id.y)]);
    }
}
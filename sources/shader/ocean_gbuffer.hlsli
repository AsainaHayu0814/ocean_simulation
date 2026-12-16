#ifndef __OCEAN_GBUFFER_HLSLI__
#define __OCEAN_GBUFFER_HLSLI__

#include "utility.hlsli"
#include "gbuffer_functions.hlsli"

// ------------------------------------------------------------
// GBuffer Structures
// ------------------------------------------------------------

// ピクセルシェーダーから出力するOcean GBufferの各レンダーターゲット
struct PS_OCEAN_GBUFFER_OUT
{
    float4 normal : SV_TARGET0;
    float4 fft_data : SV_TARGET1;
    float depth : SV_TARGET2;
};

// エンコード・デコード間で受け渡す水面情報
struct OCEAN_GBUFFER_DATA
{
    float3 world_normal; // ワールド法線
    float3 world_position; // ワールド座標

    int lod_mode;

    float turbulence;
    float curvature;
    float foam_mask;
    float crest_mask;

    float linear_depth; // 線形深度(Decode時のみ)
};

// GBufferテクスチャとサンプリングに使用するSamplerStateをまとめた構造体
struct PS_OCEAN_GBUFFER_TEXTURES
{
    Texture2D<float4> normal;
    Texture2D<float4> fft_data;
    Texture2D<float> depth;
    SamplerState state;
};

// ------------------------------------------------------------
// Utility
// ------------------------------------------------------------

// 現在と前フレームのクリップ座標をUV空間へ変換し、画面上の移動量を求める
float2 CalculateUVspaceVelocity(float4 current_clip_position, float4 previous_clip_position)
{
    current_clip_position /= current_clip_position.w;
    previous_clip_position /= previous_clip_position.w;
    current_clip_position.xy = current_clip_position.xy * float2(0.5f, -0.5f) + 0.5f;
    previous_clip_position.xy = previous_clip_position.xy * float2(0.5f, -0.5f) + 0.5f;
    return (current_clip_position.xy - previous_clip_position.xy);
}

// NormalテクスチャのアルファチャンネルからLODモードを取得する
int DecodeLodMode(Texture2D<float4> lod_texture, SamplerState state, float2 uv)
{
    return (int) round(lod_texture.SampleLevel(state, uv, 0).a);
}

// ------------------------------------------------------------
// Encode
// ------------------------------------------------------------

// 水面情報を各GBufferのチャンネルに格納し、後続の描画パスで利用できる形式に変換する
PS_OCEAN_GBUFFER_OUT EncodeOceanGBuffer(in OCEAN_GBUFFER_DATA data, matrix view_projection, float4 z_buffer_parameteres)
{
    PS_OCEAN_GBUFFER_OUT ret = (PS_OCEAN_GBUFFER_OUT) 0;

    // 法線とLODモードをNormalターゲットに格納する
    ret.normal.rgb = data.world_normal;
    ret.normal.a = data.lod_mode;

    // FFT由来の水面情報を各チャンネルに格納する
    ret.fft_data.r = data.turbulence;
    ret.fft_data.g = data.curvature;
    ret.fft_data.b = data.foam_mask;
    ret.fft_data.a = data.crest_mask;

    // ワールド座標を投影空間へ変換し、線形深度に変換してDepthターゲットに格納する
    float4 position = mul(float4(data.world_position, 1.0f), view_projection);
    ret.depth = ConvertProjectionDepthToLinearDepth(position.z / position.w, z_buffer_parameteres);

    return ret;
};

// ------------------------------------------------------------
// Decode
// ------------------------------------------------------------

// GBufferから水面情報を読み戻し、ワールド空間で扱えるOCEAN_GBUFFER_DATAに復元する
OCEAN_GBUFFER_DATA DecodeOceanGBuffer(PS_OCEAN_GBUFFER_TEXTURES textures, float2 uv, matrix inverse_view_projection_transform, float4 z_buffer_parameteres)
{
    // 各GBufferから法線・FFT情報・線形深度をサンプリングする
    float3 normal = DecodeWorldNormal(textures.normal, textures.state, uv);
    float4 parameter = textures.fft_data.SampleLevel(textures.state, uv, 0);
    float linear_depth = DecodeLinearDepth(textures.depth, textures.state, uv);

    OCEAN_GBUFFER_DATA ret = (OCEAN_GBUFFER_DATA) 0;

    // Normalターゲットから法線とLODモードを復元する
    ret.world_normal = DecodeWorldNormal(textures.normal, textures.state, uv);
    ret.lod_mode = DecodeLodMode(textures.normal, textures.state, uv);

    // FFTターゲットから水面の各種マスク情報を復元する
    ret.turbulence = parameter.r;
    ret.curvature = parameter.g;
    ret.foam_mask = parameter.b;
    ret.crest_mask = parameter.a;

    // 線形深度と逆投影変換を使ってワールド座標を復元する
    ret.linear_depth = linear_depth;
    ret.world_position = DecodeWorldPosition(uv, linear_depth, inverse_view_projection_transform, z_buffer_parameteres);

    return ret;
}

#endif  //  __OCEAN_GBUFFER_HLSLI__
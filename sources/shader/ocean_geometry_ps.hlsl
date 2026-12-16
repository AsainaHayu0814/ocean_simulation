#include "ocean.hlsli"

#include "ocean_gbuffer.hlsli"
#include "ocean_functions.hlsli"
#include "ripple_common.hlsli"

Texture2D<float2> ripple_derivatives_tex : register(t19);

PS_OCEAN_GBUFFER_OUT main(VS_OUT pin)
{
    // ワールド座標とLOD情報から、FFT波形をサンプリングするための情報を構築する
    OCEAN_SAMPLE_DATA ocean = BuildOceanSampleData(pin.world_position, pin.lod_scales, pin.lod_mode);

    // Normal
    // FFTによる水面の微分値を取得する
    float4 derivatives = SampleDerivatives(ocean);

    // Rippleの計算領域に対するUVを求め、領域内であればRippleの微分値を取得する
    float2 uv = (pin.world_position.xz - ripple_center) / ripple_area + 0.5f;

    float2 ripple = 0;

    if (all(uv >= 0.0f) && all(uv <= 1.0f))
    {
        ripple = ripple_derivatives_tex.SampleLevel(sampler_states[LINEAR], uv, 0);
    }

    // FFTの微分値にRippleの微分値を加算し、両方の波による水面の傾きを合成する
    derivatives.xy += ripple;

    // 微分値から水面の傾きを求め、ワールド空間の法線を再構築する
    float2 slope = float2(
        derivatives.x / (1.0f + derivatives.z),
        derivatives.y / (1.0f + derivatives.w));

    float3 N = normalize(float3(-slope.x, 1.0f, -slope.y));

    // FFT Data
    // FFTシミュレーションから、水面表現に使用する各種マスク情報を取得する
    float turbulence = saturate(SampleTurbulence(ocean));
    float curvature = saturate(SampleCurvature(ocean));
    float foam = SampleFoamMask(ocean);
    float crest = saturate(pin.lod_scales.w);

    // ------------------------------------------------
    // Output
    // ------------------------------------------------

    // 後続のライティングやポストエフェクトで使用する水面情報をGBuffer用データにまとめる
    OCEAN_GBUFFER_DATA data;

    data.world_position = pin.world_position;
    data.world_normal = N;

    data.lod_mode = ocean.lod_mode;
    data.turbulence = turbulence;
    data.curvature = curvature;
    data.foam_mask = foam;
    data.crest_mask = crest;

    // GBufferの各レンダーターゲット形式にエンコードして出力する
    return EncodeOceanGBuffer(data, view_projection, z_buffer_parameteres);
};
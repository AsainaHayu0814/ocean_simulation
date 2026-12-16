#ifndef __OCEAN_FUNCTIOINS_HLSLI__
#define __OCEAN_FUNCTIOINS_HLSLI__

#include "scene_common.hlsli"
#include "ocean_common.hlsli"
#include "utility.hlsli"
#include "bidirectional_reflectance_distribution_function.hlsli"
#include "atmosphere_common.hlsli"
#include "ssr_upsample.hlsli"

Texture2D<float3> displacement_c0 : register(t10);
Texture2D<float3> displacement_c1 : register(t11);
Texture2D<float3> displacement_c2 : register(t12);
Texture2D<float4> derivatives_c0 : register(t13);
Texture2D<float4> derivatives_c1 : register(t14);
Texture2D<float4> derivatives_c2 : register(t15);
Texture2D turbulence_c0 : register(t16);
Texture2D turbulence_c1 : register(t17);
Texture2D turbulence_c2 : register(t18);

// カスケードごとのUVとLODウェイトを保持し、各種波データのサンプリングに共通して使用する。
struct OCEAN_SAMPLE_DATA
{
    float2 uv0;
    float2 uv1;
    float2 uv2;

    float lod_c0;
    float lod_c1;
    float lod_c2;

    int lod_mode;
};

// ------------------------------------------------------------
// Constants
// ------------------------------------------------------------

static const float EPSILON = 1e-4;
static const float SAMPLE_OFFSET = 0.1;

// ------------------------------------------------------------
// Utility
// ------------------------------------------------------------

// UVをテクセルの中心に合わせ、画面テクスチャのサンプリング位置を安定させる。
float2 AlignWithGrabTexel(float2 uv, float2 screen_size)
{
    float2 texel = uv * screen_size;
    texel = floor(texel) + 0.5;
    return texel / screen_size;
}

// ------------------------------------------------------------
// Lighting
// ------------------------------------------------------------

// 視線と法線の角度からフレネル反射率を求め、反射と屈折の割合を決定する。
float ComputeWaterFresnel(float3 N, float3 V)
{
    float NoV = abs(dot(normalize(N), normalize(V)));
    return FSchlick(0.02f, 1.0f, saturate(NoV));
}

// 水中を通過する距離に応じて光を吸収し、背景色を海水の色へ近づける。
float3 ApplyWaterAbsorption(float3 scene_color, float water_depth)
{
    float3 absorption = absorption_color.xyz * water_depth_fade_strength;
    float3 transmittance = exp(-absorption * water_depth);
    return sea_color.rgb * (1.0f - transmittance) + scene_color * transmittance;
}

// 波頭付近で強くなる散乱光を近似し、水面内部を透過する光の表現を補う。
float3 ComputeWaterSSS(float3 V, float3 L, float3 N, float crest_mask, float shadow_factor)
{
    float3 H = normalize(-N + L);

    float sss = pow(saturate(dot(V, -H)), max(sss_scale, 0.001f));
    sss *= lerp(sss_base, 1.0f, saturate(crest_mask));
    sss *= sss_strength;
    sss *= shadow_factor;

    return sss_color.rgb * sss;
}

// 屈折先のUVと海面から背景までの深度差を保持する。
struct REFRACTION_RESULT
{
    float2 uv;
    float depth_delta;
};

// ------------------------------------------------------------
// Ocean Sampling
// ------------------------------------------------------------

// カメラとの距離から各カスケードのLODウェイトを求め、
// ワールド座標をそれぞれの波テクスチャのUVへ変換する。
OCEAN_SAMPLE_DATA BuildOceanSampleData(float3 world_pos, uint lod_mode)
{
    OCEAN_SAMPLE_DATA data;

    float3 view_vector = camera_position.xyz - world_pos;
    float dist = max(length(view_vector), 1.0f);
    
    // カスケードごとの波の長さを考慮して、距離に応じてLODウェイトを調整する。
    // 近距離では大きな波の影響を強くし、遠距離では小さな波の影響を強くする。
    // 1.0fを超える場合は1.0fに制限することで、LODウェイトの合計が1.0fを超えないようにする。
    data.lod_c0 = min(lod_scale * length_scale[0] / dist, 1.0f);
    data.lod_c1 = min(lod_scale * length_scale[1] / dist, 1.0f);
    data.lod_c2 = min(lod_scale * length_scale[2] / dist, 1.0f);

    // ワールド位置を使用することで、カメラが移動しても波の位置が安定する。
    // 使用時はLINEARでサンプリングすることで、LODの切り替え時に波の位置が飛ばないようにする。
    data.uv0 = world_pos.xz / length_scale[0];
    data.uv1 = world_pos.xz / length_scale[1];
    data.uv2 = world_pos.xz / length_scale[2];

    data.lod_mode = lod_mode;
    return data;
}

// 全カスケードの変位をLODウェイトで合成し、指定位置の波による変位を取得する。
float3 SampleDisplacementFull(float3 world_pos)
{
    OCEAN_SAMPLE_DATA ocean = BuildOceanSampleData(world_pos, 0);

    float3 d0 = displacement_c0.SampleLevel(sampler_states[LINEAR], ocean.uv0, 0);
    float3 d1 = displacement_c1.SampleLevel(sampler_states[LINEAR], ocean.uv1, 0);
    float3 d2 = displacement_c2.SampleLevel(sampler_states[LINEAR], ocean.uv2, 0);

    return d0 * ocean.lod_c0 + d1 * ocean.lod_c1 + d2 * ocean.lod_c2;
}

// 外部から指定されたLODウェイトを使用して、カスケードごとのサンプリング条件を構築する。
OCEAN_SAMPLE_DATA BuildOceanSampleData(float3 world_pos, float4 lod_scales, uint lod_mode)
{
    OCEAN_SAMPLE_DATA data;

    data.lod_c0 = lod_scales.x;
    data.lod_c1 = lod_scales.y;
    data.lod_c2 = lod_scales.z;

    data.uv0 = world_pos.xz / length_scale[0];
    data.uv1 = world_pos.xz / length_scale[1];
    data.uv2 = world_pos.xz / length_scale[2];

    data.lod_mode = lod_mode;
    return data;
}

// 描画距離に応じて使用するカスケードを制限し、波の変位を合成する。
// CLOSEでは全カスケード、MIDではC0・C1、FARではC0のみを使用する。
// large_wave_biasには最も大きな波の高さ成分を保持する。
float3 SampleDisplacement(OCEAN_SAMPLE_DATA ocean, out float large_wave_bias)
{
    // 全LODで使用
    float3 d0 = displacement_c0.SampleLevel(sampler_states[LINEAR], ocean.uv0, 0);
    large_wave_bias = d0.y * ocean.lod_c0;
    float3 displacement = d0 * ocean.lod_c0;

    // CLOSE / MID のみ Cascade 1 を使用
    if (ocean.lod_mode <= 1)
    {
        float3 d1 = displacement_c1.SampleLevel(sampler_states[LINEAR], ocean.uv1, 0);
        displacement += d1 * ocean.lod_c1;

        // CLOSE のみ Cascade 2 を使用
        if (ocean.lod_mode == 0)
        {
            float3 d2 = displacement_c2.SampleLevel(sampler_states[LINEAR], ocean.uv2, 0);
            displacement += d2 * ocean.lod_c2;
        }
    }

    return displacement;
}

// 大きな波の高さ成分を必要としない場合に使用する簡易版。
float3 SampleDisplacement(OCEAN_SAMPLE_DATA ocean)
{
    float unused;
    return SampleDisplacement(ocean, unused);
}

// 変位テクスチャの微分情報をLODに応じて合成し、波面の傾斜や曲率の計算に使用する。
float4 SampleDerivatives(OCEAN_SAMPLE_DATA ocean)
{
    float4 d0 = derivatives_c0.SampleLevel(sampler_states[LINEAR], ocean.uv0, 0);
    float4 derivatives = d0 * ocean.lod_c0;

    if (ocean.lod_mode <= 1)
    {
        float4 d1 = derivatives_c1.SampleLevel(sampler_states[LINEAR], ocean.uv1, 0);
        derivatives += d1 * ocean.lod_c1;

        if (ocean.lod_mode == 0)
        {
            float4 d2 = derivatives_c2.SampleLevel(sampler_states[LINEAR], ocean.uv2, 0);
            derivatives += d2 * ocean.lod_c2;
        }
    }

    return derivatives;
}

// 各カスケードの乱流情報を取得し、泡の生成などに使用する乱流量を求める。
float SampleTurbulence(OCEAN_SAMPLE_DATA ocean)
{
    float t0 = turbulence_c0.SampleLevel(sampler_states[ANISOTROPIC], ocean.uv0, 0).r;
    float t1 = turbulence_c1.SampleLevel(sampler_states[ANISOTROPIC], ocean.uv1, 0).r;
    float t2 = turbulence_c2.SampleLevel(sampler_states[ANISOTROPIC], ocean.uv2, 0).r;

    float turbulence = 0.0f;

    // 泡の発生閾値の個別調整を行うと不自然なので、LODウェイトで単純に合成する。
    //    turbulence += t0 * ocean.lod_c0;
    //    turbulence += t0 * ocean.lod_c0;
    //    turbulence += t1 * ocean.lod_c1;
    //else
    //    turbulence += t0 * ocean.lod_c0;
    //    turbulence += t1 * ocean.lod_c1;
    //    turbulence += t2 * ocean.lod_c2;

    turbulence = t0 + t1 + t2;
    return turbulence;
}

// 乱流量から泡の発生範囲を求め、泡の強度を調整する。
float SampleFoamMask(OCEAN_SAMPLE_DATA ocean)
{
    float turbulence = SampleTurbulence(ocean);

    //    return saturate((-turbulence + foam_bias[0]) * foam_scale);
    //    return saturate((-turbulence + foam_bias[1]) * foam_scale);

    return saturate((-turbulence + foam_bias) * foam_scale);
}

// p の真上にある「見えている水面」の高さ。
// 頂点は (b + disp(b)) へ動くので、b + disp.xz(b) = p.xz となる b を反復で求める。
float SampleOceanHeight(float3 world_pos, uint lod = 0)
{
    float2 b = world_pos.xz;
    float3 d = 0;

    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        OCEAN_SAMPLE_DATA o = BuildOceanSampleData(float3(b.x, world_pos.y, b.y), lod);
        d = SampleDisplacement(o);
        b = world_pos.xz - d.xz;
    }

    return ocean_world._42 + d.y;
}

// SSR・IBL・大気散乱を組み合わせて水面の反射色を生成する。
// SSRで情報を取得できない部分はIBLと空の反射で補完する。
// 水中から見た場合は反射を無効化し、フレネル反射率に応じて強度を調整する。

float3 ComputeWaterReflection(Texture2D<float4> ssr_tex,
                              Texture2D<float> ocean_depth_tex,
                              float ocean_linear_depth,
                              float2 uv, float3 N, float3 V,
                              float3 world_position, float fresnel)
{   
    // 背面向きの法線を視線側へ寄せて、反射ベクトルが水中に潜らないようにする
    float NoV = dot(N, V);
    if (NoV < 0.05f)
        N = normalize(N + V * (0.05f - NoV));

    float4 ssr = UpsampleSSR(ssr_tex, ocean_depth_tex, ocean_linear_depth, uv);

    float3 ibl = IBLRadianceGGX(N, V, 0.08f, 0.02f);
    ibl *= ibl_specular_intensity;

    float3 R = reflect(-V, N);
    R.y = max(R.y, 0.02f); // 水平線より下を向かせない
    R = normalize(R);
    float3 sky = Atmosphere(R);

    // SSRの取得範囲外を補うため、環境光と空の反射をフォールバックとして使用する。
    float3 fallback = ibl + sky;

    return lerp(fallback, ssr.rgb, saturate(ssr.a)) * fresnel;
}

// 波面の微分情報から曲率の強さを近似する。
float SampleCurvature(OCEAN_SAMPLE_DATA ocean)
{
    float4 d = SampleDerivatives(ocean);
    return abs(d.z) + abs(d.w);
}

// シーン上の位置が海面より下にあるか判定する。
bool IsUnderWater(float3 scene_world_position, float3 ocean_world_position)
{
    return scene_world_position.y < ocean_world_position.y;
}

// p の真上の海面より下にあるか(画面上の同じピクセルの海面とは比較しない)
bool IsBelowSurface(float3 p)
{
    return p.y < SampleOceanHeight(p);
}


#endif // __OCEAN_FUNCTIONS_HLSLI__

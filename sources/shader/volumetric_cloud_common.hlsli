#ifndef __VOLUMETRIC_CLOUD_COMMON_HLSL__
#define __VOLUMETRIC_CLOUD_COMMON_HLSL__

#include "atmosphere_common.hlsli"
#include "scene_common.hlsli"
#include "environment_common.hlsli"
#include "utility.hlsli"

// 低周波ノイズ : 雲の大まかな形状を作るPerlin-Worleyノイズ
Texture3D<float4> low_frequency_perlin_worley_texture : register(t0);
// 高周波ノイズ : 雲の細かな凹凸を作るWorleyノイズ
Texture3D<float3> high_frequency_worley_texture : register(t1);

// 雲量・雲の種類・雨量などの情報を格納
Texture2D<float3> weather_texture : register(t2);

// カールノイズを使って雲の形状に歪みを加える
Texture2D<float3> curl_noise_texture : register(t3);

// カメラから各ピクセルまでの距離を取得するために使用
Texture2D<float> scene_depth : register(t4);

cbuffer VOLUMETRIC_CLOUDSCAPES_CONSTANT_BUFFER : register(b5)
{
    // 雲に当たる光の色
    float4 cloud_light_color;

    // 雲の暗い部分に使用する色
    float4 cloud_dark_color;

    // 雲全体の明るさ
    float cloud_brightness;

    // 雲の内部を光が通過するときの吸収の強さ
    float cloud_absorption;

    // 雲の高度の最小値と最大値
    float2 cloud_altitudes_min_max;

    // 雲の密度全体に掛ける倍率
    float density_scale;

    // 天候情報から取得した雲の種類を調整する倍率
    float cloud_type_scale;

    // 地球の半径
    float earth_radius;

    // 地平線までの距離を調整する倍率
    float horizon_distance_scale;

    // 低周波ノイズのサンプリング座標に掛ける倍率
    float low_frequency_perlin_worley_sampling_scale;

    // 高周波ノイズのサンプリング座標に掛ける倍率
    float high_frequency_worley_sampling_scale;

    // 遠距離の雲の密度を調整する倍率
    float cloud_density_long_distance_scale;

    // パウダー状の雲の光の表現を有効にするか
    bool enable_powdered_sugar_efffect;

    // レイマーチングの最大ステップ数
    uint ray_marching_steps;

    // 視線の角度に応じてステップ数を自動調整するか
    bool auto_ray_marching_steps;

    // CPU側で積算した雲の移動量
    float2 cloud_wind_offset;

    float2 pad6__;
};

// ノイズの時間オフセット
static const float time_offset = 10000.0;

// 低周波ノイズの取得 -------------------------------------------
// 指定した3D座標から雲の大まかな形状を表すノイズを取得
// sample_point : 3D空間上のサンプリング位置
// mip_level    : 使用するミップマップのレベル
// 戻り値       : 取得した低周波ノイズ
// -----------------------------------------------------------
float4 SampleLowFrequencyNoises(float3 sample_point, float mip_level)
{
    // サンプリング座標とミップレベルを指定してノイズを取得
    return low_frequency_perlin_worley_texture.SampleLevel(
        sampler_states[LINEAR_MIRROR],
        sample_point * low_frequency_perlin_worley_sampling_scale,
        mip_level);
}


// 高周波ノイズの取得 -------------------------------------------
// 指定した3D座標から雲の細かな形状を表すノイズを取得
// sample_point : 3D空間上のサンプリング位置
// mip_level    : 使用するミップマップのレベル
// 戻り値       : 取得した高周波ノイズ
// -----------------------------------------------------------
float3 SampleHighFrequencyNoises(float3 sample_point, float mip_level)
{
    // サンプリング座標を調整して高周波ノイズを取得
    return high_frequency_worley_texture.SampleLevel(
        sampler_states[LINEAR_MIRROR],
        sample_point * high_frequency_worley_sampling_scale,
        mip_level);
}

// 天候情報の取得 -----------------------------------------------
// 指定したXZ座標に対応する雲量・雲の種類・雨量を取得
// sample_point : 雲をサンプリングするXZ座標
// 戻り値       : R=雲量、G=雨量、B=雲の種類
// -----------------------------------------------------------
float3 SampleWeatherData(float2 sample_point)
{
    // CPU側で積算した雲の移動量をテクスチャUVのオフセットに変換
    float2 offset = cloud_wind_offset * 0.001;

    // 地球の曲率を考慮して地平線までの距離を計算
    float horizon_distance =
        sqrt(
            cloud_altitudes_min_max.x * cloud_altitudes_min_max.x
            - earth_radius * earth_radius
        ) * horizon_distance_scale;

    // ワールド座標を天候テクスチャのUV座標に変換してサンプリング
    // offsetを加えることで、風に合わせて天候情報を移動させる
    return weather_texture.Sample(
        sampler_states[LINEAR_MIRROR],
        float2(
            sample_point.x + horizon_distance,
            horizon_distance - sample_point.y
        ) / (2.0 * horizon_distance) + offset
    );
}

// ハッシュ値の計算 ---------------------------------------------
// 3D座標から0～1の擬似乱数を生成
// p : 擬似乱数の生成に使用する3D座標
// 戻り値 : 生成した擬似乱数
// -----------------------------------------------------------
float Hash(float3 p)
{
    p = frac(p * 0.3183099 + 0.1);
    p *= 17.0;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}


// 値の範囲変換 -------------------------------------------------
// ある範囲の値を別の範囲に変換
// original_value : 変換する値
// original_min   : 変換元の最小値
// original_max   : 変換元の最大値
// new_min        : 変換先の最小値
// new_max        : 変換先の最大値
// 戻り値         : 変換後の値
// -----------------------------------------------------------
float Remap(float original_value, float original_min, float original_max, float new_min, float new_max)
{
    return new_min + (((original_value - original_min) / (original_max - original_min)) * (new_max - new_min));
}

// 雲の高さの割合を計算 -----------------------------------------
// 指定した位置が雲の層の中でどの高さにあるかを0～1で取得
// position : 地球の中心からサンプリング位置までの距離
// 戻り値   : 雲の下端を0、上端を1とした高さの割合
// -----------------------------------------------------------
float GetHeightFractionForPoint(float position)
{
    // 雲の下端を0、上端を1とした高さの割合を計算
    float height_fraction =
        (position - cloud_altitudes_min_max.x) /
        (cloud_altitudes_min_max.y - cloud_altitudes_min_max.x);

    // 雲の層の範囲内に制限
    return clamp(height_fraction, 0.0, 1.0);
}

// 雲の種類に応じた密度勾配の合成 -------------------------------
// 層雲・層積雲・積雲の密度勾配を雲の種類に応じて混ぜ合わせる
// cloud_type : 雲の種類
// 戻り値     : 合成した高さ方向の密度勾配
// -----------------------------------------------------------
float4 MixGradients(float cloud_type)
{
    // 層雲・層積雲・積雲それぞれの高さ方向の密度設定
    const float4 stratus_gradient = float4(0.02f, 0.05f, 0.09f, 0.11f);
    const float4 stratocumulus_gradient = float4(0.02f, 0.2f, 0.48f, 0.625f);
    const float4 cumulus_gradient = float4(0.01f, 0.0625f, 0.78f, 1.0f);

    // 雲の種類に応じて各勾配の影響度を計算
    float stratus = 1.0f - clamp(cloud_type * 2.0f, 0.0, 1.0);
    float stratocumulus = 1.0f - abs(cloud_type - 0.5f) * 2.0f;
    float cumulus = clamp(cloud_type - 0.5f, 0.0, 1.0) * 2.0;

    // 雲の種類に応じて各勾配を混ぜ合わせる
    return stratus_gradient * stratus
         + stratocumulus_gradient * stratocumulus
         + cumulus_gradient * cumulus;
}


// 高さに応じた密度勾配の計算 -----------------------------------
// 雲の種類と高さから、その位置における雲の密度を調整する値を計算
// height_fraction : 雲の層の中での高さの割合
// cloud_type      : 雲の種類
// 戻り値          : 高さに応じた密度の勾配
// -----------------------------------------------------------
float GetDensityHeightGradient(float height_fraction, float cloud_type)
{
    float density_gradient = 0.0;

    // 層雲・層積雲・積雲それぞれの高さ方向の密度設定
    const float4 stratus_gradient = float4(0.02f, 0.05f, 0.09f, 0.11f);
    const float4 stratocumulus_gradient = float4(0.02f, 0.2f, 0.48f, 0.625f);
    const float4 cumulus_gradient = float4(0.01f, 0.0625f, 0.78f, 1.0f);

    // 雲の種類に応じて各勾配の影響度を計算
    float stratus = 1.0f - clamp(cloud_type * 2.0f, 0.0, 1.0);
    float stratocumulus = 1.0f - abs(cloud_type - 0.5f) * 2.0f;
    float cumulus = clamp(cloud_type - 0.5f, 0.0, 1.0) * 2.0f;

    // 雲の種類に応じて高さ方向の密度勾配を合成
    float4 cloud_gradient =
        stratus_gradient * stratus
        + stratocumulus_gradient * stratocumulus
        + cumulus_gradient * cumulus;

    // 雲の下端・上端付近で密度を減らし、中央付近で密度を高める
    // smoothstepを使って境界を滑らかにする
    density_gradient =
        smoothstep(cloud_gradient.x, cloud_gradient.y, height_fraction)
        - smoothstep(cloud_gradient.z, cloud_gradient.w, height_fraction);

    return density_gradient;
}

// 球とレイの交差位置を計算 -------------------------------------
// レイと球の方程式から交点までの距離を求める
// pos : レイの始点
// dir : レイの方向
// r   : 球の半径
// 戻り値 : 遠い方の交点までの距離
// -----------------------------------------------------------
float IntersectSphere(float3 pos, float3 dir, float r)
{
    // 球の中心を原点とした座標系で計算
    // レイと球の方程式を連立して交点を求める
    float a = dot(dir, dir);
    float b = 2.0 * dot(dir, pos);
    float c = dot(pos, pos) - (r * r);

    // 判別式から交点の位置を計算
    float d = sqrt((b * b) - 4.0 * a * c);

    // レイと球の2つの交点までの距離
    float p = -b - d;
    float p2 = -b + d;

    // 遠い方の交点までの距離を返す
    return max(p, p2) / (2.0 * a);
}


#define ENABLE_CLOUD_ANIMATION

// 雲の密度の計算 ------------------------------------------------
// 指定した3D位置における雲の密度をノイズと天候情報から計算
// sample_point : 密度を調べる3D座標
// weather_data : 雲量・雲の種類・雨量などの天候情報
// mip_level    : ノイズのミップレベル
// cheap_sample : trueの場合、低周波ノイズのみで簡易的に計算
// 戻り値       : 指定した位置の雲の密度
// -----------------------------------------------------------
float SampleCloudDensity(
    float3 sample_point,
    float3 weather_data,
    float mip_level,
    bool cheap_sample = false)
{
    // --------------------------------------------------------
    // 雲の高さの取得
    // --------------------------------------------------------

    // 地球の中心からの距離を使って雲の層の中での高さを0～1で取得
    float height_fraction =
        GetHeightFractionForPoint(length(sample_point));


    // --------------------------------------------------------
    // 雲の移動
    // --------------------------------------------------------

    // 低周波ノイズのサンプリング位置
    float3 low_frequency_sample_point = sample_point;

#ifdef ENABLE_CLOUD_ANIMATION
    // 風による移動量をXZ方向に加える
    low_frequency_sample_point.xz += cloud_wind_offset * 12.0;
#endif

    // --------------------------------------------------------
    // 低周波ノイズによる基本形状の作成
    // --------------------------------------------------------

    // 低周波ノイズを取得
    // mip_level - 2.0によって使用するノイズの細かさを調整
    float4 low_frequency_noises =
        SampleLowFrequencyNoises(
            low_frequency_sample_point,
            mip_level - 2.0);

    // 複数のWorleyノイズを重み付けして合成
    // 異なる大きさのノイズを組み合わせることで自然な模様を作る
    float low_frequency_fbm =
        low_frequency_noises.g * 0.625
        + low_frequency_noises.b * 0.25
        + low_frequency_noises.a * 0.125;

    // Perlin-Worleyノイズから雲の基本形状を作る
    // Worleyノイズを使って基本形状を変形させる
    float base_cloud = Remap(
        low_frequency_noises.r,
        -(1.0 - low_frequency_fbm),
        1.0,
        0.0,
        1.0);

    // --------------------------------------------------------
    // 雲の種類・高さによる密度調整
    // --------------------------------------------------------

    // 天候情報のB成分から雲の種類を取得
    float cloud_type = clamp(
        weather_data.b * cloud_type_scale,
        0.0,
        1.0);

    // 雲の種類と高さに応じた密度勾配を取得
    float density_height_gradient =
        GetDensityHeightGradient(height_fraction, cloud_type);

    // 高さ方向の密度勾配を基本形状に適用
    base_cloud *= density_height_gradient;

    // --------------------------------------------------------
    // 雲量による調整
    // --------------------------------------------------------

    // 天候情報のR成分から雲量を取得
    float cloud_coverage = weather_data.r * cloud_coverage_scale;

    // 雲量に合わせて基本形状の範囲を調整
    // 雲量が少ないほど、密度が0になる範囲が広くなる
    float base_cloud_with_coverage = Remap(
        base_cloud,
        1.0 - cloud_coverage,
        1.0,
        0.0,
        1.0);

    // 雲量を密度に反映
    base_cloud_with_coverage *= cloud_coverage;

    // 最終的な雲の密度の元になる値
    float final_cloud = base_cloud_with_coverage;

    // 高周波ノイズによる細部の追加 ------------------------------
    // cheap_sampleがfalseで、雲が存在する可能性がある場合のみ実行
    // 密度計算を省略したい場合は、この処理を行わない
    // ---------------------------------------------------------
    if (!cheap_sample && base_cloud_with_coverage > 0.0)
    {
        float3 high_frequency_sample_point = sample_point;

#ifdef ENABLE_CLOUD_ANIMATION
        // 低周波ノイズと同じ移動量を加え、雲の細部も同じ方向に移動させる
        high_frequency_sample_point.xz += cloud_wind_offset * 12.0;
#endif

        // カールノイズを取得
        float3 curl_noise = curl_noise_texture.SampleLevel(
            sampler_states[LINEAR_MIRROR],
            high_frequency_sample_point.xy * 0.00008, 0);

        // 雲の下部ほど大きく形状を歪ませる
        // 上部に近づくほど影響を小さくする
        high_frequency_sample_point.xy +=
            curl_noise.xy * (1.0 - height_fraction);

        // 細かなWorleyノイズを取得
        float3 high_frequency_noises =
            SampleHighFrequencyNoises(
                high_frequency_sample_point,
                mip_level);

        // 複数の高周波ノイズを重み付けして合成
        float high_frequency_fbm =
            high_frequency_noises.r * 0.625
            + high_frequency_noises.g * 0.25
            + high_frequency_noises.b * 0.125;

        // 高さに応じてノイズの使い方を変える
        // 下部では元のノイズ、上部では反転したノイズを使用
        float high_frequency_noise_modifier = lerp(
            high_frequency_fbm,
            1.0 - high_frequency_fbm,
            clamp(height_fraction * 4.0, 0.0, 1.0));

        // 高周波ノイズを使って基本形状の一部を削り取る
        // 雲の輪郭に細かな凹凸を加える
        final_cloud = Remap(
            base_cloud_with_coverage,
            high_frequency_noise_modifier * 0.2,
            1.0, 0.0, 1.0);
    }

    // 高さに応じて密度の変化を調整
    float density = pow(
        clamp(final_cloud, 0.0, 1.0),
        (1.0 - height_fraction) * 0.8 + 0.5);

    // 雲全体の密度倍率を掛けて返す
    return density * cloud_density;
}

// 光のサンプリングに使用する方向 --------------------------------
// 光の方向に沿ったサンプリング位置を少しずつずらすための方向
// -----------------------------------------------------------
static const float3 noise_kernel[6] =
{
    float3(0.38051305f, 0.92453449f, -0.02111345f),
    float3(-0.50625799f, -0.03590792f, -0.86163418f),
    float3(-0.32509218f, -0.94557439f, 0.01428793f),
    float3(0.09026238f, -0.27376545f, 0.95755165f),
    float3(0.28128598f, 0.42443639f, -0.86065785f),
    float3(-0.16852403f, 0.14748697f, 0.97460106f)
};


// 光の方向に沿った密度の計算 -----------------------------------
// 光の進行方向に沿って複数回サンプリングし、雲の密度を取得
// ray_origin              : サンプリング開始位置
// ray_direction           : 光の進行方向
// cone_spread_multplier   : サンプリング範囲の広がり
// 戻り値                  : 光の方向に沿って取得した雲の密度の合計
// -----------------------------------------------------------
float sample_cloud_density_along_cone(
    float3 ray_origin,
    float3 ray_direction,
    float cone_spread_multplier)
{
    float3 sample_point = ray_origin;

    float3 weather_data = 0.0;
    float density_along_cone = 0.0;

    // 6回サンプリングして、光の進行方向にある雲の密度を調べる
    [unroll]
    for (int i = 0; i < 6; i++)
    {
        // 光の方向に進みながら、ノイズカーネルで位置を少しずつずらす
        // サンプリング範囲を円錐状に広げる
        sample_point +=
            (ray_direction + noise_kernel[i] * float(i))
            * cone_spread_multplier;

        // サンプリング位置の天候情報を取得
        weather_data = SampleWeatherData(sample_point.xz);

        // 簡易的な密度計算を行う
        // すでに十分な密度が蓄積されている場合は、さらに計算を簡略化
        density_along_cone += SampleCloudDensity(
            sample_point,
            weather_data,
            float(i),
            density_along_cone > 0.3);
    }

    return density_along_cone;
}


// ============================================================
// 遠距離の雲の密度計算
// ============================================================


// 遠距離の雲の密度計算 -----------------------------------------
// 光の方向に一定距離進んだ位置の雲の密度を追加で取得
// ray_origin            : サンプリング開始位置
// ray_direction         : 光の進行方向
// cone_spread_multplier : サンプリング範囲の広がり
// 戻り値                : 遠距離にある雲の密度
// -----------------------------------------------------------
float SampleCloudDensityLongDistance(
    float3 ray_origin,
    float3 ray_direction,
    float cone_spread_multplier)
{
    // 円錐の広がりに応じて遠距離のサンプリング位置を決定
    const float long_distance =
        cloud_density_long_distance_scale * cone_spread_multplier;

    // 光の方向に一定距離進んだ位置
    float3 sample_point =
        ray_origin + ray_direction * long_distance;

    // サンプリング位置の高さを取得
    float height_fraction =
        GetHeightFractionForPoint(length(sample_point));

    // サンプリング位置の天候情報を取得
    float3 weather_data = SampleWeatherData(sample_point.xz);

    // 遠距離の雲の密度を計算して返す
    return pow(
        SampleCloudDensity(
            sample_point,
            weather_data,
            5.0,
            false),
        (1.0 - height_fraction) * 0.8 + 0.5);
}


// ============================================================
// レイマーチングによる雲の描画
// ============================================================


// 雲のレイマーチング -------------------------------------------
// 視線方向に沿って雲の密度を繰り返しサンプリングし、
// 光の減衰と散乱を計算して雲の色と透明度を求める
// ray_origin : レイの開始位置
// ray_step   : 1ステップごとの移動量
// steps      : サンプリング回数
// 戻り値     : RGBに雲の色、Aに雲の透明度を格納した値
// -----------------------------------------------------------
float4 RayMarch(float3 ray_origin, float3 ray_step, int steps)
{
    // 1ステップあたりの移動距離
    float step_size = length(ray_step);

    // 地球の中心を原点とする座標系でサンプリング
    // Hashによって開始位置を少しずらし、サンプリングの規則的な縞を抑える
    float3 sample_point =
        ray_origin + ray_step * Hash(ray_origin * 10.0);

    // 太陽から光が来る方向
    float3 light_dir = normalize(-sun_direction);

    // 光の方向と視線方向の関係を計算
    float cos_theta = dot(light_dir, normalize(ray_step));

    // 雲の光の散乱方向を調整する係数
    float g = 0.2;

    // Henyey-Greenstein位相関数で散乱の強さを計算
    float henyey_greenstein_phase =
        henyey_greenstein(cos_theta, g);

    // --------------------------------------------------------
    // 大気からの光の計算
    // --------------------------------------------------------

    // 太陽方向の大気の色を取得
    float3 sun_light =
        Atmosphere(normalize(-sun_direction)) * sun_intensity;

    // 月の光を取得
    float3 moon_light = moon_color.rgb * moon_intensity;

    // 太陽光と月光を合成し、1ステップ分の光の強さに調整
    float3 atmosphere_color =
        (sun_light + moon_light) * step_size * 0.1f;

    // 光のサンプリング範囲を円錐状に広げるための倍率
    // 雲の高さの範囲を基準に設定
    const float cone_spread_multplier =
        ((cloud_altitudes_min_max.y - cloud_altitudes_min_max.x) / 36.0);

    // 雲の色の蓄積値
    float3 color = 0.0;

    // サンプリングした雲の密度の蓄積値
    float density = 0;

    // 視線方向に進む光の残存率
    // 1.0から始まり、雲を通過するたびに小さくなる
    float transmittence = 1.0;

    // 簡易サンプリングで雲が存在する可能性を調べた結果
    float cloud_test = 0;

    // 密度が0だったサンプルの連続回数
    int zero_density_sample_count = 0;

    float cached_light = 0.0f;
    int lit_counter = 0;

    [loop]
    for (int i = 0; i < steps; i++)
    {
        // 雲が存在する可能性がある場合
        if (cloud_test > 0.0)
        {
            // 天候情報を取得
            float3 weather_data =
                SampleWeatherData(sample_point.xz);

            // 高周波ノイズも使用して詳細な密度を計算
            float sampled_density =
                SampleCloudDensity(
                    sample_point,
                    weather_data,
                    0.0,
                    false);

            // 密度が0の場合、連続して何回0だったかを記録
            if (sampled_density == 0.0)
            {
                zero_density_sample_count++;
            }

            // 6回連続で密度が0でなければ、雲が続いている可能性がある
            if (zero_density_sample_count != 6)
            {
                // 雲の密度を蓄積
                density += sampled_density;

                if (sampled_density != 0.0)
                {
                    // Beer-Lambertの法則を利用して、
                    // 雲を通過する光の残存率を計算
                    // 密度や移動距離が大きいほど光が弱くなる
                    transmittence *= exp(
                        -density_scale * sampled_density * step_size);

                    // 光の残存率が十分小さくなったら、それ以降の計算を終了
                    if (transmittence < 0.01f)
                    {
                        break;
                    }

                    // 太陽光と月光の強さを考慮した光の方向
                    float3 lighting_direction = normalize(
                        sun_direction * sun_intensity
                        + moon_direction * moon_intensity);

                    // 光の方向に沿って複数回サンプリング
                    float density_along_light_ray = 0.0;

                    density_along_light_ray +=
                        sample_cloud_density_along_cone(
                            sample_point,
                            lighting_direction,
                            cone_spread_multplier);

                    // 遠距離にある雲の密度も追加
                    density_along_light_ray +=
                        SampleCloudDensityLongDistance(
                            sample_point,
                            lighting_direction,
                            cone_spread_multplier);

                    // 光の方向にある雲の密度から光学的厚さを計算
                    // 密度が高いほど光が通過しにくくなる
                    float optical_thickness =
                        density_scale
                        * density_along_light_ray
                        * cone_spread_multplier;

                    // 雨や雲による光の吸収を調整
                    float rain_cloud_absorption =
                        exp(-weather_data.g)
                        * rain_cloud_absorption_scale;

                    // Beer-Lambertの法則で光の減衰を計算
                    float beers_law =
                        exp(-optical_thickness * rain_cloud_absorption);

                    // パウダー状の光の表現
                    // 光学的厚さに応じて光の強さを調整
                    float powdered_sugar =
                        enable_powdered_sugar_efffect
                        ? 1.0 - exp(-optical_thickness)
                        : 0.5;

                    // 光の減衰、散乱、視線方向の光の残存率、
                    // サンプリングした雲の密度を掛け合わせて色を蓄積
                    color +=
                        (2.0
                        * beers_law
                        * powdered_sugar
                        * henyey_greenstein_phase)
                        * atmosphere_color
                        * transmittence
                        * sampled_density;
                }

                // 次のサンプリング位置へ移動
                sample_point += ray_step;
            }
            else
            {
                // 密度が連続して0になった場合は、雲が途切れたと判断
                // 再び簡易サンプリングに切り替える
                cloud_test = 0.0;
                zero_density_sample_count = 0;
            }
        }
        else
        {
            // 天候情報を取得
            float3 weather_data =
                SampleWeatherData(sample_point.xz);

            // 低周波ノイズだけを使って雲の存在を調べる
            // 高周波ノイズを省略することで計算負荷を抑える
            cloud_test = SampleCloudDensity(
                sample_point,
                weather_data,
                0.0,
                true);

            // 雲が存在しない場合は次の位置へ進む
            if (cloud_test == 0.0)
            {
                sample_point += ray_step;
            }
        }
    }

    // 透明度は、光の残存率がどれだけ減ったかで求める
    // transmittence = 1.0なら透明、0.0に近いほど不透明
    float alpha = 1.0 - transmittence;

    // 計算した雲の色と透明度を返す
    return max(0.0, float4(color, alpha));
}

#endif // __VOLUMETRIC_CLOUD_COMMON_HLSL__
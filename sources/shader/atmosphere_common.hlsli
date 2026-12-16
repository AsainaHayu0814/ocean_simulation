#ifndef __ATMOSPHERE_COMMON_HLSLI__
#define __ATMOSPHERE_COMMON_HLSLI__

#include "utility.hlsli"
#include "environment_common.hlsli"

// Henyey-Greenstein 位相関数 ---------------------------------
// 光が特定の方向にどれくらい散乱するかを計算する関数
//
// cos_theta : 光の入射方向と視線方向の内積
// g         : 散乱の偏りを表す係数
//
// g > 0 : 前方散乱が強くなる
// g = 0 : 全方向に均等に散乱する
// g < 0 : 後方散乱が強くなる
//
// 戻り値 : 指定した方向への散乱の強さ
// ------------------------------------------------------------
float henyey_greenstein(float cos_theta, float g)
{
    return (1.0 - g * g) /
        (pow(1.0 + g * g - 2.0 * g * cos_theta, 1.50) * 4 * PI);
}

// 空の色に関するパラメータ

// 夕焼けの色
#define SKY_SUNSET_TINT      sky_sunset_tint_and_unused.xyz

// 薄明時の色
#define SKY_TWILIGHT_TINT    sky_twilight_tint_and_width.xyz

// 薄明の影響範囲を調整する値
#define SKY_TWILIGHT_WIDTH   sky_twilight_tint_and_width.w

// 曇天時の基本色
#define SKY_OVERCAST_COLOR   sky_overcast_color_and_darken.xyz

// 曇天時の暗さを調整する値
#define SKY_OVERCAST_DARKEN  sky_overcast_color_and_darken.w

// 夕方・朝方の曇天時に使用する色
#define SKY_OVERCAST_DUSK    sky_overcast_dusk_and_turbid.xyz

// 曇天時の濁りの強さを調整する値
#define SKY_OVERCAST_TURBID  sky_overcast_dusk_and_turbid.w


// 大気の色を計算 ----------------------------------------------
// simple analytic sky
// include_disks:
// true  : 太陽・月の円盤を描画する
// false : 太陽・月の円盤を描画しない（霧の色用）
//
// eye_dir : カメラから見ている方向（正規化された方向ベクトル）
//
// レイリー散乱とミー散乱を利用して大気の色を計算し、
// 太陽・月の光や時間帯、天候による色の変化を加える
// ------------------------------------------------------------
float3 AtmosphereInternal(float3 eye_dir, bool include_disks)
{
    // 天候の影響 ---------------------------------------------

    // 雨・雲による光の吸収の強さを0～1に制限
    // 0.0 = 快晴、1.0 = 雨・厚い雲
    float rain_factor = saturate(rain_cloud_absorption_scale);

    // 天候の影響を滑らかに補間
    // 0に近い : 快晴
    // 1に近い : 曇り・雨
    float overcast = smoothstep(0.0, 1.0, rain_factor);

    // 太陽・光源の設定 -----------------------------------------

    // 太陽から光が進む方向を反転し、光が来る方向を取得
    const float3 light_dir = normalize(-sun_direction);

    // メインライトの色を取得
    const float3 light_color = GetMainLightColor();

    // 地面からの反射光を表す色
    const float3 ground_color = float3(1.0, 1.0, 1.0);

    // 時間帯の計算 ----------------------------------------------

    // 太陽の高さを取得 ------------------------------------------
    // -1 : 地平線より下
    //  0 : 地平線付近
    // +1 : 真上
    //-----------------------------------------------------------
    float sun_height = light_dir.y;

    // 日の出・日没付近で1に近づく係数
    // SKY_TWILIGHT_WIDTHによって影響する範囲を調整
    float twilight = smoothstep(0.0, 1.0, 1.0 - saturate(abs(sun_height - 0.03) / SKY_TWILIGHT_WIDTH));


    // レイリー散乱・ミー散乱のパラメータ --------------------------    
    // 天頂方向（真上）を通過する光の光学的な距離
    // Rayleigh : 分子による散乱
    // Mie      : 水滴やエアロゾルなどによる散乱
    // ----------------------------------------------------------
    const float rayleigh_zenith_size = 8.4e3;
    const float mie_zenith_size = 1.25e3;

    // レイリー散乱の強さを調整する係数
    const float rayleigh = 1.0; // [0.0, 64.0]

    // レイリー散乱の色
    // 波長によって散乱の強さが異なるため、RGBごとに値を設定
    const float4 rayleigh_color = float4(0.26, 0.41, 0.58, 1.0);

    // ミー散乱の強さを調整する係数
    const float mie = 0.005; // [0.0, 1.0]

    // 雨のときは前方散乱が弱まり、光が全体に広がる
    // 快晴 : 0.9（前方散乱が強い）
    // 曇天 : 0.6（前方散乱が弱い）
    const float mie_eccentricity = lerp(0.9, 0.6, overcast); // [-1.0, +1.0]

    // ミー散乱の色
    const float4 mie_color = float4(0.63, 0.77, 0.92, 1.0);

    // 雨のときは水滴・雲で濁りが増す
    // turbidity : 大気の濁り具合
    const float turbidity = 10.0 * lerp(1.0, SKY_OVERCAST_TURBID, overcast); // [0.0, 1000.0]

    // 大気の明るさを調整する露出値
    const float exposure = 0.1; // [0.0, 128.0]


    // 太陽の高さによる光のエネルギー ---------------------------

    // 上方向と太陽方向の内積から太陽の天頂角の余弦を取得
    float zenith_angle = clamp(dot(float3(0.0, 1.0, 0.0), light_dir), -1.0, 1.0);

    // 太陽の高さに応じた光のエネルギーを計算
    // 太陽が高いほど大きくなり、地平線より下では小さくなる
    float sun_energy = max(0.0, 1.0 - exp(-((PI * 0.5) - acos(zenith_angle)))) * 1000.0;

    // 太陽が地平線より下にある場合に光を弱める係数
    float sun_fade = 1.0 - clamp(1.0 - exp(light_dir.y), 0.0, 1.0);

    // 散乱係数の計算 ------------------------------------------
    
    // レイリー散乱係数
    // 太陽の高さに応じて散乱の強さを調整
    float rayleigh_coefficient = rayleigh - (1.0 * (1.0 - sun_fade));

    // レイリー散乱の波長ごとの係数
    // rayleigh_color : RGBごとの散乱色
    // 0.0001 : 散乱の強さを調整するスケール
    float3 rayleigh_beta = rayleigh_coefficient * rayleigh_color.rgb * 0.0001;

    // ミー散乱係数
    // 大気の濁り具合とミー散乱の強さ、色を掛け合わせる
    float3 mie_beta = turbidity * mie * mie_color.rgb * 0.000434;

    // 光が大気中を進む距離を計算 -------------------------------
    // 視線方向と上方向の内積から天頂角を求める
    // 真上を見る場合 : 0
    // 水平方向を見る場合 : PI / 2
    // --------------------------------------------------------
    float zenith = acos(
        clamp(dot(float3(0.0, 1.0, 0.0), eye_dir), 0.0, 1.0));

    // 大気中を通過する光の相対的な距離を計算 ---------------------
    // 水平方向を見るほど大気中を長く通過するため値が大きくなる
    //
    // cos(zenith) : 視線の高さに応じた距離の補正
    // 0.15 * pow(...) : 地平線付近での距離の発散を抑える補正
    //----------------------------------------------------------
    float optical_mass = 1.0 /
        (cos(zenith) + 0.15 * pow(93.885 - degrees(zenith), -1.253));

    // 天頂方向の光学的距離に光路の補正値を掛ける
    float rayleigh_scatter = rayleigh_zenith_size * optical_mass;
    float mie_scatter = mie_zenith_size * optical_mass;
    
    // 光の減衰（Out-scattering / Extinction） -----------------
    // 大気中を通過する間に光が散乱・吸収されることによる減衰
    //
    // rayleigh_beta * rayleigh_scatter : レイリー散乱による減衰
    // mie_beta * mie_scatter           : ミー散乱による減衰
    //
    // exp(-x) : 距離や散乱係数が大きいほど光が弱くなる
    //
    // RGBごとに計算することで波長による減衰の違いを表現
    //---------------------------------------------------------
    float3 extinction = exp(
        -(rayleigh_beta * rayleigh_scatter + mie_beta * mie_scatter));

    // 散乱光の計算（In-scattering） ----------------------------

    // 視線方向と光源方向の内積
    // 散乱する方向と光が来る方向の関係を表す
    float cos_theta = dot(eye_dir, light_dir);

    // レイリー散乱の位相関数 -----------------------------------
    // 視線方向と光源方向の関係から散乱の強さを計算
    // 波長の短い青色の光は大気中で散乱されやすい
    float rayleigh_phase =
        (3.0 / (16.0 * PI)) * (1.0 + pow(cos_theta * 0.5 + 0.5, 2.0));

    // レイリー散乱の係数に位相関数を掛ける
    float3 rayleigh_beta_theta = rayleigh_beta * rayleigh_phase;

    // ミー散乱の位相関数 ----------------------------------------
    // Henyey-Greenstein位相関数を使い、
    // 前方・後方への散乱の偏りを計算
    float mie_phase = henyey_greenstein(cos_theta, mie_eccentricity);

    // ミー散乱の係数に位相関数を掛ける
    float3 mie_beta_theta = mie_beta * mie_phase;

    // 散乱光の合計 -------------------------------------------
    // レイリー散乱とミー散乱を合成して、視線方向に届く光を計算
    // (rayleigh_beta_theta + mie_beta_theta) : それぞれの散乱による光の強さ    
    // (rayleigh_beta + mie_beta) : 全体の散乱係数    
    // (1.0 - extinction) : 大気中で減衰せずに残った光ではなく、散乱によって視線方向に加わる光の割合に関係する    
    // sun_energy : 太陽光のエネルギー
    // pow(..., 1.5) : 明るさの調整
    //--------------------------------------------------------
    float3 Li = pow(sun_energy * ((rayleigh_beta_theta + mie_beta_theta)
    / (rayleigh_beta + mie_beta)) * (1.0 - extinction), 1.5);

    // 地平線付近の明るさを補正 ---------------------------------
    // three.jsのSkyシェーダーを参考にした補正
    //
    // extinctionを利用して、太陽光の減衰を考慮した明るさを補う
    // pow(1.0 - zenith_angle, 5.0)によって天頂角に応じて影響を調整
    // --------------------------------------------------------
    Li *= lerp(1.0, pow(
            sun_energy *
            ((rayleigh_beta_theta + mie_beta_theta) / (rayleigh_beta + mie_beta)) *
            extinction,
            0.5),
        clamp(pow(1.0 - zenith_angle, 5.0), 0.0, 1.0));

    // 地面の色による補正 ------------------------------------------
    // 地平線より下を向いている場合、地面の色を反映する
    // 上方向を見る場合は補正を弱める
    //
    // smoothstep(-0.1, 0.1, dot(...))
    // 視線が上方向を向くほど1に近づく
    //-------------------------------------------------------------
    Li *= lerp(
        ground_color,
        1.0,
        smoothstep(-0.1, 0.1, dot(float3(0.0, 1.0, 0.0), eye_dir)));

    // 太陽の円盤を描画
    // 太陽の見かけの角度サイズ
    const float sol_size = 0.00872663806;

    // 太陽の円盤サイズを調整する係数
    const float sun_disk_scale = 2.0; // [0.0, 360.0]

    // 雨・曇りのとき太陽/月の円盤は雲に隠れる
    // overcastが大きいほど円盤の表示を弱める
    float disk_visibility = (1.0 - overcast) * (1.0 - overcast);

    // include_disksがfalseの場合は円盤を描画しない
    // 霧の色を計算するときに使用する
    disk_visibility *= include_disks ? 1.0 : 0.0;


    // 太陽の円盤の角度範囲を計算
    // cos_thetaが範囲内に入ると太陽の円盤が表示される
    float sun_angular_diameter_cos_min = cos(sol_size * sun_disk_scale);
    float sun_angular_diameter_cos_max = cos(sol_size * sun_disk_scale * 0.5f);

    // smoothstepによって太陽の輪郭を滑らかにする
    float sun_disk = smoothstep(
        sun_angular_diameter_cos_min,
        sun_angular_diameter_cos_max,
        cos_theta);

    // 太陽の光を計算 -------------------------------------
    // extinction : 大気による光の減衰
    // sun_disk : 太陽の円盤の形状
    // light_color : 太陽の色
    // disk_visibility : 天候や描画設定による表示制御
    //----------------------------------------------------
    float3 Lo = (sun_energy * 1900.0 * extinction) *
        sun_disk * light_color * disk_visibility;

    // 月の円盤を描画
    // 月の色
    float3 moon_disk_color = float3(1.0f, 1.0f, 1.00f);

    // 月の円盤サイズを調整する係数
    float moon_disk_scale = 5.0f;

    // 視線方向と月の方向の内積
    float moon_cos_theta = dot(eye_dir, normalize(-moon_direction));

    // 月の円盤の角度範囲を計算
    float moon_angular_diameter_cos_min = cos(sol_size * moon_disk_scale);
    float moon_angular_diameter_cos_max = cos(sol_size * moon_disk_scale * 0.5f);

    // 月の円盤の形状を計算
    float moon_disk = smoothstep(
        moon_angular_diameter_cos_min,
        moon_angular_diameter_cos_max,
        moon_cos_theta);

    // 月の光が大気中で減衰する割合を計算
    // 太陽光ほど強く減衰させないように補間
    float3 moon_extinction = lerp(float3(1, 1, 1), extinction, 0.3f);

    // 月の光を太陽の光に加算
    Lo += moon_disk_color * moon_intensity * moon_disk *
        200.0f * moon_extinction * disk_visibility;

    // 夜空の色を加算
    // 月の明るさを0～1に制限
    float night_factor = saturate(moon_intensity);

    // 視線の高さ
    float horizon = saturate(eye_dir.y);

    // 地平線付近は明るく、天頂に近づくほど暗い夜空の色
    float3 night_sky = lerp(
        float3(0.08f, 0.10f, 0.15f),
        float3(0.01f, 0.02f, 0.05f),
        horizon);

    // 夜空の色に月の明るさと大気による減衰を適用
    Lo += night_sky * night_factor * extinction;

    // 散乱光と光源の合成 --------------------------------------
    // Li : 大気中で散乱して視線方向に届く光
    // Lo : 太陽・月・夜空などの光
    //
    // それぞれを合成して大気の基本色を計算
    //--------------------------------------------------------
    float3 color = (Li + Lo) * 0.04;

    // 太陽の高さに応じて色の明るさを調整
    // 太陽が低いほど指数が大きくなり、明るさが変化する
    color = pow(color, 1.0 / (1.2 + (1.2 * sun_fade)));

    // 露出を適用して最終的な明るさを調整
    color *= exposure;

    // 時間帯による色味：夕焼け・朝焼け --------------------------
    // 太陽側を向いているほど大きくなる値
    // cos_thetaが大きいほど太陽の方向に近い
    // pow(..., 3.0)によって太陽付近に影響を集中させる
    //---------------------------------------------------------
    float sun_side = pow(saturate(cos_theta * 0.5 + 0.5), 3.0);

    // 地平線に近いほど大きくなる値
    // eye_dir.yが0に近いほど地平線に近い
    float horizon_band = pow(1.0 - saturate(eye_dir.y), 3.0);

    // 太陽側かつ地平線に近い部分を夕焼けの影響範囲にする
    float glow_mask = saturate(sun_side * horizon_band * 1.5 + 0.1 * horizon_band);

    // 太陽側の地平線付近に夕焼けの色を適用
    // twilightが大きいほど影響が強くなる
    float3 sunset_tint = lerp(float3(1.0, 1.0, 1.0),
        SKY_SUNSET_TINT, twilight * glow_mask);

    // 空全体に薄明時の色を適用
    float3 twilight_tint = lerp(
        float3(1.0, 1.0, 1.0), SKY_TWILIGHT_TINT, twilight * 0.6);

    // 夕焼けと薄明の色を乗算して適用
    color *= sunset_tint * twilight_tint;

    // 天候による色味：曇り・雨
    // RGBから輝度を計算
    // 人間の視覚特性に合わせてRGBごとに重みを設定
    float lum = dot(color, float3(0.2126, 0.7152, 0.0722));

    // 時間帯に応じて曇天時の基本色を補間
    // 通常の曇天色と夕方・朝方の曇天色を切り替える
    float3 overcast_base = lerp(SKY_OVERCAST_COLOR, SKY_OVERCAST_DUSK, twilight);

    // 曇天時の空の明るさを視線方向に応じて変化させる
    // 地平線付近 : 1.1（明るい）
    // 天頂付近   : 0.85（暗い）
    float overcast_gradient = lerp(0.85, 1.1, 1.0 - saturate(eye_dir.y));

    // 輝度を維持しながら曇天用の色に変換
    // SKY_OVERCAST_DARKENによって暗さを調整
    float3 overcast_color = lum * overcast_base *
        overcast_gradient * lerp(1.0, SKY_OVERCAST_DARKEN, overcast);

    // 天候に応じて通常の空の色と曇天の色を補間
    // overcastが0 : 通常の空の色
    // overcastが1 : 曇天の色
    color = lerp(color, overcast_color, overcast);

    return color;
}

// 大気の色を取得（太陽・月の円盤あり）---------------------------
// スカイ描画や海の反射など、通常の大気表現に使用
// ------------------------------------------------------------
float3 Atmosphere(float3 eye_dir)
{
    return AtmosphereInternal(eye_dir, true);
}

// 大気の色を取得（太陽・月の円盤なし）---------------------------
// 霧の色を計算するときに使用
// 太陽・月の円盤が霧に直接描画されないようにする
// ------------------------------------------------------------
float3 AtmosphereForFog(float3 eye_dir)
{
    return AtmosphereInternal(eye_dir, false);
}

#endif // __ATMOSPHERE_COMMON_HLSLI__

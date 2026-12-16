
#ifndef FOLIAGE_WIND_HLSLI
#define FOLIAGE_WIND_HLSLI

#include "scene_common.hlsli"
#include "environment_common.hlsli"

// 頂点カラー:
// R = 葉の根元から先端への風ウェイト
// G = 葉ごとの位相
// B = 幹・枝の曲げウェイト

// 風の強さと方向
#define FOLIAGE_TAU 6.28318530718

static const float FOLIAGE_TIME_SCALE = 1.0;

// 風の強さの基準値と最大値
static const float FOLIAGE_WIND_SPEED_REF = 8.0; // 風速8m/sを基準に強さを正規化
static const float FOLIAGE_STRENGTH_MAX = 2.0; // 風の強さの最大値

// 風の揺れの最大値
static const float FOLIAGE_GRASS_AMP_MAX = 0.30; // 草の揺れの最大値
static const float FOLIAGE_BUSH_AMP_MAX = 0.20; // 低木の揺れの最大値
static const float FOLIAGE_GRASS_MAX_OFFSET = 0.45; // 草の揺れの最大オフセット
static const float FOLIAGE_GRASS_FREQ = 2.5; // 草の揺れの周波数
static const float FOLIAGE_GRASS_PHASE_SCALE = 0.5; // 草の揺れの位相スケール
static const float FOLIAGE_GRASS_LEAN = 0.3; // 草の揺れの傾き

// 幹
static const float FOLIAGE_TRUNK_LEAN_MAX = 0.40; // 幹の傾きの最大値
static const float FOLIAGE_TRUNK_SWAY_MAX = 0.20; // 幹の揺れの最大値
static const float FOLIAGE_TRUNK_MAX_OFFSET = 0.55; // 幹の最大オフセット
static const float FOLIAGE_TRUNK_FREQ_SCALE = 0.8; // 幹の周波数スケール

// 枝
static const float FOLIAGE_BRANCH_AMP_MAX = 0.30; // 枝の揺れの最大値
static const float FOLIAGE_BRANCH_WEIGHT_POWER = 1.0; // 枝の重みのべき乗
static const float FOLIAGE_STORM_BRANCH_BOOST = 1.0; // 嵐時の枝のブースト
static const float FOLIAGE_BRANCH_PHASE_SCALE = 0.01; // 枝の位相スケール

// 葉
static const float FOLIAGE_FLUTTER_AMP_MIN = 0.0; // 葉の最小振幅
static const float FOLIAGE_FLUTTER_AMP_MAX = 0.06; // 葉の最大振幅
static const float FOLIAGE_LEAF_SWAY_AMP_MIN = 0.0; // 葉の揺れの最小振幅
static const float FOLIAGE_LEAF_SWAY_AMP_MAX = 0.08; // 葉の揺れの最大振幅

// 突風と木ごとの位相
static const float FOLIAGE_GUST_SCALE = 0.003; // 突風のスケール
static const float FOLIAGE_TREE_PHASE_SCALE = 0.0008; // 木ごとの位相スケール

// 風の閾値
static const float FOLIAGE_BRANCH_WIND_MIN = 0.05; // 枝の風の最小値
static const float FOLIAGE_BRANCH_WIND_MAX = 0.40; // 枝の風の最大値
static const float FOLIAGE_TRUNK_WIND_MIN = 0.15; // 幹の風の最小値
static const float FOLIAGE_TRUNK_WIND_MAX = 0.50; // 幹の風の最大値

// 葉の方向
static const float FOLIAGE_LEAF_WIND_BIAS = 0.3; // 葉の風のバイアス

// 風の方向を正規化
float2 GetWindDirection2D()
{
    float length_sq = dot(wind_direction, wind_direction);
    return length_sq > 1e-8
        ? wind_direction * rsqrt(length_sq)
        : float2(1.0, 0.0);
}
    
// 入力値を滑らかに補間する曲線関数
float SmoothCurve(float x)
{
    x = saturate(x);
    return x * x * (3.0 - 2.0 * x);
}

// 0から1の範囲で三角波を生成する関数
float TriangleWave(float4 x)
{
    return 2.0 * abs(frac(x) - 0.5) - 1.0;
}

// 0から1の範囲で滑らかな三角波を生成する関数
float4 SmoothTriangleWave(float4 x)
{
    float wave = TriangleWave(x);
    return sign(wave) * SmoothCurve(abs(wave));
}

// 0から1の範囲で滑らかな三角波を生成する関数（符号付き）
float4 SignedSmoothTriangleWave(float4 x)
{
    return SmoothTriangleWave(x);
}

// 入力ベクトルの長さを制限する関数
float3 LimitLength(float3 value, float max_length)
{
    float length_sq = dot(value, value);

    if (length_sq > max_length * max_length)
    {
        value *= max_length * rsqrt(length_sq);
    }

    return value;
}

// 木ごとの位相を生成する関数
float HashTreePosition(float3 position)
{
    float3 p = floor(position * 10.0);

    float value = dot(
        p,
        float3(127.1, 311.7, 74.7));

    return frac(sin(value) * 43758.5453);
}

// 木ごとの位相を計算する関数
float CalculateTreePhase(float3 object_origin)
{
    return HashTreePosition(object_origin) * FOLIAGE_TAU;
}

// 木ごとの揺れの周波数を計算する関数
float CalculateTreeFrequency(float3 object_origin)
{
    return lerp(
        0.85,
        1.15,
        HashTreePosition(object_origin + float3(31.7, 17.3, 53.1)));
}

// 風の強さを計算する関数
float CalculateFoliageGust(float3 world_position, float3 wind_dir)
{
    float2 gust_position = world_position.xz * FOLIAGE_GUST_SCALE;

    float gust_phase = dot(gust_position, wind_dir.xz)
                     + wind_time * 0.15;

    return sin(gust_phase) * 0.5 + 0.5;
}

// 風の強さを計算する関数
float CalculateWindStrength(float3 world_position, float3 wind_dir)
{
    float base_strength = min(
        wind_speed / FOLIAGE_WIND_SPEED_REF,
        FOLIAGE_STRENGTH_MAX);

    float gust = CalculateFoliageGust(world_position, wind_dir);

    float gust_scale = 1.0
                     + saturate(wind_gust_factor)
                     * (gust * 2.0 - 1.0)
                     * 0.5;

    return base_strength * gust_scale;
}

// 風の強さに応じた嵐の影響を計算する関数
float CalculateStormFactor(float wind_strength)
{
    return SmoothCurve(
        smoothstep(
            FOLIAGE_BRANCH_WIND_MIN,
            FOLIAGE_BRANCH_WIND_MAX,
            wind_strength));
}

// 木の揺れを計算する関数
float3 CalculateTreeWind(
    float3 world_position,
    float3 object_origin,
    float4 vertex_color,
    float3 world_normal)
{
    // 頂点カラー
    float leaf_weight = saturate(vertex_color.r);
    float leaf_phase_value = frac(vertex_color.g) * FOLIAGE_TAU;
    float tree_weight = saturate(vertex_color.b);

    // 風向き
    float2 wind_dir_2d = GetWindDirection2D();

    float3 wind_dir = float3(
        wind_dir_2d.x, 0.0, wind_dir_2d.y);

    float3 side_dir = float3(
        -wind_dir_2d.y, 0.0, wind_dir_2d.x);

    // 木ごとの位相と速度
    float tree_phase =
        CalculateTreePhase(object_origin)
        + dot(world_position.xz, float2(1.0, 1.3))
        * FOLIAGE_TREE_PHASE_SCALE;

    float tree_frequency = CalculateTreeFrequency(object_origin);

    float time = wind_time * FOLIAGE_TIME_SCALE;

    // 風の強さ
    float strength = CalculateWindStrength(
        world_position,
        wind_dir);

    float storm_factor = CalculateStormFactor(strength);

    // 根元の揺れを計算する
    // Bの4乗で根元を固定し、先端ほど大きく曲げる
    float trunk_weight = pow(tree_weight, 4.0);

    float trunk_strength = smoothstep(
        FOLIAGE_TRUNK_WIND_MIN,
        FOLIAGE_TRUNK_WIND_MAX,
        strength);

    float trunk_time = time
                     * FOLIAGE_TRUNK_FREQ_SCALE
                     * tree_frequency;

    float4 sway_a = SignedSmoothTriangleWave(trunk_time * float4(0.08, 0.13, 0.21, 0.34) + tree_phase);
    float4 sway_b = SignedSmoothTriangleWave(trunk_time * float4(0.10, 0.17, 0.26, 0.39) + tree_phase * 1.7 + 0.31);

    float4 sway_weight = float4(0.5, 0.3, 0.15, 0.05);

    float sway_along = dot(sway_a, sway_weight);
    float sway_across = dot(sway_b, sway_weight);

    float lean = pow(trunk_strength, 1.5) * FOLIAGE_TRUNK_LEAN_MAX;

    float sway_amp = trunk_strength * FOLIAGE_TRUNK_SWAY_MAX;

    float3 trunk_offset = wind_dir * (lean + sway_along * sway_amp) + side_dir * (sway_across * sway_amp * 0.05);

    trunk_offset = LimitLength(trunk_offset, FOLIAGE_TRUNK_MAX_OFFSET);

    // --------------------------------------------------------
    // Branch
    // --------------------------------------------------------

    // Gは使わず、位置ベースの連続した位相を使用する
    // 枝と接続する葉・頂点の位相差を抑える
    float branch_phase = tree_phase + dot(world_position, float3(1.0, 0.7, 1.3)) * FOLIAGE_BRANCH_PHASE_SCALE;

    float4 branch_wave = SignedSmoothTriangleWave(time * tree_frequency 
    * float4(0.50, 0.80, 0.65, 1.10) + branch_phase * float4(1.0, 1.7, 0.6, 1.3));

    float branch_along = branch_wave.x * 0.6 + branch_wave.y * 0.4;
    float branch_across = branch_wave.z * 0.6 + branch_wave.w * 0.4;

    float branch_strength = smoothstep(
        FOLIAGE_BRANCH_WIND_MIN,
        FOLIAGE_BRANCH_WIND_MAX,
        strength);

    float branch_amp =
        FOLIAGE_BRANCH_AMP_MAX
        * branch_strength
        * (1.0 + storm_factor * FOLIAGE_STORM_BRANCH_BOOST);

    float3 branch_offset =
        wind_dir * (0.35 + 0.65 * branch_along) * branch_amp
        + side_dir * (branch_across * 0.4 * branch_amp);

    // Bで枝の揺れを制御
    float branch_weight = pow(tree_weight, FOLIAGE_BRANCH_WEIGHT_POWER);

    // 葉
    float3 leaf_dir = normalize(
        lerp(world_normal, wind_dir, FOLIAGE_LEAF_WIND_BIAS));

    // Gは葉ごとのフラッターにのみ使用
    float leaf_phase = leaf_phase_value
        + dot(world_position, float3(0.005, 0.007, 0.006));

    float4 flutter_wave = SignedSmoothTriangleWave(
        time * tree_frequency * float4(0.7, 1.1, 1.6, 2.2)
        + leaf_phase * float4(1.0, 1.3, 1.7, 2.1));

    float flutter = dot(flutter_wave, float4(0.4, 0.3, 0.2, 0.1));

    float flutter_amp = lerp(
        FOLIAGE_FLUTTER_AMP_MIN,
        FOLIAGE_FLUTTER_AMP_MAX,
        strength) * leaf_weight;

    float3 leaf_flutter = leaf_dir * flutter * flutter_amp;

    // 葉の揺れを枝の揺れに追従させる    
    float leaf_sway_phase = tree_phase + dot(world_position, float3(1.0, 0.8, 1.1)) * 0.02 + leaf_phase_value * 0.15;

    float4 leaf_sway_wave = SignedSmoothTriangleWave(
        time * tree_frequency * float4(0.25, 0.40, 0.31, 0.55)
        + leaf_sway_phase * float4(1.0, 1.4, 0.8, 1.2));

    float leaf_sway = dot(leaf_sway_wave, float4(0.5, 0.3, 0.15, 0.05));

    float leaf_sway_amp = lerp(
        FOLIAGE_LEAF_SWAY_AMP_MIN,
        FOLIAGE_LEAF_SWAY_AMP_MAX,
        strength) * leaf_weight;

    float3 leaf_sway_offset = leaf_dir * leaf_sway * leaf_sway_amp;

    // --------------------------------------------------------
    // Combine
    // --------------------------------------------------------

    float3 offset = float3(0.0, 0.0, 0.0);

    offset += trunk_offset * trunk_weight;
    offset += branch_offset * branch_weight;
    offset += leaf_flutter;
    offset += leaf_sway_offset;

    return offset;
}

// ------------------------------------------------------------
// Grass / Bush Wind
// ------------------------------------------------------------

float3 CalculateGrassWind(
    float3 world_position,
    float4 vertex_color,
    int wind_type)
{
    // 頂点カラー
    float leaf_weight = saturate(vertex_color.r);
    float leaf_phase = frac(vertex_color.g) * FOLIAGE_TAU;

    // 風向き
    float2 wind_dir_2d = GetWindDirection2D();
    float3 wind_dir = float3(wind_dir_2d.x, 0.0, wind_dir_2d.y);
    float3 side_dir = float3(-wind_dir_2d.y, 0.0, wind_dir_2d.x);

    // 風の強さ
    float strength = CalculateWindStrength(world_position, wind_dir);

    float amp_max = (wind_type == 2)
        ? FOLIAGE_BUSH_AMP_MAX
        : FOLIAGE_GRASS_AMP_MAX;

    float time = wind_time * FOLIAGE_TIME_SCALE;

    // Rで根元を固定し、先端ほど大きく揺らす
    float weight = leaf_weight * leaf_weight;

    // Gで草ごとの揺れのタイミングをずらす
    // ワールド座標の位相を加えて空間的な連続性も持たせる
    float phase = leaf_phase
        + dot(world_position.xz, wind_dir_2d)
        * FOLIAGE_GRASS_PHASE_SCALE;

    // メインの揺れ
    float main_wave = sin(time * FOLIAGE_GRASS_FREQ + phase);

    // 風に押される方向への傾きと、周期的な揺れ
    float sway = FOLIAGE_GRASS_LEAN
        + (1.0 - FOLIAGE_GRASS_LEAN) * (main_wave * 0.5 + 0.5);

    float3 main_offset = wind_dir * amp_max * strength * sway;

    // サブの揺れ
    float secondary_wave = sin(time * FOLIAGE_GRASS_FREQ * 1.7 + phase * 1.3);
    float secondary_amp = amp_max * strength * 0.2;

    float3 secondary_offset = side_dir * secondary_wave * secondary_amp;

    // メインとサブの揺れを合成し、根元の固定を考慮して最終的なオフセットを計算する
    float3 offset =
        (main_offset + secondary_offset) * weight;

    return LimitLength(offset, FOLIAGE_GRASS_MAX_OFFSET);
}

// 植生の風揺れを計算する関数
float3 CalculateFoliageOffset(
    float3 world_position,
    float3 object_origin,
    float4 vertex_color,
    float3 world_normal,
    int wind_type)
{
    switch (wind_type)
    {
        case 1: // 幹
            return CalculateTreeWind(
                world_position,
                object_origin,
                vertex_color,
                world_normal);

        case 2: // 枝
        case 3: // 草
            return CalculateGrassWind(world_position, vertex_color, wind_type);

        default:
            return float3(0.0, 0.0, 0.0);
    }
}

// 植生の拡張係数を計算する関数
float CalculateFoliageExpandFactor(float3 world_normal, float3 view_direction)
{
    float NoV = abs(dot(world_normal, view_direction));
    return pow(saturate(1.0 - NoV), 2.0);
}

// 植生の拡張を適用する関数
float4 ApplyFoliageExpansion(
    float4 world_position,
    float3 world_normal,
    float2 texcoord)
{
    float3 view_direction = normalize(
        camera_position.xyz - world_position.xyz);

    float expand_factor = CalculateFoliageExpandFactor(
        world_normal,
        view_direction);

    float side = texcoord.x * 2.0 - 1.0;

    float4 view_position = mul(world_position, view);

    view_position.x += side * expand_factor * 0.01;

    return view_position;
}

#endif // FOLIAGE_WIND_HLSLI

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "environment_system.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <DirectXMath.h>
#include <imgui.h>
#include "engine/core/graphics.h"
#include "engine/resource/buffer/constants_buffer.h"
#include "engine/system/camera/camera.h"
#include "engine/system/utility/imgui_helper.h"
#include "demo/compute_particle_system/compute_particle_system.h"
#include "engine/renderer/render_context.h"

using namespace DirectX;

// 天候プリセットの定義
constexpr EnvironmentSystem::WeatherSettings EnvironmentSystem::kWeatherTable[];

namespace
{
    // 時間・雨粒の基本設定
    constexpr float kHoursPerDay = 24.0f;      // 1日の時間
    constexpr float kSecondsPerHour = 3600.0f; // 1時間の秒数
    
    constexpr int kRainParticleCount = 10000;                                // 雨粒の最大管理数
    constexpr float kRainThreshold = 0.001f;                                 // 雨の発生判定に使うしきい値
    constexpr float kRainMaxDeltaTime = 0.1f;                                // 雨粒の生成数計算に使う最大経過時間
    constexpr float kRainHeightMin = 40.0f, kRainHeightMax = 70.0f;          // 雨粒の発生高度
    constexpr float kRainLifetimeMin = 1.5f, kRainLifetimeMax = 2.5f;        // 雨粒の寿命
    constexpr float kRainFallSpeedMin = -80.0f, kRainFallSpeedMax = -140.0f; // 雨粒の落下速度
    constexpr float kRainGravity = -9.8f, kRainWindInfluence = 0.4f;         // 重力と風の影響度
    constexpr float kRainScaleXMin = 0.3f, kRainScaleXMax = 0.6f;            // 雨粒の横幅
    constexpr float kRainScaleYMin = 1.0f, kRainScaleYMax = 2.5f;            // 雨粒の縦幅
    constexpr float kRainStartQuality = 0.25f;                               // この天気品質を下回ると雨が発生し始める
    
    // 天候とライティングの設定
    constexpr float kCloudCoverageMax = 0.7f; // 雲量の最大値
    constexpr float kCloudQualityWeight = 0.4f, kRainQualityWeight = 0.4f, kFogQualityWeight = 0.2f;
    
    constexpr XMFLOAT2 kDefaultWindDirection = {1.0f, 0.0f}; // 初期風向き
    constexpr float kWindSpeedChangePerSecond = 1.0f;        // 1秒あたりの風速変化量
    
    constexpr float kSunBaseIntensity = 6.0f, kMoonBaseIntensity = 1.0f; // 太陽と月の基本光強度
    constexpr float kDayFadeWidth = 0.02f, kSunsetFalloff = 10.0f;       // 昼夜の切り替わり幅と夕焼けの減衰
    constexpr XMFLOAT3 kNoonSunColor = {1.00f, 0.95f, 0.85f};            // 昼の太陽色
    constexpr XMFLOAT3 kSunsetSunColor = {1.00f, 0.45f, 0.15f};          // 夕焼け時の太陽色
    constexpr XMFLOAT4 kMoonColor = {0.75f, 0.80f, 0.95f, 0.0f};         // 月の色
    
    constexpr float kCloudBlockExponent = 1.5f;
    constexpr float kDirectMinByCloud = 0.25f, kDirectMinByRain = 0.70f, kDirectMinByFog = 0.80f;
    constexpr float kMoonMinByCloud = 0.50f;
    constexpr float kAmbientDaylightSaturation = 0.35f, kAmbientMinByCloud = 0.70f;
    constexpr float kAmbientOvercastBoost = 1.5f, kMoonAmbientRatio = 0.15f, kAmbientFloor = 0.05f;
    
    // edge0～edge1の範囲を0～1に変換し、滑らかに補間する。
    // 急激な変化を避けたい値の切り替えに使用する。
    //
    // edge0, edge1 : 補間を行う範囲
    // x            : 現在の値
    // 戻り値       : 0～1の補間結果
    inline float Smoothstep(float edge0, float edge1, float x)
    {
        if (std::abs(edge1 - edge0) <= 1.0e-6f)
            return x >= edge1 ? 1.0f : 0.0f;
    
        const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
    
    // currentをtargetに向けて、1回の呼び出しで最大max_deltaだけ変化させる。
    // 目標値を通り越さないため、値を一定の速度で変化させられる。
    //
    // current   : 現在値
    // target    : 目標値
    // max_delta : 1回で変化できる最大量
    inline float MoveTowards(float current, float target, float max_delta)
    {
        if (std::abs(target - current) <= max_delta)
            return target;
    
        return current + (target > current ? max_delta : -max_delta);
    }
    
    // 風向きベクトルを正規化し、長さを1にする。
    // 風向きの大きさによって風速が変わらないようにする。
    //
    // direction : 正規化する風向き
    // 戻り値    : 長さ1の風向きベクトル
    inline XMFLOAT2 NormalizeWindDirection(const XMFLOAT2& direction)
    {
        const float length_sq = direction.x * direction.x + direction.y * direction.y;
    
        // 長さがほぼ0の場合は、初期風向きを使用する。
        if (length_sq <= 1.0e-6f)
            return kDefaultWindDirection;
    
        const float inv_length = 1.0f / std::sqrt(length_sq);
        return {direction.x * inv_length, direction.y * inv_length};
    }
    
    // 0～1の範囲の乱数を生成する。
    inline float Random01()
    {
        return static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
    }
} // namespace

// 雨粒のパーティクルシステムと、環境情報をGPUに渡す定数バッファを作成する。
// また、環境情報の初期値を設定してライティングを更新する。
EnvironmentSystem::EnvironmentSystem()
{
    auto& graphics = Graphics::Instance();

    // 雨粒用のパーティクルシステムを作成する。
    // 4×1のテクスチャ分割を指定し、雨粒の描画に使用する。
    rain_particles_ = std::make_unique<ComputeParticleSystem>(graphics.GetDevice(), kRainParticleCount,
                                                              L"resources/textures/rain.png", XMUINT2(4, 1));

    // 環境情報をシェーダーに渡すための定数バッファを作成する。
    environment_cb_ = std::make_unique<ConstantBuffer<EnvironmentConstants>>(graphics.GetDevice());
    auto* data = environment_cb_->GetData();

    // 空の色や曇天時の色など、シェーダーで使用する初期設定。
    data->sky_sunset_tint_and_unused = {1.15f, 0.75f, 0.55f, 0.0f};
    data->sky_twilight_tint_and_width = {0.65f, 0.75f, 1.10f, 0.18f};
    data->sky_overcast_color_and_darken = {0.75f, 0.78f, 0.82f, 0.90f};
    data->sky_overcast_dusk_and_turbid = {0.65f, 0.70f, 0.80f, 2.0f};

    // 時刻・風・雲・雨・霧の初期値。
    data->time_of_day = 12.0f;
    data->wind_direction = kDefaultWindDirection;
    data->wind_speed = 5.0f;
    data->wind_gust_factor = 0.0f;
    data->wind_time = 0.0f;
    data->cloud_coverage_scale = 0.0f;
    data->cloud_density = 1.0f;
    data->rain_cloud_absorption_scale = 0.0f;
    data->fog_amount = 0.0f;
    data->weather_blend = 0.0f;

    // 太陽と月の方向・色・光強度の初期値。
    data->sun_direction = {-1.0f, 0.0f, 0.0f};
    data->moon_direction = {1.0f, 0.0f, 0.0f};
    data->sun_color = {1.0f, 1.0f, 1.0f, 0.0f};
    data->moon_color = kMoonColor;
    data->sun_intensity = 0.0f;
    data->moon_intensity = 0.0f;
    data->ibl_diffuse_intensity = 1.0f;
    data->ibl_specular_intensity = 1.0f;

    // 選択中の天候プリセットを反映し、環境に応じたライティングを計算する。
    SetWeather(weather_);
    UpdateConstants();
}

EnvironmentSystem::~EnvironmentSystem()
{
    Finalize();
}

void EnvironmentSystem::Finalize()
{
    rain_particles_.reset();
    environment_cb_.reset();
    ripple_texture_resource_ = {};
    rain_emit_accumulator_ = 0.0f;
    rain_initialized_ = false;
}

// 水面の波紋表現に使用するテクスチャを作成する。
void EnvironmentSystem::CreateRippleTexture(ID3D11DeviceContext* immediate_context)
{
    (void)immediate_context;

    ripple_texture_resource_ =
        D3D11Helper::CreateTexture2D(Graphics::Instance().GetDevice(), kRippleTextureSize, kRippleTextureSize,
                                     DXGI_FORMAT_R16G16B16A16_FLOAT, false, "env.ripple");
}

// 波紋テクスチャのフレーム生成処理。
// 現在の実装では処理を行っていない。
void EnvironmentSystem::GenerateRippleFrames(ID3D11DeviceContext* immediate_context)
{
    (void)immediate_context;
}

// 時刻・天候・風の状態を毎フレーム更新する。
// 更新した環境情報を定数バッファに反映し、雨粒の更新も行う。
//
// elapsed_time    : 前フレームからの経過時間
// camera_position : カメラのワールド座標
void EnvironmentSystem::Update(float elapsed_time, const DirectX::XMFLOAT3& camera_position)
{
    if (!environment_cb_)
        return;

    auto* data = environment_cb_->GetData();

    // マイナスの経過時間が渡されても、天候の補間などに影響しないようにする。
    const float dt = std::max(elapsed_time, 0.0f);

    // 時刻を進める -----------------------------------------------

    // 経過時間を秒から時間に変換し、時間倍率を掛けて時刻を進める。
    // fmodで24時間を超えた分を折り返し、0～24時間の範囲に収める。
    data->time_of_day =
        std::fmod(data->time_of_day + elapsed_time * time_scale_ / kSecondsPerHour + kHoursPerDay, kHoursPerDay);

    // 天候の補間 -------------------------------------------------

    // 指数関数を使って、フレームレートに依存しにくい補間係数を求める。
    // weather_transition_speed_が大きいほど、目標の天候に速く近づく。
    const float blend = 1.0f - std::exp(-weather_transition_speed_ * dt);

    // 手動設定されていない項目だけ、目標の天候設定へ滑らかに近づける。
    if (!manual_overrides_.cloud_coverage)
        data->cloud_coverage_scale = std::lerp(data->cloud_coverage_scale, target_settings_.cloud_coverage, blend);
    if (!manual_overrides_.cloud_density)
        data->cloud_density = std::lerp(data->cloud_density, target_settings_.cloud_density, blend);
    if (!manual_overrides_.rain_amount)
        data->rain_cloud_absorption_scale =
            std::lerp(data->rain_cloud_absorption_scale, target_settings_.rain_amount, blend);
    if (!manual_overrides_.fog_amount)
        data->fog_amount = std::lerp(data->fog_amount, target_settings_.fog_amount, blend);

    // 各パラメータが想定範囲を超えないように制限する。
    data->cloud_coverage_scale = std::clamp(data->cloud_coverage_scale, 0.0f, 1.0f);
    data->cloud_density = std::max(data->cloud_density, 0.0f);
    data->rain_cloud_absorption_scale = std::clamp(data->rain_cloud_absorption_scale, 0.0f, 1.0f);
    data->fog_amount = std::clamp(data->fog_amount, 0.0f, kFogAmountMax);

    // 風の更新 ---------------------------------------------------

    // 風速は一定の変化量で目標値に近づけ、突風係数は滑らかに補間する。
    if (!manual_overrides_.wind_speed)
        data->wind_speed = MoveTowards(data->wind_speed, target_settings_.wind_speed, kWindSpeedChangePerSecond * dt);
    if (!manual_overrides_.wind_gust_factor)
        data->wind_gust_factor = std::lerp(data->wind_gust_factor, target_settings_.wind_gust_factor, blend);

    // 風向きの長さを1にして、方向と風速を分けて扱えるようにする。
    data->wind_direction = NormalizeWindDirection(data->wind_direction);

    // 風向きと風速に応じて、雲の移動量を更新する。
    if (dt > 0.0f && data->wind_speed > 0.0f)
    {
        const float distance = data->wind_speed * dt;
        cloud_wind_offset_.x -= data->wind_direction.x * distance;
        cloud_wind_offset_.y -= data->wind_direction.y * distance;
    }

    // 植生の揺れ用の時間。風が強いほど速く進める。
    // total_time * 係数 だと風速が変わるたびに位相が飛ぶため、毎フレーム積算する。
    if (dt > 0.0f)
    {
        constexpr float kFoliageTimeScaleMin = 0.4f;
        constexpr float kFoliageTimeScaleMax = 2.5f;
        constexpr float kFoliageTimeScaleSpeedRef = 8.0f;
        data->wind_time += dt * std::clamp(kFoliageTimeScaleMin + data->wind_speed / kFoliageTimeScaleSpeedRef,
                                           kFoliageTimeScaleMin, kFoliageTimeScaleMax);
    }

    // 更新した環境情報を定数バッファに反映し、雨粒も更新する。
    UpdateConstants();
    UpdateRainParticles(elapsed_time, camera_position);
}

// 雨の強さに応じて雨粒を発生させ、パーティクルシステムを更新する。
//
// elapsed_time    : 前フレームからの経過時間
// camera_position : カメラのワールド座標
void EnvironmentSystem::UpdateRainParticles(float elapsed_time, const DirectX::XMFLOAT3& camera_position)
{
    if (!rain_particles_ || !environment_cb_)
        return;

    auto* dc = Graphics::Instance().GetDeviceContext();
    if (!dc)
        return;

    const float rain = GetRainIntensity();

    // 雨が降っていない場合は、新しい雨粒を発生させず既存の粒子だけ更新する。
    if (rain <= 0.0f)
    {
        rain_emit_accumulator_ = 0.0f;
        rain_particles_->Update(dc, elapsed_time);
        return;
    }

    auto* env_data = environment_cb_->GetData();

    // 大きなフレーム時間によって、一度に大量の雨粒が発生するのを防ぐ。
    const float emission_dt = std::min(std::max(elapsed_time, 0.0f), kRainMaxDeltaTime);

    // 1秒あたりの雨粒数 × 経過時間で、今回発生させる雨粒数を求める。
    // 小数部分は次のフレームに持ち越し、フレームごとの端数による発生数の誤差を抑える。
    rain_emit_accumulator_ += GetRainDropsPerSecond() * emission_dt;

    const int emit_count = static_cast<int>(rain_emit_accumulator_);
    rain_emit_accumulator_ -= static_cast<float>(emit_count);

    // 雨粒の生成 -------------------------------------------------

    for (int i = 0; i < emit_count; ++i)
    {
        ComputeParticleSystem::EmitParticleData particle{};

        // 雨粒の寿命を雨の強さに応じて設定する。
        particle.parameter.x = 0.0f;
        particle.parameter.y = std::lerp(kRainLifetimeMax, kRainLifetimeMin, rain);

        // カメラの方向を向くのではなく、進行方向に伸びるビルボードとして描画する。
        particle.parameter.w = static_cast<float>(ComputeParticleSystem::BillboardType::BILLBOARD_STRETCH);

        // カメラを中心とした円形範囲内に、ランダムな位置で雨粒を発生させる。
        const float angle = Random01() * XM_2PI;
        const float distance = std::sqrt(Random01()) * rain_radius_;

        particle.position.x = camera_position.x + std::cos(angle) * distance;
        particle.position.z = camera_position.z + std::sin(angle) * distance;
        particle.position.y = camera_position.y + std::lerp(kRainHeightMin, kRainHeightMax, Random01());

        // 風向きと風速に応じて横方向へ移動させ、雨の強さに応じて落下速度を設定する。
        particle.velocity.x = env_data->wind_direction.x * env_data->wind_speed * kRainWindInfluence;
        particle.velocity.y = std::lerp(kRainFallSpeedMin, kRainFallSpeedMax, rain);
        particle.velocity.z = env_data->wind_direction.y * env_data->wind_speed * kRainWindInfluence;

        // 重力によって落下速度を変化させる。
        particle.acceleration.y = kRainGravity;

        // 雨の強さに応じて雨粒の大きさを変える。
        particle.scale.x = std::lerp(kRainScaleXMin, kRainScaleXMax, rain);
        particle.scale.y = std::lerp(kRainScaleYMin, kRainScaleYMax, rain);

        rain_particles_->Emit(particle);
    }

    // 発生させた雨粒を含め、パーティクル全体を更新する。
    rain_particles_->Update(dc, elapsed_time);
}

// 時刻・天候の状態から、太陽と月の方向・色・光強度を計算する。
// 計算結果を定数バッファに反映し、シェーダーから参照できるようにする。
void EnvironmentSystem::UpdateConstants()
{
    if (!environment_cb_)
        return;

    auto& data = *environment_cb_->GetData();

    // 太陽と月の方向 ---------------------------------------------

    // 時刻から太陽の方向を求め、月は太陽と反対方向に設定する。
    const XMFLOAT3 sun_direction = GetSunDirection();

    data.sun_direction = sun_direction;
    data.moon_direction = {-sun_direction.x, -sun_direction.y, -sun_direction.z};

    // 太陽の高さから昼夜の状態を求める。
    // この実装では太陽のY方向がマイナスのとき昼、プラスのとき夜として扱う。
    const float sun_height = std::clamp(sun_direction.y, -1.0f, 1.0f);
    const float daylight = std::max(0.0f, -sun_height);
    const float moonlight = std::max(0.0f, sun_height);

    // 天候パラメータ ---------------------------------------------

    // 計算に使用する値を想定範囲に収める。
    const float cloud = std::clamp(data.cloud_coverage_scale, 0.0f, 1.0f);
    const float rain = std::clamp(data.rain_cloud_absorption_scale, 0.0f, 1.0f);
    const float fog = std::clamp(data.fog_amount, 0.0f, kFogAmountMax);

    // 雲量を指数関数で変換する。
    // 雲量の増加に応じて、太陽光などへの影響を調整するために使用する。
    const float cloud_block = std::pow(cloud, kCloudBlockExponent);

    // IBLの明るさ ------------------------------------------------

    // 昼光の強さを滑らかに0～1へ変換する。
    const float daylight_ambient = Smoothstep(0.0f, kAmbientDaylightSaturation, daylight);

    // 雲量に応じて環境光を弱める。
    const float weather_ambient = std::lerp(1.0f, kAmbientMinByCloud, cloud);

    // 昼光と月光、雲量からIBL全体の明るさを求める。
    // 最低値を設けることで、夜や曇天でも環境光が完全に失われないようにする。
    const float ibl_factor =
        std::clamp((daylight_ambient + moonlight * kMoonAmbientRatio) * weather_ambient, kAmbientFloor, 1.0f);

    // 拡散反射は曇天時に少し明るく補正し、鏡面反射は基本の明るさを使用する。
    data.ibl_diffuse_intensity = ibl_factor * std::lerp(1.0f, kAmbientOvercastBoost, cloud_block);
    data.ibl_specular_intensity = ibl_factor;

    // 太陽の色 ---------------------------------------------------

    // 太陽が地平線に近いほど夕焼け色に近づく。
    // sun_heightが0に近いときに強くなり、地平線から離れるほど指数関数的に弱くなる。
    const float sunset_factor = std::exp(-std::abs(sun_height) * kSunsetFalloff) * daylight;

    // 昼の色と夕焼けの色を補間する。
    XMFLOAT3 sun_rgb = {std::lerp(kNoonSunColor.x, kSunsetSunColor.x, sunset_factor),
                        std::lerp(kNoonSunColor.y, kSunsetSunColor.y, sunset_factor),
                        std::lerp(kNoonSunColor.z, kSunsetSunColor.z, sunset_factor)};

    // 輝度を求め、雲量に応じてRGBを輝度に近づける。
    // 曇天時に太陽光の色味を弱め、彩度を抑える。
    const float luminance = sun_rgb.x * 0.299f + sun_rgb.y * 0.587f + sun_rgb.z * 0.114f;
    sun_rgb.x = std::lerp(sun_rgb.x, luminance, cloud_block);
    sun_rgb.y = std::lerp(sun_rgb.y, luminance, cloud_block);
    sun_rgb.z = std::lerp(sun_rgb.z, luminance, cloud_block);

    data.sun_color = {sun_rgb.x, sun_rgb.y, sun_rgb.z, 0.0f};
    data.moon_color = kMoonColor;

    // 太陽と月の光強度 -------------------------------------------

    // 太陽の高さが地平線付近にあるとき、Smoothstepで光の切り替わりを滑らかにする。
    // 月は太陽の表示状態と反対になる。
    const float sun_visibility = Smoothstep(-kDayFadeWidth, kDayFadeWidth, -sun_direction.y);
    const float moon_visibility = 1.0f - sun_visibility;

    // 雲・雨・霧の量に応じて、直接光の強さを弱める。
    // 各要素の影響を乗算することで、複数の天候要素を同時に反映する。
    const float direct_factor = std::lerp(1.0f, kDirectMinByCloud, cloud_block) *
                                std::lerp(1.0f, kDirectMinByRain, rain) * std::lerp(1.0f, kDirectMinByFog, fog);

    // 昼夜の状態と天候に応じて太陽光・月光の強さを決める。
    data.sun_intensity = kSunBaseIntensity * sun_visibility * direct_factor;
    data.moon_intensity = kMoonBaseIntensity * moon_visibility * std::lerp(1.0f, kMoonMinByCloud, cloud_block);

    // 計算結果をGPUの定数バッファに反映する。
    auto* dc = Graphics::Instance().GetDeviceContext();
    if (dc)
        environment_cb_->UpdateBuffer(dc, ENVIRONMENT_CB_SLOT);
}

// 雨が降っている場合のみ、雨粒のパーティクルを描画する。
void EnvironmentSystem::Render(const RenderContext& rc)
{
    if (!rain_particles_ || !environment_cb_ || !rc.immediate_context)
        return;
    if (!IsRaining())
        return;

    rain_particles_->Render(rc.immediate_context);
}

// 天候・時刻・風・大気・雨・ライティングなどのパラメータをGUIから調整する。
void EnvironmentSystem::DrawGUI()
{
    using namespace ImGuiHelper;
    if (!environment_cb_)
        return;

    auto* data = environment_cb_->GetData();

    ImGui::SeparatorText(L("Weather", "天気"));

    const char* weather_names[] = {L("Clear", "快晴"),   L("Sunny", "晴れ"), L("Cloudy", "曇り"),
                                   L("Drizzle", "小雨"), L("Rain", "雨"),    L("Heavy Rain", "大雨"),
                                   L("Storm", "嵐")};

    // 天候プリセットを選択し、選択した設定を反映する。
    int weather_index = static_cast<int>(weather_);
    if (ImGui::Combo(L("Weather Preset", "天気プリセット"), &weather_index, weather_names, IM_ARRAYSIZE(weather_names)))
        SetWeather(static_cast<WeatherType>(weather_index));

    // 天気のよさから雲量・雨量・霧量をまとめて調整する。
    if (ImGui::SliderFloat(L("Weather Quality", "天気のよさ"), &weather_quality_, 0.0f, 1.0f))
    {
        const float bad_weather = 1.0f - weather_quality_;

        data->cloud_coverage_scale = bad_weather * kCloudCoverageMax;
        data->rain_cloud_absorption_scale =
            std::clamp((kRainStartQuality - weather_quality_) / kRainStartQuality, 0.0f, 1.0f);
        data->fog_amount = std::clamp(bad_weather * kFogAmountMax, 0.0f, kFogAmountMax);

        // 手動で変更した項目が、次の天候更新でプリセット値に戻らないようにする。
        manual_overrides_.cloud_coverage = true;
        manual_overrides_.rain_amount = true;
        manual_overrides_.fog_amount = true;
    }

    ImGui::SeparatorText(L("Time", "時間"));

    // 時刻を変更すると、太陽・月の方向や光の強さも更新される。
    float time_of_day = data->time_of_day;
    if (ImGui::SliderFloat(L("Time of Day", "時刻"), &time_of_day, 0.0f, kHoursPerDay, "%.2f h"))
        SetTimeOfDay(time_of_day);

    ImGui::DragFloat(L("Time Scale", "時間倍率"), &time_scale_, 1.0f, 0.0f, kSecondsPerHour, "%.1f");
    time_scale_ = std::max(time_scale_, 0.0f);

    ImGui::SeparatorText(L("Wind", "風"));

    // 風向きと風速を変更する。
    float wind_direction[2] = {data->wind_direction.x, data->wind_direction.y};
    if (ImGui::DragFloat2(L("Wind Direction", "風向き"), wind_direction, 0.01f, -1.0f, 1.0f))
        SetWindDirection(XMFLOAT2(wind_direction[0], wind_direction[1]));

    if (ImGui::DragFloat(L("Wind Speed", "風速"), &data->wind_speed, 0.1f, 0.0f, 20.0f))
    {
        data->wind_speed = std::max(data->wind_speed, 0.0f);
        manual_overrides_.wind_speed = true;
    }

    if (ImGui::DragFloat(L("Wind Gust Factor", "突風係数"), &data->wind_gust_factor, 0.01f, 0.0f, 5.0f))
    {
        data->wind_gust_factor = std::max(data->wind_gust_factor, 0.0f);
        manual_overrides_.wind_gust_factor = true;
    }

    ImGui::SeparatorText(L("Weather Parameters", "天候パラメータ"));

    // 天候の各パラメータを個別に調整する。
    ImGui::DragFloat(L("Cloud Coverage", "雲量"), &data->cloud_coverage_scale, 0.005f, 0.0f, kCloudCoverageMax);
    data->cloud_coverage_scale = std::clamp(data->cloud_coverage_scale, 0.0f, kCloudCoverageMax);
    if (ImGui::IsItemEdited())
        manual_overrides_.cloud_coverage = true;

    ImGui::DragFloat(L("Cloud Density", "雲密度"), &data->cloud_density, 0.01f, 0.0f, 10.0f);
    data->cloud_density = std::max(data->cloud_density, 0.0f);
    if (ImGui::IsItemEdited())
        manual_overrides_.cloud_density = true;

    ImGui::DragFloat(L("Fog Amount", "霧量"), &data->fog_amount, 0.0001f, 0.0f, kFogAmountMax);
    data->fog_amount = std::clamp(data->fog_amount, 0.0f, kFogAmountMax);
    if (ImGui::IsItemEdited())
        manual_overrides_.fog_amount = true;

    ImGui::SeparatorText(L("Rain", "雨"));

    // 雨粒の発生範囲と、1秒あたりの最大発生数を調整する。
    ImGui::DragFloat(L("Rain Radius", "雨の範囲"), &rain_radius_, 1.0f, 10.0f, 1000.0f);
    rain_radius_ = std::max(rain_radius_, 10.0f);

    ImGui::DragFloat(L("Rain Max Drops/s", "最大雨粒数/秒"), &rain_max_drops_per_second_, 10.0f, 0.0f, 20000.0f);
    rain_max_drops_per_second_ = std::max(rain_max_drops_per_second_, 0.0f);

    // 現在の雨粒数と、単位面積あたりの雨粒数を表示する。
    ImGui::Text("%s : %.0f", L("Drops/s", "雨粒数/秒"), GetRainDropsPerSecond());
    ImGui::Text("%s : %.5f", L("Density (/s/m2)", "雨密度(/秒/m2)"), GetRainDensity());

    ImGui::SeparatorText(L("Calculated Parameters", "連動パラメータ"));
    ImGui::Text("%s : %.2f", L("Weather Blend", "天候ブレンド"), data->weather_blend);

    // 太陽・月の方向や光の強さを確認・調整する。
    ImGui::SeparatorText(L("Lighting", "ライティング"));
    ImGui::Text("%s : %.3f %.3f %.3f", L("Sun Direction", "太陽の方向"), data->sun_direction.x, data->sun_direction.y,
                data->sun_direction.z);
    ImGui::Text("%s : %.3f %.3f %.3f", L("Moon Direction", "月の方向"), data->moon_direction.x, data->moon_direction.y,
                data->moon_direction.z);
    ImGui::Text("%s : %.3f", L("Sun Intensity", "太陽光強度"), data->sun_intensity);
    ImGui::Text("%s : %.3f", L("Moon Intensity", "月光強度"), data->moon_intensity);

    ImGui::ColorEdit3(L("Sun Color", "太陽の色"), &data->sun_color.x);
    ImGui::ColorEdit3(L("Moon Color", "月の色"), &data->moon_color.x);
    ImGui::DragFloat(L("IBL Diffuse", "IBL拡散光"), &data->ibl_diffuse_intensity, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat(L("IBL Specular", "IBL鏡面反射"), &data->ibl_specular_intensity, 0.01f, 0.0f, 5.0f);

    // 空の色や曇天時の見た目を調整する。
    ImGui::SeparatorText(L("Sky", "空"));
    ImGui::ColorEdit3(L("Sunset Tint", "夕焼けの色味"), &data->sky_sunset_tint_and_unused.x,
                      ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::ColorEdit3(L("Twilight Tint", "薄明の色味"), &data->sky_twilight_tint_and_width.x,
                      ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::DragFloat(L("Twilight Width", "薄明の幅"), &data->sky_twilight_tint_and_width.w, 0.005f, 0.05f, 1.0f);
    ImGui::ColorEdit3(L("Overcast Color", "曇天の色"), &data->sky_overcast_color_and_darken.x);
    ImGui::DragFloat(L("Overcast Darken", "曇天の暗さ"), &data->sky_overcast_color_and_darken.w, 0.01f, 0.0f, 1.0f);
    ImGui::ColorEdit3(L("Overcast Dusk", "曇天の夕暮れ色"), &data->sky_overcast_dusk_and_turbid.x);
    ImGui::DragFloat(L("Overcast Turbidity", "曇天の濁度"), &data->sky_overcast_dusk_and_turbid.w, 0.05f, 1.0f, 20.0f);
}

// デモ用の簡易GUI。
// 天候・時刻・風・大気・雨の主要なパラメータを調整する。
// デモ用の簡易GUI。
// 天候・時刻・風・大気・雨・空の色を調整する。
void EnvironmentSystem::DrawDemoGUI()
{
    using namespace ImGuiHelper;

    if (!environment_cb_)
        return;

    auto* data = environment_cb_->GetData();

    // Weather --------------------------------------------------
    ImGui::SeparatorText(L("Weather", "天気"));

    const char* weather_names[] = {L("Clear", "快晴"),   L("Sunny", "晴れ"), L("Cloudy", "曇り"),
                                   L("Drizzle", "小雨"), L("Rain", "雨"),    L("Heavy Rain", "大雨"),
                                   L("Storm", "嵐")};

    int weather_index = static_cast<int>(weather_);

    if (ImGui::Combo(L("Weather", "天候"), &weather_index, weather_names, IM_ARRAYSIZE(weather_names)))
    {
        SetWeather(static_cast<WeatherType>(weather_index));
    }

    // 天気のよさから雲量・雨量・霧量をまとめて調整する。
    if (ImGui::SliderFloat(L("Weather Quality", "天気のよさ"), &weather_quality_, 0.0f, 1.0f))
    {
        const float bad_weather = 1.0f - weather_quality_;

        data->cloud_coverage_scale = bad_weather * kCloudCoverageMax;
        data->rain_cloud_absorption_scale =
            std::clamp((kRainStartQuality - weather_quality_) / kRainStartQuality, 0.0f, 1.0f);
        data->fog_amount = std::clamp(bad_weather * kFogAmountMax, 0.0f, kFogAmountMax);

        manual_overrides_.cloud_coverage = true;
        manual_overrides_.rain_amount = true;
        manual_overrides_.fog_amount = true;
    }

    // Time --------------------------------------------------
    ImGui::SeparatorText(L("Time", "時間"));

    float time_of_day = data->time_of_day;

    if (ImGui::SliderFloat(L("Time of Day", "時刻"), &time_of_day, 0.0f, kHoursPerDay, "%.1f h"))
    {
        SetTimeOfDay(time_of_day);
    }

    ImGui::SliderFloat(L("Time Scale", "時間倍率"), &time_scale_, 0.0f, kSecondsPerHour, "%.1f");

    // Wind ---------------------------------------------------
    ImGui::SeparatorText(L("Wind", "風"));

    float wind_direction[2] = {data->wind_direction.x, data->wind_direction.y};

    if (ImGui::DragFloat2(L("Wind Direction", "風向き"), wind_direction, 0.01f, -1.0f, 1.0f))
    {
        SetWindDirection({wind_direction[0], wind_direction[1]});
    }

    if (ImGui::SliderFloat(L("Wind Speed", "風速"), &data->wind_speed, 0.0f, 20.0f))
    {
        data->wind_speed = std::max(data->wind_speed, 0.0f);
        manual_overrides_.wind_speed = true;
    }

    // Atmosphere ----------------------------------------------
    ImGui::SeparatorText(L("Atmosphere", "大気"));

    if (ImGui::SliderFloat(L("Cloud Coverage", "雲量"), &data->cloud_coverage_scale, 0.0f, kCloudCoverageMax))
    {
        manual_overrides_.cloud_coverage = true;
    }

    if (ImGui::SliderFloat(L("Cloud Density", "雲密度"), &data->cloud_density, 0.0f, 10.0f))
    {
        manual_overrides_.cloud_density = true;
    }

    if (ImGui::SliderFloat(L("Fog Amount", "霧の濃さ"), &data->fog_amount, 0.0f, kFogAmountMax))
    {
        manual_overrides_.fog_amount = true;
    }

    // Rain ----------------------------------------------------
    ImGui::SeparatorText(L("Rain", "雨"));

    ImGui::SliderFloat(L("Rain Radius", "雨の範囲"), &rain_radius_, 10.0f, 1000.0f);

    // Sky -----------------------------------------------------
    ImGui::SeparatorText(L("Sky", "空"));

    // 夕焼けの色を調整する。
    ImGui::ColorEdit3(L("Sunset Tint", "夕焼けの色味"), &data->sky_sunset_tint_and_unused.x,
                      ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);

    // 薄明時の空の色と、その色が適用される範囲を調整する。
    ImGui::ColorEdit3(L("Twilight Tint", "薄明の色味"), &data->sky_twilight_tint_and_width.x,
                      ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::SliderFloat(L("Twilight Width", "薄明の幅"), &data->sky_twilight_tint_and_width.w, 0.05f, 1.0f);

    // 曇天時の空の色と暗さを調整する。
    ImGui::ColorEdit3(L("Overcast Color", "曇天の色"), &data->sky_overcast_color_and_darken.x);
    ImGui::SliderFloat(L("Overcast Darken", "曇天の暗さ"), &data->sky_overcast_color_and_darken.w, 0.0f, 1.0f);

    // 曇天時の夕暮れの色と大気の濁度を調整する。
    ImGui::ColorEdit3(L("Overcast Dusk", "曇天の夕暮れ色"), &data->sky_overcast_dusk_and_turbid.x);
    ImGui::SliderFloat(L("Overcast Turbidity", "曇天の濁度"), &data->sky_overcast_dusk_and_turbid.w, 1.0f, 20.0f);
}

// GetConstants ----------------------------------------------------
// 定数バッファに保持している環境情報を取得する。
// バッファが存在しない場合は、初期化された空の定数を返す。
const EnvironmentSystem::EnvironmentConstants& EnvironmentSystem::GetConstants() const
{
    static const EnvironmentConstants default_constants{};
    if (!environment_cb_)
        return default_constants;
    return *environment_cb_->GetData();
}

// GetTimeOfDay ----------------------------------------------------
// 現在の時刻を取得する。
float EnvironmentSystem::GetTimeOfDay() const
{
    return environment_cb_ ? environment_cb_->GetData()->time_of_day : 0.0f;
}

// GetTimeNormalized -----------------------------------------------
// 1日の時刻を0～1の範囲に変換する。
// 0が0時、0.5が12時、1が24時に相当する。
float EnvironmentSystem::GetTimeNormalized() const
{
    return GetTimeOfDay() / kHoursPerDay;
}

// GetWeather ------------------------------------------------------
// 現在選択されている天候プリセットを取得する。
EnvironmentSystem::WeatherType EnvironmentSystem::GetWeather() const
{
    return weather_;
}

// GetWindDirection ------------------------------------------------
// 現在の風向きを取得する。
// 定数バッファが存在しない場合は初期風向きを返す。
const DirectX::XMFLOAT2& EnvironmentSystem::GetWindDirection() const
{
    static const XMFLOAT2 default_direction = kDefaultWindDirection;
    return environment_cb_ ? environment_cb_->GetData()->wind_direction : default_direction;
}

// GetWindSpeed ----------------------------------------------------
// 現在の風速を取得する。
float EnvironmentSystem::GetWindSpeed() const
{
    return environment_cb_ ? environment_cb_->GetData()->wind_speed : 0.0f;
}

// GetFogAmount ----------------------------------------------------
// 現在の霧の量を取得する。
float EnvironmentSystem::GetFogAmount() const
{
    return environment_cb_ ? environment_cb_->GetData()->fog_amount : 0.0f;
}

// GetCloudCoverage ------------------------------------------------
// 現在の雲量を取得する。
float EnvironmentSystem::GetCloudCoverage() const
{
    return environment_cb_ ? environment_cb_->GetData()->cloud_coverage_scale : 0.0f;
}

// GetCloudDensity -------------------------------------------------
// 現在の雲密度を取得する。
float EnvironmentSystem::GetCloudDensity() const
{
    return environment_cb_ ? environment_cb_->GetData()->cloud_density : 0.0f;
}

// GetRainAmount ---------------------------------------------------
// 雨に関するパラメータを取得する。
float EnvironmentSystem::GetRainAmount() const
{
    return environment_cb_ ? environment_cb_->GetData()->rain_cloud_absorption_scale : 0.0f;
}

// GetRainDensity --------------------------------------------------
// 雨の範囲の面積から、単位面積あたりの雨粒発生数を求める。
// 半径から円の面積を計算し、1秒あたりの雨粒数を面積で割る。
float EnvironmentSystem::GetRainDensity() const
{
    const float radius = std::max(rain_radius_, 1.0f);
    const float area = XM_PI * radius * radius;
    return area > 0.0f ? GetRainDropsPerSecond() / area : 0.0f;
}

// GetRainIntensity ------------------------------------------------
// 雨量パラメータを0～1の雨の強さに変換する。
// rain_start_threshold_以下では雨を発生させず、それを超えた分を0～1に正規化する。
float EnvironmentSystem::GetRainIntensity() const
{
    if (!environment_cb_)
        return 0.0f;

    const float scale = environment_cb_->GetData()->rain_cloud_absorption_scale;
    if (scale <= rain_start_threshold_)
        return 0.0f;

    return std::clamp((scale - rain_start_threshold_) / (1.0f - rain_start_threshold_), 0.0f, 1.0f);
}

// IsRaining -------------------------------------------------------
// 雨の強さが0より大きいかを判定する。
bool EnvironmentSystem::IsRaining() const
{
    return GetRainIntensity() > 0.0f;
}

// GetRainRadius ---------------------------------------------------
// 雨粒を発生させる範囲の半径を取得する。
float EnvironmentSystem::GetRainRadius() const
{
    return rain_radius_;
}

// GetRainDropsPerSecond -------------------------------------------
// 雨の強さに応じた1秒あたりの雨粒発生数を取得する。
float EnvironmentSystem::GetRainDropsPerSecond() const
{
    return rain_max_drops_per_second_ * GetRainIntensity();
}

// GetTimeScale ----------------------------------------------------
// 時間の進む速さを取得する。
float EnvironmentSystem::GetTimeScale() const
{
    return time_scale_;
}

// GetSunDirection -------------------------------------------------
// 現在時刻から太陽の方向を計算する。
// 1日の時刻を角度に変換し、sin・cosで円周上の方向を求める。
DirectX::XMFLOAT3 EnvironmentSystem::GetSunDirection() const
{
    if (!environment_cb_)
        return {-1.0f, 0.0f, 0.0f};

    // 1日の時刻を0～1に正規化する。
    const float normalized_time = environment_cb_->GetData()->time_of_day / kHoursPerDay;

    // 0～1の時刻を0～2πの角度に変換し、開始位置を調整する。
    const float angle = normalized_time * XM_2PI - XM_PI * 0.5f;

    // 角度から太陽の方向ベクトルを求める。
    return {-std::cos(angle), -std::sin(angle), 0.0f};
}

// GetCloudWindOffset ----------------------------------------------
// 風によって移動した雲のオフセットを取得する。
const DirectX::XMFLOAT2& EnvironmentSystem::GetCloudWindOffset() const
{
    return cloud_wind_offset_;
}

// SetTimeOfDay ----------------------------------------------------
// 時刻を設定し、太陽や月の方向・光の強さを更新する。
void EnvironmentSystem::SetTimeOfDay(float value)
{
    if (!environment_cb_)
        return;

    // 24時間を超える値を折り返し、0～24時間の範囲に収める。
    value = std::fmod(value + kHoursPerDay, kHoursPerDay);
    environment_cb_->GetData()->time_of_day = value;

    UpdateConstants();
}

// SetWeather ------------------------------------------------------
// 天候プリセットを切り替え、目標となる天候設定を変更する。
// 手動設定を解除し、以降はプリセットの値へ補間されるようにする。
void EnvironmentSystem::SetWeather(WeatherType weather)
{
    const size_t index = static_cast<size_t>(weather);

    // 配列の範囲外の天候が指定された場合は何もしない。
    if (index >= std::size(kWeatherTable))
        return;

    weather_ = weather;
    target_settings_ = kWeatherTable[index];
    manual_overrides_ = {};
}

// SetWindDirection -----------------------------------------------
// 風向きを設定する。
// ベクトルを正規化して、長さではなく方向だけを保持する。
void EnvironmentSystem::SetWindDirection(const DirectX::XMFLOAT2& direction)
{
    if (!environment_cb_)
        return;

    environment_cb_->GetData()->wind_direction = NormalizeWindDirection(direction);
}

// SetWindSpeed ----------------------------------------------------
// 風速を設定する。マイナス値は0に制限する。
// 手動設定として扱い、天候プリセットによる自動補間を停止する。
void EnvironmentSystem::SetWindSpeed(float speed)
{
    if (!environment_cb_)
        return;

    environment_cb_->GetData()->wind_speed = std::max(speed, 0.0f);
    manual_overrides_.wind_speed = true;
}

// SetTimeScale ----------------------------------------------------
// 時間の進む速さを設定する。マイナス値は0に制限する。
void EnvironmentSystem::SetTimeScale(float scale)
{
    time_scale_ = std::max(scale, 0.0f);
}

// SetWeatherTransitionSpeed ---------------------------------------
// 天候が目標設定へ近づく速さを設定する。
void EnvironmentSystem::SetWeatherTransitionSpeed(float speed)
{
    weather_transition_speed_ = std::max(speed, 0.0f);
}
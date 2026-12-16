#include "wave_settings.h"

#include <algorithm>
#include <cmath>

#include "demo/environment_system/environment_system.h"

namespace
{
    // JONSWAPスペクトルのAlpha（エネルギー係数）計算用の経験的定数
    constexpr float kJonswapAlphaCoefficient = 0.076f; // 係数
    constexpr float kJonswapAlphaExponent = -0.22f;    // 吹送距離・風速に対する依存性
    
    // JONSWAPスペクトルのピーク周波数計算用の経験的定数
    constexpr float kJonswapPeakFrequencyCoefficient = 22.0f; // 係数
    constexpr float kJonswapPeakFrequencyExponent = -0.33f;   // 吹送距離・風速に対する依存性
} // namespace

WaveSettings::WaveSettings(ID3D11Device* device, ID3D11DeviceContext* immediate_context)
{
    wave_cb_ = std::make_unique<ConstantBuffer<WaveSettingsCB>>(device);    

    InitializeWaveSettings();
    InitializeSpectrumSettings();

    UpdateConstants(immediate_context);
}

WaveSettings::~WaveSettings() = default;

void WaveSettings::InitializeWaveSettings()
{
    // GUIからFFTを変える際に８の倍数である必要があるため、
    // 扱いやすい32の倍数でサイズプリセットを用意
    for (int i = 0; i < kMaxFFTPriset; ++i)
    {
        fft_options_[i] = 32 * (1 << i);
    }

    wave_cb_->GetData()->fft_size = fft_options_[current_fft_];
}

void WaveSettings::InitializeSpectrumSettings()
{
#if _DEBUG
    ApplyPreset(WavePreset::Default);
#else
    sea_state_ = 0.3f;
    ApplySeaState(sea_state_);
#endif
}

float WaveSettings::DirectionToAngleDeg(
    const DirectX::XMFLOAT2& dir)
{
    float angle = DirectX::XMConvertToDegrees(
        std::atan2(dir.x, dir.y));

    if (angle < 0.0f)
    {
        angle += 360.0f;
    }

    return angle;
}

SpectrumProfile WaveSettings::LerpProfile(
    const SpectrumProfile& a,
    const SpectrumProfile& b,
    float t)
{
    SpectrumProfile p{};

    p.scale = std::lerp(a.scale, b.scale, t);

    // Fetchは対数補間
    p.fetch = std::exp(std::lerp(
        std::log(a.fetch),
        std::log(b.fetch),
        t));

    p.spread_blend = std::lerp(a.spread_blend, b.spread_blend, t);
    p.swell = std::lerp(a.swell, b.swell, t);
    p.peak_enhancement = std::lerp(a.peak_enhancement, b.peak_enhancement, t);
    p.short_waves_fade = std::lerp(a.short_waves_fade, b.short_waves_fade, t);

    return p;
}

void WaveSettings::ApplySeaState(float value)
{
    sea_state_ = std::clamp(value, 0.0f, 1.0f);

    constexpr SpectrumProfile kCalmLocal =
        {
            0.015f,
            50000.0f,
            0.95f,
            0.25f,
            2.0f,
            0.8f};

    constexpr SpectrumProfile kStormLocal =
        {
            0.15f,
            1000000.0f,
            0.5f,
            0.3f,
            6.0f,
            0.25f};

    constexpr SpectrumProfile kCalmSwell =
        {
            0.002f,
            100000.0f,
            0.95f,
            1.0f,
            1.0f,
            0.05f};

    constexpr SpectrumProfile kStormSwell =
        {
            0.08f,
            1500000.0f,
            0.35f,
            1.0f,
            4.0f,
            0.15f};

    local_profile_ = LerpProfile(
        kCalmLocal,
        kStormLocal,
        sea_state_);

    swell_profile_ = LerpProfile(
        kCalmSwell,
        kStormSwell,
        sea_state_);

    spectrum_dirty_ = true;
}

void WaveSettings::ApplyPreset(WavePreset preset)
{
    preset_ = preset;

    switch (preset)
    {
    case WavePreset::Default:
        // 標準的な波の構成
        local_profile_ = {0.05f, 100000.0f, 0.8f, 0.3f, 3.3f, 0.5f};

        swell_profile_ = {0.02f, 300000.0f, 0.6f, 1.0f, 1.5f, 0.1f};
        break;

    case WavePreset::ShortWaves:
        // 短い波を中心とした構成
        local_profile_ = {0.08f, 30000.0f, 0.85f, 0.2f, 3.3f, 0.25f};

        swell_profile_ = {0.005f, 100000.0f, 0.8f, 0.8f, 1.5f, 0.05f};
        break;

    case WavePreset::LongWaves:
        // 長いうねりを中心とした構成
        local_profile_ = {0.015f, 50000.0f, 0.95f, 0.2f, 2.0f, 0.8f};

        swell_profile_ = {0.08f, 1500000.0f, 0.35f, 1.0f, 4.0f, 0.15f};
        break;

    case WavePreset::MixedWaves:
        // 短い波と長いうねりを組み合わせた構成
        local_profile_ = {0.08f, 100000.0f, 0.7f, 0.4f, 4.0f, 0.35f};

        swell_profile_ = {0.06f, 1000000.0f, 0.45f, 1.0f, 3.0f, 0.1f};
        break;
    }

    spectrum_dirty_ = true;
}

void WaveSettings::FillSpectrumSettings(const SpectrumProfile& src, SpectrumParameters& dst)
{
    constexpr float gravity = 9.81f;

    dst.scale = src.scale;
    dst.angle = DirectX::XMConvertToRadians(wind_angle_);
    dst.spread_blend = src.spread_blend;
    dst.swell = std::clamp(src.swell, 0.01f, 1.0f);

    dst.alpha = JonswapAlpha(gravity, src.fetch, wind_speed_);    
    dst.peak_omega = JonswapPeakFrequency(gravity, src.fetch, wind_speed_);    

    dst.gamma = src.peak_enhancement;
    dst.short_waves_fade = src.short_waves_fade;
}

float WaveSettings::JonswapAlpha(float g, float fetch, float wind_speed)
{   
    // 吹奏距離と風速が0ならないように制御(分母が0にならないように)
    fetch = std::max(fetch, 1.0f);
    wind_speed = std::max(wind_speed, 0.1f);

    // 波のエネルギー量を決める係数を求める
    return kJonswapAlphaCoefficient * powf(g * fetch / (wind_speed * wind_speed), kJonswapAlphaExponent);
}

float WaveSettings::JonswapPeakFrequency(float g, float fetch, float wind_speed)
{
    // 吹奏距離と風速が0ならないように制御(分母が0にならないように)
    fetch = std::max(fetch, 1.0f);
    wind_speed = std::max(wind_speed, 0.1f);

    // ピーク周波数を求める
    return kJonswapPeakFrequencyCoefficient * powf(wind_speed * fetch / (g * g), kJonswapPeakFrequencyExponent);
}

void WaveSettings::Update(EnvironmentSystem* env)
{
    if (!env)
        return;

    // 風速から海況を決定    
    constexpr float kStormWindSpeed = 15.0f;

    const float wind_speed = env->GetWindSpeed();
    const float target_sea_state = std::clamp(wind_speed / kStormWindSpeed, 0.0f, 1.0f);

    if (std::abs(target_sea_state - sea_state_) > 0.001f)
    {
        ApplySeaState(target_sea_state);
    }

    // 風向・風速の更新
    const float angle = DirectionToAngleDeg(env->GetWindDirection());
    const float angle_diff = std::remainder(angle - wind_angle_, 360.0f);

    if (std::abs(angle_diff) > 0.001f ||
        std::abs(wind_speed - wind_speed_) > 0.001f)
    {
        wind_angle_ = angle;
        wind_speed_ = wind_speed;
        spectrum_dirty_ = true;
    }
}

std::vector<SpectrumParameters> WaveSettings::BuildSpectrum()
{
    std::vector<SpectrumParameters> spectra;

    SpectrumParameters local{};
    FillSpectrumSettings(local_profile_, local);
    spectra.push_back(local);

    if (swell_profile_.scale > 0.0f)
    {
        SpectrumParameters swell{};
        FillSpectrumSettings(swell_profile_, swell);
        spectra.push_back(swell);
    }

    return spectra;
}

void WaveSettings::UpdateConstants(ID3D11DeviceContext* immediate_context)
{  
    wave_cb_->UpdateBuffer(immediate_context, OCEAN_WAVE_CB_SLOT);    
}

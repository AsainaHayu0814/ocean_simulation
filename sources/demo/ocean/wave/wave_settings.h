#ifndef WAVE_SETTINGS_H_
#define WAVE_SETTINGS_H_

#include <DirectXMath.h>
#include <memory>
#include <vector>

#include "imgui.h"
#include "engine/resource/buffer/constants_buffer.h"

class EnvironmentSystem;
class WaveSettingsGUI;

struct alignas(16) WaveSettingsCB
{
    //==============================================================
    // 海面の基本色
    //==============================================================

    DirectX::XMFLOAT4 sea_color = {3.0f / 256, 5.0f / 256, 7.0f / 256, 1.0f};

    DirectX::XMFLOAT4 absorption_color = {25.0f / 256, 16.0f / 256, 16.0f / 256, 1.0f};

    DirectX::XMFLOAT4 foam_color = {1, 1, 1, 1};

    //==============================================================
    // 水面表現
    //==============================================================

    float water_refraction_strength = 0.03f;
    float water_depth_fade_strength = 2.0f;
    float sea_depth = 200.0f;
    float lambda = 1.0f;

    // SSS
    DirectX::XMFLOAT4 sss_color = {0.2f, 0.4f, 0.6f, 1.0f};

    float sss_base = 0.15f;
    float sss_strength = 0.1f;
    float sss_scale = 32.0f;
    float water_pad1__ = 0.0f;

    //==============================================================
    // 泡
    //==============================================================

    float foam_bias = 2.75f;
    float foam_scale = 2.2f;
    float foam_fade = 1.0f;
    float foam_pad__ = 0.0f;

    DirectX::XMFLOAT2 shore_foam_depth_range = {0.2f, 1.3f};
    DirectX::XMFLOAT2 shore_foam_fade_range = {100.0f, 180.0f};

    float shore_foam_noise_scale = 5.0f;
    float shore_foam_large_noise_scale = 0.25f;
    DirectX::XMFLOAT2 shore_foam_scroll_speed = {0.4f, 0.28f};

    //==============================================================
    // カスケード・LOD
    //==============================================================

    float lod_scale = 10.0f;
    int cascade_index = 0;
    int lod_pad__[2] = {};

    int length_scale[3] = {250, 17, 5};
    float cutoff_high = 0.0f;
    float cutoff_low = 0.0f;

    //==============================================================
    // FFT制御
    //==============================================================

    UINT fft_size = 0;
    UINT fft_stage = 0;
    UINT ping_pong = 0;
    float fft_pad__ = 0.0f;

    //==============================================================
    // 表示切り替え
    //==============================================================

    float enable_refraction = 1.0f;
    float enable_sss = 1.0f;
    float enable_foam = 1.0f;
};

static_assert(sizeof(WaveSettingsCB) == 208);

struct SpectrumProfile
{
    float scale;
    float fetch;
    float spread_blend;
    float swell;
    float peak_enhancement;
    float short_waves_fade;
};

struct SpectrumParameters
{
    float scale;

    float angle;
    float spread_blend;
    float swell;

    float alpha;
    float peak_omega;
    float gamma;

    float short_waves_fade;
};

enum class WavePreset
{
    Default,
    ShortWaves,
    LongWaves,
    MixedWaves
};

class WaveSettings
{
    friend class WaveSettingsGUI;

public:
    WaveSettings(
        ID3D11Device* device,
        ID3D11DeviceContext* immediate_context);

    ~WaveSettings();

    void Update(EnvironmentSystem* environment_system);
    void UpdateConstants(ID3D11DeviceContext* immediate_context);

    ConstantBuffer<WaveSettingsCB>& GetCB()
    {
        return *wave_cb_;
    }

    WaveSettingsCB* GetData() const
    {
        return wave_cb_->GetData();
    }

    bool IsSpectrumDirty() const
    {
        return spectrum_dirty_;
    }

    bool IsFullRebuildDirty() const
    {
        return full_rebuild_dirty_;
    }

    void SetSpectrumDirty()
    {
        spectrum_dirty_ = true;
    }

    void SetFullRebuildDirty()
    {
        full_rebuild_dirty_ = true;
    }

    void ClearSpectrumDirty()
    {
        spectrum_dirty_ = false;
    }

    void ClearFullRebuildDirty()
    {
        full_rebuild_dirty_ = false;
    }

    std::vector<SpectrumParameters> BuildSpectrum();

private:
    // 波パラメータの初期化
    void InitializeWaveSettings();
    // 波スペクトルの初期化
    void InitializeSpectrumSettings();

    // GUIのプリセットを適用する関数
    void ApplyPreset(WavePreset preset);
    // GUIで変更したパラメータを適用する関数
    void ApplySeaState(float value);

    // 風向きを方向から角度に変える関数
    // スペクトルデータとして送るのに使用
    static float DirectionToAngleDeg(const DirectX::XMFLOAT2& dir);
    // スペクトルデータの変更を徐々に適用
    static SpectrumProfile LerpProfile(const SpectrumProfile& a, const SpectrumProfile& b, float t);

    // 波スペクトルの設定を適用する関数
    void FillSpectrumSettings(
        const SpectrumProfile& src,
        SpectrumParameters& dst);

    // 波のエネルギー量を決める係数を計算する関数
    float JonswapAlpha(float g, float fetch, float wind_speed);          // g:重力、fetch:吹送距離、wind_speed:風速
    float JonswapPeakFrequency(float g, float fetch, float wind_speed);  // g:重力、fetch:吹送距離、wind_speed:風速

private:
    SpectrumProfile local_profile_{};
    SpectrumProfile swell_profile_{};

    float wind_angle_ = 0.0f;
    float wind_speed_ = 0.0f;

    float sea_state_ = 0.5f;    

    std::unique_ptr<ConstantBuffer<WaveSettingsCB>> wave_cb_{};

    WavePreset preset_ = WavePreset::Default;

    bool spectrum_dirty_ = true;
    bool full_rebuild_dirty_ = true;

    int current_fft_ = 3;

    static constexpr int kMaxFFTPriset = 6;
    int fft_options_[kMaxFFTPriset]{};
};

#endif // WAVE_SETTINGS_H_

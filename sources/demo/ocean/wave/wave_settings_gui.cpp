
#include "wave_settings_gui.h"
#include "engine/system/utility/imgui_helper.h"

#include <imgui.h>

using namespace ImGuiHelper;

WaveSettingsGUI::WaveSettingsGUI(WaveSettings& settings)
    : settings_(settings)
{
}

void WaveSettingsGUI::DrawGUI()
{
    if (ImGui::TreeNodeEx(L("Spectrum", "波の設定"), ImGuiTreeNodeFlags_DefaultOpen))
    {

#ifndef _DEBUG
        ImGui::Checkbox(L("Advanced Settings", "詳細設定"), &use_advanced_wave_settings_);
#endif

        DrawSpectrumGUI();
        ImGui::Separator();
        DrawOceanGUI();

        ImGui::TreePop();
    }
}

bool WaveSettingsGUI::DrawCheckbox(const char* label, float& value)
{
    bool enabled = value != 0.0f;

    if (ImGui::Checkbox(label, &enabled))
    {
        value = enabled ? 1.0f : 0.0f;
        return true;
    }

    return false;
}

// Ocean
void WaveSettingsGUI::DrawOceanGUI()
{
    DrawSimulationGUI();
    DrawRenderingGUI();

#ifndef _DEBUG
    if (!use_advanced_wave_settings_)
        return;
#endif

    DrawLightingGUI();
    DrawFoamGUI();
}

// Simulation
void WaveSettingsGUI::DrawSimulationGUI()
{
    auto* data = settings_.wave_cb_->GetData();

    ImGui::SeparatorText(L("Simulation", "シミュレーション"));

    if (ImGui::Combo(L("FFT Size", "FFTサイズ"), &settings_.current_fft_,
                     "32\0"
                     "64\0"
                     "128\0"
                     "256\0"
                     "512\0"
                     "1024\0"))
    {
        data->fft_size = settings_.fft_options_[settings_.current_fft_];
        settings_.full_rebuild_dirty_ = true;
    }

    bool changed = false;

    ImGui::SliderFloat(L("LOD Scale", "LODスケール"), &data->lod_scale, 0.0f, 10.0f);
    if (ImGui::SliderFloat(L("Depth", "水深"), &data->sea_depth, 0.001f, 300.0f))
    {
        settings_.spectrum_dirty_ = true;
    }
    ImGui::SliderFloat(L("Lambda", "波頭の押出し量"), &data->lambda, 0.0f, 2.0f);

    changed |= ImGui::SliderInt(L("Length Scale 0", "波長スケール 0"), &data->length_scale[0], data->length_scale[1] + 1, 500);
    changed |= ImGui::SliderInt(L("Length Scale 1", "波長スケール 1"), &data->length_scale[1], data->length_scale[2] + 1, data->length_scale[0] - 1);
    changed |= ImGui::SliderInt(L("Length Scale 2", "波長スケール 2"), &data->length_scale[2], 1, data->length_scale[1] - 1);

    if (changed)
        settings_.full_rebuild_dirty_ = true;
}

// Rendering
void WaveSettingsGUI::DrawRenderingGUI()
{
    auto* data = settings_.wave_cb_->GetData();

#ifdef _DEBUG
    ImGui::SeparatorText(L("Ocean", "海"));

    ImGui::ColorEdit4(L("Ocean Color", "海色"), &data->sea_color.x);

    DrawRefractionGUI();

#else
    ImGui::SeparatorText(L("Ocean", "海"));

    ImGui::ColorEdit4(L("Ocean Color", "海色"), &data->sea_color.x);        

    DrawRefractionGUI();
#endif
}

// Refraction
void WaveSettingsGUI::DrawRefractionGUI()
{
    auto* data = settings_.wave_cb_->GetData();
    const bool advanced = use_advanced_wave_settings_;

    ImGui::SeparatorText(L("Refraction", "屈折"));

    DrawCheckbox(L("Use Refraction", "屈折を使用"), data->enable_refraction);

    ImGui::BeginDisabled(data->enable_refraction == 0.0f);

    ImGui::SliderFloat(L("Strength", "屈折の強度"), &data->water_refraction_strength, 0.0f,
#ifdef _DEBUG
                       1.0f
#else
                       advanced ? 1.0f : 0.2f
#endif
    );

#if !defined(_DEBUG)
    if (advanced)
#endif
    {
        ImGui::SliderFloat(L("Depth Fade", "深度フェード"), &data->water_depth_fade_strength, 1.0f, 5.0f);
        ImGui::ColorEdit3(L("Absorption", "吸収色"), &data->absorption_color.x);
    }

    ImGui::EndDisabled();
}

//==============================================================
// Lighting
//==============================================================

void WaveSettingsGUI::DrawLightingGUI()
{
    auto* data = settings_.wave_cb_->GetData();

    ImGui::SeparatorText(L("Lighting", "透過散乱"));
    
    DrawCheckbox(L("Use SSS", "透過散乱を使用"), data->enable_sss);
    ImGui::ColorEdit3(L("SSS Color", "散乱色"), &data->sss_color.x);
    ImGui::SliderFloat(L("SSS Base", "基本明度"), &data->sss_base, 0.0f, 1.0f);
    ImGui::SliderFloat(L("SSS Scale", "散乱範囲"), &data->sss_scale, 0.0f, 50.0f);
    ImGui::SliderFloat(L("SSS Strength", "散乱強度"), &data->sss_strength, 0.0f, 1.0f);
}

//==============================================================
// Foam
//==============================================================

void WaveSettingsGUI::DrawFoamGUI()
{
    auto* data = settings_.wave_cb_->GetData();

    ImGui::SeparatorText(L("Foam", "白波"));

    DrawCheckbox(L("Use Foam", "白波を使用"), data->enable_foam);
    ImGui::BeginDisabled(data->enable_foam == 0.0f);

    ImGui::ColorEdit3(L("Foam Color", "白波色"), &data->foam_color.x);
    ImGui::SliderFloat(L("Foam Bias", "発生しやすさ"), &data->foam_bias, 0.0f, 7.0f);
    ImGui::SliderFloat(L("Foam Scale", "白波量"), &data->foam_scale, 0.0f, 20.0f);

    // 岸泡
    if (ImGui::TreeNodeEx(L("Shore Foam", "岸泡"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloatRange2(L("Water Depth", "発生水深"), &data->shore_foam_depth_range.x,
                               &data->shore_foam_depth_range.y, 0.05f, 0.0f, 10.0f);

        ImGui::DragFloatRange2(L("Distance Fade", "描画距離"), &data->shore_foam_fade_range.x,
                               &data->shore_foam_fade_range.y, 1.0f, 0.0f, 500.0f);
        ImGui::SliderFloat(L("Noise Scale", "ノイズスケール"), &data->shore_foam_noise_scale, 0.01f, 5.0f);

        ImGui::SliderFloat(L("Large Noise Scale", "大ノイズスケール"), &data->shore_foam_large_noise_scale, 0.01f, 1.0f);

        ImGui::SliderFloat2(L("Scroll Speed", "スクロール速度"), &data->shore_foam_scroll_speed.x, 0.0f, 0.5f);

        ImGui::TreePop();
    }

    ImGui::EndDisabled();
}

// Spectrum
void WaveSettingsGUI::DrawSpectrumGUI()
{
    bool changed = false;

    // Presets
    if (ImGui::Button(L("Default", "標準")))
        settings_.ApplyPreset(WavePreset::Default);
    ImGui::SameLine();
    if (ImGui::Button(L("Short Waves", "短波")))
        settings_.ApplyPreset(WavePreset::ShortWaves);
    ImGui::SameLine();
    if (ImGui::Button(L("Long Waves", "長波")))
        settings_.ApplyPreset(WavePreset::LongWaves);
    ImGui::SameLine();
    if (ImGui::Button(L("Mixed Waves", "複合波")))
        settings_.ApplyPreset(WavePreset::MixedWaves);

    ImGui::Separator();

#ifndef _DEBUG
    if (use_advanced_wave_settings_)
#endif
    {
        ImGui::SeparatorText(L("Local Waves", "遠くで発生した波"));
        ImGui::PushID("LocalWaves");
        changed |= DrawSpectrumProfileGUI(settings_.local_profile_);
        ImGui::PopID();

        ImGui::SeparatorText(L("Swell Waves", "近くで発生した波"));
        ImGui::PushID("SwellWaves");
        changed |= DrawSpectrumProfileGUI(settings_.swell_profile_);
        ImGui::PopID();
    }

    if (changed)
        settings_.spectrum_dirty_ = true;
}

// Spectrum Profile
bool WaveSettingsGUI::DrawSpectrumProfileGUI(SpectrumProfile& profile)
{
    bool changed = false;

    changed |= ImGui::SliderFloat(L("Scale", "波の強さ"), &profile.scale, 0.001f, 1.0f);
    changed |= ImGui::SliderFloat(L("Fetch", "フェッチ"), &profile.fetch, 1000.0f, 100000.0f);

    changed |= ImGui::SliderFloat(L("Spread", "拡散"), &profile.spread_blend, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat(L("Swell", "うねり"), &profile.swell, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat(L("Gamma", "ガンマ"), &profile.peak_enhancement, 1.0f, 10.0f);
    changed |= ImGui::SliderFloat(L("Short Fade", "短波フェード"), &profile.short_waves_fade, 0.0f, 1.0f);

    return changed;
}

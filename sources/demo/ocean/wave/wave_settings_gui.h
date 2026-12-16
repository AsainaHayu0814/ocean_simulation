#ifndef WAVE_SETTINGS_GUI_H_
#define WAVE_SETTINGS_GUI_H_

#include "wave_settings.h"

class WaveSettingsGUI
{
public:
    explicit WaveSettingsGUI(WaveSettings& settings);

    void DrawGUI();

private:
    bool DrawCheckbox(
        const char* label,
        float& value);

    void DrawSimulationGUI();
    void DrawOceanGUI();

    void DrawRenderingGUI();
    void DrawRefractionGUI();
    void DrawLightingGUI();
    void DrawFoamGUI();

    void DrawSpectrumGUI();

    bool DrawSpectrumProfileGUI(SpectrumProfile& profile);

private:
    WaveSettings& settings_;

    bool use_advanced_wave_settings_ = false;
};

#endif // WAVE_SETTINGS_GUI_H_

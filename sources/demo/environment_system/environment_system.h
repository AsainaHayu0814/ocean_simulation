#ifndef ENVIRONMENT_SYSTEM_H_
#define ENVIRONMENT_SYSTEM_H_

#include <DirectXMath.h>
#include <memory>
#include <d3d11.h>

#include "engine/system/utility/d3d11_helper.h"
#include "engine/editor/ieditor_inspectable.h"

template <typename T>
class ConstantBuffer;

class ComputeParticleSystem;
struct RenderContext;

class EnvironmentSystem : public IEditorInspectable
{
public:
    enum class WeatherType
    {
        CLEAR,
        SUNNY,
        CLOUDY,
        DRIZZLE,
        RAIN,
        HEAVY_RAIN,
        STORM
    };

    struct EnvironmentConstants
    {
        DirectX::XMFLOAT4 sky_sunset_tint_and_unused;
        DirectX::XMFLOAT4 sky_twilight_tint_and_width;
        DirectX::XMFLOAT4 sky_overcast_color_and_darken;
        DirectX::XMFLOAT4 sky_overcast_dusk_and_turbid;
        DirectX::XMFLOAT3 sun_direction;
        float sun_intensity;
        DirectX::XMFLOAT3 moon_direction;
        float moon_intensity;
        DirectX::XMFLOAT4 sun_color;
        DirectX::XMFLOAT4 moon_color;
        float time_of_day;
        float weather_blend;
        float cloud_coverage_scale;
        float cloud_density;
        float rain_cloud_absorption_scale;
        float fog_amount;
        DirectX::XMFLOAT2 wind_direction;
        float wind_speed;
        float wind_gust_factor;
        float ibl_diffuse_intensity;
        float ibl_specular_intensity;
        float wind_time; // 植生の揺れ用の時間 (風が強いほど速く進む)
        float wind_padding_[3];
    };

private:
    static constexpr float kFogAmountMax = 0.01f;

    struct WeatherSettings
    {
        float cloud_coverage;
        float cloud_density;
        float rain_amount;
        float fog_amount;
        float wind_gust_factor;
        float lightning_intensity;
        float wind_speed;
        float wave_intensity;
    };

    static constexpr WeatherSettings kWeatherTable[] =
        {
            {0.02f, 0.8f, 0.002f, 0.0000f,               0.1f, 0.0f, 2.0f, 0.10f},
            {0.12f, 0.9f, 0.002f, 0.0000f,               0.1f, 0.0f, 3.0f, 0.15f},
            {0.40f, 1.5f, 0.002f, kFogAmountMax * 0.10f, 0.2f, 0.0f, 5.0f, 0.30f},
            {0.45f, 2.0f, 0.250f, kFogAmountMax * 0.15f, 0.3f, 0.0f, 7.0f, 0.45f},
            {0.60f, 2.0f, 0.550f, kFogAmountMax * 0.30f, 0.4f, 0.0f, 9.0f, 0.65f},
            {0.75f, 2.4f, 0.800f, kFogAmountMax * 0.50f, 0.6f, 0.0f, 12.0f, 0.85f},
            {0.90f, 3.0f, 1.000f, kFogAmountMax,         0.9f, 1.0f, 16.0f, 1.00f}};

public:
    void Update(float elapsed_time, const DirectX::XMFLOAT3& camera_position);
    void UpdateConstants();
    void UpdateRainParticles(float elapsed_time, const DirectX::XMFLOAT3& camera_position);
    void Render(const RenderContext& rc);
    void DrawGUI();

    void DrawDemoGUI() override;

    const EnvironmentConstants& GetConstants() const;
    float GetTimeOfDay() const;
    float GetTimeNormalized() const;
    WeatherType GetWeather() const;
    const DirectX::XMFLOAT2& GetWindDirection() const;
    float GetWindSpeed() const;
    float GetFogAmount() const;
    float GetCloudCoverage() const;
    float GetCloudDensity() const;
    float GetRainAmount() const;
    float GetRainRadius() const;
    float GetRainDropsPerSecond() const;
    float GetRainDensity() const;
    float GetRainIntensity() const;
    bool IsRaining() const;

    float GetTimeScale() const;
    DirectX::XMFLOAT3 GetSunDirection() const;
    const DirectX::XMFLOAT2& GetCloudWindOffset() const;

    void SetTimeOfDay(float value);
    void SetWeather(WeatherType weather);
    void SetWindDirection(const DirectX::XMFLOAT2& direction);
    void SetWindSpeed(float speed);
    void SetTimeScale(float scale);
    void SetWeatherTransitionSpeed(float speed);

    EnvironmentSystem();
    ~EnvironmentSystem();

    void Finalize();

    const char* GetInspectorName() const override
    {
        return "Environment System";
    }

    void DrawInspector() override
    {
        DrawGUI();
    }

private:
    void CreateRippleTexture(ID3D11DeviceContext* immediate_context);
    void GenerateRippleFrames(ID3D11DeviceContext* immediate_context);

    std::unique_ptr<ConstantBuffer<EnvironmentConstants>> environment_cb_;

    static constexpr int kRippleTextureSize = 512;
    static constexpr int kThreadGroupSize = 8;

    D3D11Helper::Texture2DResource ripple_texture_resource_;

    std::unique_ptr<ComputeParticleSystem> rain_particles_;
    bool rain_initialized_ = false;

    float time_scale_ = 60.0f;
    WeatherType weather_ = WeatherType::SUNNY;
    WeatherSettings target_settings_{};

    struct ManualOverrides
    {
        bool cloud_coverage = false;
        bool cloud_density = false;
        bool rain_amount = false;
        bool fog_amount = false;
        bool wind_speed = false;
        bool wind_gust_factor = false;
        bool wave_intensity = false;
    } manual_overrides_{};

    float weather_quality_ = 1.0f;
    DirectX::XMFLOAT2 cloud_wind_offset_ = {0.0f, 0.0f};
    float weather_transition_speed_ = 0.6f;    
    float rain_radius_ = 300.0f;
    float rain_max_drops_per_second_ = 6000.0f;
    float rain_emit_accumulator_ = 0.0f;
    float rain_start_threshold_ = 0.15f;
};

#endif // ENVIRONMENT_SYSTEM_H_

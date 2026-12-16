#ifndef VOLUMETRIC_CLOUDSCAPES_H_
#define VOLUMETRIC_CLOUDSCAPES_H_

#include "engine/resource/buffer/constants_buffer.h"

#include "engine/renderer/fullscreen_quad.h"
#include "demo/posteffects/posteffect.h"
#include "demo/posteffects/temporal_accumulator/temporal_accumulator.h"

#define HIGH_FREQ_WORLEY_DIMENSIONS 32
#define HIGH_FREQ_WORLEY_NUMTHREADS 8
#define LOW_FREQ_PERLIN_WORLEY_DIMENSIONS 128
#define LOW_FREQ_PERLIN_WORLEY_NUMTHREADS 8

class EnvironmentSystem;

//----------------------------------------------------------
// レイマーチングと時間蓄積を用いてボリューメトリッククラウドを描画する
//----------------------------------------------------------
class VolumetricCloudscapes : public PostEffect
{
  public:
    // ボリューメトリッククラウドの描画に必要なリソースを作成する
    VolumetricCloudscapes(ID3D11Device* device, UINT width, UINT height, EnvironmentSystem* environment_system);
    ~VolumetricCloudscapes();

    // コピー・ムーブを禁止する
    VolumetricCloudscapes(const VolumetricCloudscapes& rhs) = delete;
    VolumetricCloudscapes& operator=(const VolumetricCloudscapes& rhs) = delete;
    VolumetricCloudscapes(VolumetricCloudscapes&&) noexcept = delete;
    VolumetricCloudscapes& operator=(VolumetricCloudscapes&&) noexcept = delete;

    // 3Dノイズテクスチャを生成する
    void CreateNoiseTextures(ID3D11Device* device);

    // ボリューメトリッククラウドを描画する
    void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) override;

    // 雲の描画設定GUIを表示する
    void DrawGUI() override;

  private:
    // 天候に応じて雲の描画パラメータを調整する
    void SetWeatherParameters(float cloud_coverage, float cloud_density, float rain_amount);

  private:
    // 雲の描画に使用する定数データ
    struct CloudConstants
    {
        DirectX::XMFLOAT4 cloud_light_color = {1.00f, 1.00f, 1.00f, 1.0f}; // 雲の明色
        DirectX::XMFLOAT4 cloud_dark_color = {0.55f, 0.60f, 0.70f, 1.0f};  // 雲の暗色

        float cloud_brightness = 1.0f; // 雲の明るさ
        float cloud_absorption = 1.0f; // 光の吸収量

        DirectX::XMFLOAT2 cloud_altitudes_min_max = {6001500.0f, 6004000.0f}; // 雲の下端と上端の高度

        float density_scale = 0.05f;   // 雲の密度スケール
        float cloud_type_scale = 1.0f; // 雲の形状スケール

        float earth_radius = 6000000.0f;                             // 地球の半径
        float horizon_distance_scale = 1.0f;                         // 地平線までの距離スケール
        float low_frequency_perlin_worley_sampling_scale = 0.00008f; // 低周波ノイズのサンプリングスケール
        float high_frequency_worley_sampling_scale = 0.001f;         // 高周波ノイズのサンプリングスケール

        float cloud_density_long_distance_scale = 18.0f; // 遠距離の雲密度スケール
        int enable_powdered_sugar_efffect = 0;           // パウダー効果の有効・無効

        int ray_marching_steps = 128;    // レイマーチングのステップ数
        int auto_ray_marching_steps = 0; // ステップ数の自動調整

        // EnvironmentSystem で積算した風の移動量
        DirectX::XMFLOAT2 cloud_wind_offset = {0.0f, 0.0f};
    };
    CHECK_CBUFFER(CloudConstants);

  private:
    std::unique_ptr<ConstantBuffer<CloudConstants>> cloud_cb_; // 雲の描画パラメータ用定数バッファ
    std::unique_ptr<TemporalAccumulator> temporal_;            // 時間蓄積を行うクラス
    bool use_taa_ = true;                                      // 時間蓄積の有効・無効

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>
        low_freq_perlin_worley_shader_resource_view;                                        // 低周波Perlin-Worleyノイズ
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> high_freq_worley_shader_resource_view; // 高周波Worleyノイズ

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> weather_shader_resource_view;    // 天候情報テクスチャ
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> curl_noise_shader_resource_view; // Curl Noiseテクスチャ

    std::unique_ptr<FrameBuffer> trace_buffer_;       // レイマーチング結果を保存するフレームバッファ
    EnvironmentSystem* environment_system_ = nullptr; // 環境情報を管理するシステム
};

#endif // VOLUMETRIC_CLOUDSCAPES_H_
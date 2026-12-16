#ifndef EXPONENTIAL_EIGHT_FOG_H_
#define EXPONENTIAL_EIGHT_FOG_H_

#include "demo/posteffects/posteffect.h"
#include "engine/resource/buffer/constants_buffer.h"

class EnvironmentSystem;

class ExponentialHeightFog : public PostEffect
{
  public:
    ExponentialHeightFog(ID3D11Device* device, UINT width, UINT height, EnvironmentSystem* environment_system);
    ~ExponentialHeightFog() override;

    void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) override;

    void DrawGUI() override;

  private:
    struct FogConstants
    {
        DirectX::XMFLOAT4 fog_tint = {0.65f, 0.72f, 0.80f, 0.0f}; // フォグの色味

        float fog_density = 0.0025f;  // フォグの濃度
        float height_fallout = 0.02f; // 高度によるフォグの減衰率
        float fog_height = 0.0f;      // フォグの基準高度
        float start_distance = 50.0f; // フォグが適用され始める距離

        float max_opacity = 0.9f;          // フォグの最大不透明度
        float cutoff_distance = 100000.0f; // フォグを適用する最大距離
        float sky_color_blend = 1.0f;      // 空の色をフォグに反映する強さ
        float horizon_flatten = 0.5f;      // 視線を地平線方向に寄せる強さ
    };
    CHECK_CBUFFER(FogConstants);

    // フォグ用定数バッファ
    std::unique_ptr<ConstantBuffer<FogConstants>> fog_cb_;

    EnvironmentSystem* environment_system_ = nullptr; // フォグの濃度などを取得する環境システム
};

#endif // ! EXPONENTIAL_EIGHT_FOG_H_
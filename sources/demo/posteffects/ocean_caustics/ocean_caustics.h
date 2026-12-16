#ifndef OCEAN_CAUSTICS_H_
#define OCEAN_CAUSTICS_H_

#include <memory>
#include <DirectXMath.h>

#include "demo/posteffects/posteffect.h"
#include "engine/resource/buffer/constants_buffer.h"

template <typename T> class ConstantBuffer;
struct RenderContext;
class FullscreenQuad;

class OceanCaustics : public PostEffect
{
  public:
    OceanCaustics(ID3D11Device* device, uint32_t width, uint32_t height);
    ~OceanCaustics() override;

    OceanCaustics(const OceanCaustics&) = delete;
    OceanCaustics& operator=(const OceanCaustics&) = delete;
    OceanCaustics(OceanCaustics&&) noexcept = delete;
    OceanCaustics& operator=(OceanCaustics&&) noexcept = delete;

    void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) override;
    void DrawGUI() override;

  private:
    struct CausticsConstants
    {
        // コースティクスの色と全体の強度
        DirectX::XMFLOAT3 caustics_color{155.0f / 255.0f, 210.0f / 255.0f, 210.0f / 255.0f};
        float intensity = 0.1f;

        // 乱流による集光模様の抽出範囲
        DirectX::XMFLOAT2 turbulence_range{0.75f, 1.0f};

        // 曲率による集光の調整
        float curvature_scale = 1.0f;
        float focus_power = 1.5f;

        // 集光倍率・太陽光の影響・明暗のコントラスト
        float focus_multiplier = 5.0f;
        float sun_power = 2.5f;
        float intensity_power = 2.5f;
        float depth_fade_distance = 20.0f;
    };
    CHECK_CBUFFER(CausticsConstants);

    // コースティクス用定数バッファ
    std::unique_ptr<ConstantBuffer<CausticsConstants>> caustics_cb_;
};

#endif
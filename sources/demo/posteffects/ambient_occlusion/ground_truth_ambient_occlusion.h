#ifndef GROUND_TRUTH_AMBIENT_OCCLUSION_H_
#define GROUND_TRUTH_AMBIENT_OCCLUSION_H_

#include <memory>
#include <cstdint>

#include <d3d11.h>
#include <DirectXMath.h>

#include "demo/posteffects/posteffect.h"
#include "engine/resource/buffer/constants_buffer.h"

class FullscreenQuad;
class FrameBuffer;

template <typename T> class ConstantBuffer;

class GTAO final : public PostEffect
{
  public:

    GTAO(ID3D11Device* device, uint32_t width, uint32_t height);
    ~GTAO() override;

    GTAO(const GTAO&) = delete;
    GTAO& operator=(const GTAO&) = delete;
    GTAO(GTAO&&) noexcept = delete;
    GTAO& operator=(GTAO&&) noexcept = delete;

  public:

    void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) override;
    void DrawGUI() override;

  private:

    struct GroundTruthAmbientOcclusionConstants
    {
     
        float radius = 0.1f;     // AOが影響する範囲の半径       
        float power = 1.0f;      // AOの適用強度

        DirectX::XMFLOAT2 pad__;
    };
    CHECK_CBUFFER(GroundTruthAmbientOcclusionConstants);

    // GTAO用定数バッファ
    std::unique_ptr<ConstantBuffer<GroundTruthAmbientOcclusionConstants>> gtao_cb_;

    std::unique_ptr<FrameBuffer> gtao_buffer_;          // GTAOの計算結果を保存する
    std::unique_ptr<FrameBuffer> gtao_blur_buffer_;     // X方向のブラー結果を保存する
};

#endif
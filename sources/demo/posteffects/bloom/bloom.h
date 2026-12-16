#ifndef BLOOM_H_
#define BLOOM_H_

#include <memory>
#include <cstddef>
#include <cstdint>

#include <d3d11.h>
#include <DirectXMath.h>

#include "demo/posteffects/posteffect.h"
#include "engine/resource/buffer/constants_buffer.h"

class FullscreenQuad;
class FrameBuffer;

template <typename T> class ConstantBuffer;

class Bloom : public PostEffect
{
  public:
    Bloom(ID3D11Device* device, uint32_t width, uint32_t height);
    ~Bloom() override;

    void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) override;
    void DrawGUI() override;

  private:
    struct BloomConstants
    {
        float extraction_threshold = 0.870f; // Bloomの対象として抽出する輝度の閾値
        float intensity = 0.360f;            // 抽出した発光成分を合成するときの強度
        DirectX::XMFLOAT2 pad__;
    };
    CHECK_CBUFFER(BloomConstants);

    // Bloom用定数バッファ
    std::unique_ptr<ConstantBuffer<BloomConstants>> bloom_cb_;

  private:
    std::unique_ptr<FrameBuffer> glow_extraction; // シーンから輝度の高い部分を抽出した結果を保存する

    static constexpr size_t downsampled_count = 6; // ダウンサンプリングの段階数

    // ガウシアンブラーの結果を保存する
    // [0] : ダウンサンプリングの段階
    // [1] : ブラー処理の入出力を切り替えるバッファ
    std::unique_ptr<FrameBuffer> gaussian_blur[downsampled_count][2];
};
#endif
#ifndef TONE_MAPPING_H_
#define TONE_MAPPING_H_

#include <memory>
#include <d3d11.h>
#include "demo/posteffects/posteffect.h"
#include "engine/resource/buffer/constants_buffer.h"

template <typename T> class ConstantBuffer;
struct RenderContext;
class FullscreenQuad;

class ToneMapping : public PostEffect
{
  public:

    ToneMapping(ID3D11Device* device, uint32_t width, uint32_t height);
    ~ToneMapping() override;

    ToneMapping(const ToneMapping&) = delete;
    ToneMapping& operator=(const ToneMapping&) = delete;
    ToneMapping(ToneMapping&&) noexcept = delete;
    ToneMapping& operator=(ToneMapping&&) = delete;

    void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) override;
    void DrawGUI() override;

  private:

    struct ToneMappingConstants
    {
        int tone_map_type = 2; // トーンマッピングの方式
        float exposure = 1.0f; // 露出の調整値
        float gamma = 2.2f;    // ガンマ値
        float padding = 0.0f;  // 定数バッファのアライメント調整用
    };
    CHECK_CBUFFER(ToneMappingConstants);

    std::unique_ptr<ConstantBuffer<ToneMappingConstants>> tonemap_cb_; // トーンマッピング用の定数バッファ
};

#endif // TONE_MAPPING_H_
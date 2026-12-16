#ifndef OCEAN_SCREEN_SPACE_REFLECTION_H_
#define OCEAN_SCREEN_SPACE_REFLECTION_H_

#include <d3d11.h>
#include <DirectXMath.h>
#include <memory>

#include "demo/posteffects/posteffect.h"
#include "engine/resource/buffer/constants_buffer.h"

template <typename T> class ConstantBuffer;
class FrameBuffer;
class FullscreenQuad;
struct RenderContext;
class TemporalAccumulator;

class OceanSSR : public PostEffect
{
public:

    OceanSSR(ID3D11Device* device, uint32_t width, uint32_t height);
    ~OceanSSR() override;

    void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) override;
    void DrawGUI() override;

private:
    struct SSRConstants
    {
        int max_steps = 64;          // レイマーチングの最大探索回数
        float stride = 4.0f;         // レイを進めるステップ幅
        float thickness = 0.05f;     // レイがヒットしたと判定する厚み
        float jitter = 0.2f;         // 探索位置に加えるノイズ量
        float max_distance = 15.0f;  // レイの最大探索距離
        float edge_power = 1.0f;     // 画面端での反射の減衰率
        float distance_power = 1.0f; // 距離による反射の減衰率
        float intensity = 4.0f;      // 反射の強度
        int frame_index = 0;         // 現在のフレーム番号
        float pad__[3] = {};         // 定数バッファのアライメント調整用
    };
    CHECK_CBUFFER(SSRConstants);

    std::unique_ptr<ConstantBuffer<SSRConstants>> ssr_cb_;

    // レイマーチングの結果を保存するフレームバッファ
    std::unique_ptr<FrameBuffer> trace_buffer_;

    // 時間蓄積を行うクラス
    std::unique_ptr<TemporalAccumulator> temporal_;

    bool use_taa_ = true; // 時間蓄積によるノイズ低減を有効にするか
};

#endif
#ifndef DEPTH_OF_FIELD_H_
#define DEPTH_OF_FIELD_H_

#include <memory>
#include <cstdint>

#include "demo/posteffects/posteffect.h"
#include "engine/resource/buffer/constants_buffer.h"

template <typename T> class ConstantBuffer;

class DepthOfField : public PostEffect
{
  public:
    // シェーダーに渡す入力テクスチャのスロット番号
    enum InputSlot
    {
        SCENE_COLOR = 0, // シーンのカラー
        DEPTH,           // シーンの深度

        COUNT // 入力スロットの数
    };

  public:
    DepthOfField(ID3D11Device* device, uint32_t width, uint32_t height);

    ~DepthOfField() override;

    DepthOfField(const DepthOfField&) = delete;
    DepthOfField& operator=(const DepthOfField&) = delete;
    DepthOfField(DepthOfField&&) noexcept = delete;
    DepthOfField& operator=(DepthOfField&&) noexcept = delete;

    void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) override;
    void DrawGUI() override;

  private:

    struct DepthOfFieldConstants
    {
        float focus_distance = 20.0f; // ピントが合う距離
        float focal_length = 100.0f;  // レンズの焦点距離(mm)
        float f_stop = 5.0f;          // F値（絞りの大きさ）

        float blur_amount = 1.0f;               // ぼかしの適用強度
        float sensor_to_pixel_scale = 10000.0f; // センサー上のぼけ量をピクセル単位に変換するスケール
        float max_blur_radius = 12.0f;          // ぼかし半径の最大値

        float near_plane = 0.1f;   // ニアクリップ面までの距離
        float far_plane = 1000.0f; // ファークリップ面までの距離
    };
    CHECK_CBUFFER(DepthOfFieldConstants);

    // 被写界深度用定数バッファ
    std::unique_ptr<ConstantBuffer<DepthOfFieldConstants>> dof_cb_;
};
#endif
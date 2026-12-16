#ifndef POST_EFFECT_H_
#define POST_EFFECT_H_

#include <d3d11.h>
#include <memory>
#include <DirectXMath.h>
#include <imgui.h>

#include "engine/renderer/fullscreen_quad.h"
#include "engine/renderer/render_context.h"
#include "engine/resource/buffer/framebuffer.h"
#include "engine/system/utility/imgui_helper.h"

// ポストエフェクトの共通インターフェース
class PostEffect
{
  public:
    // ポストエフェクトの実行方式
    enum class PostEffectType
    {
        Standalone, // 単独で実行するポストエフェクト（GTAO、OceanSSRなど）
        Chain       // 他のポストエフェクトと連続して実行するもの（DOF、Bloom、ToneMappingなど）
    };

  public:
    // ポストエフェクトの実行方式を指定して初期化する
    PostEffect(PostEffectType type) : type_(type) {};
    virtual ~PostEffect() = default;

    // ポストエフェクトを実行する
    virtual void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) = 0;

    // ポストエフェクトの設定GUIを表示する
    virtual void DrawGUI() {}

    // 出力先フレームバッファのカラーバッファを取得する
    virtual ColorBuffer* GetColorBuffer() const { return output_frame_buffer_->GetColorBuffer(); }

    // ポストエフェクトの実行方式を取得する
    PostEffectType GetType() const { return type_; }

    // ポストエフェクトの有効・無効を取得・設定する
    bool IsEnable() const { return is_enable_; }
    void SetEnable(bool enable) { is_enable_ = enable; }

  protected:
    std::unique_ptr<FrameBuffer> output_frame_buffer_ = nullptr; // ポストエフェクトの出力先フレームバッファ
    bool is_enable_ = true;                                      // ポストエフェクトの有効・無効

  private:
    PostEffectType type_; // ポストエフェクトの実行方式
};

#endif // POST_EFFECT_H_
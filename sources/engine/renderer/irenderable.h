#ifndef IRENDERABLE_H_
#define IRENDERABLE_H_

class ShapeRenderer;
struct RenderContext;

// 描画処理を実装するクラスのインターフェース
class IRenderable
{
  public:
    virtual ~IRenderable() = default;

    // シャドウマップ用の描画
    virtual void RenderShadow(const RenderContext& rc) {}

    // GBufferへの描画
    virtual void RenderGBuffer(const RenderContext& rc) {}

    // 通常の不透明オブジェクトの描画
    virtual void RenderForward(const RenderContext& rc) {}

    // 透明オブジェクトの描画
    virtual void RenderTransparent(const RenderContext& rc) {}

    // 深度情報の描画
    virtual void RenderDepth(const RenderContext& rc) {}

    // デバッグ描画。対応しないオブジェクトは何もしない。
    virtual void RenderDebug(const RenderContext& rc, ShapeRenderer* renderer) {}
};

#endif // !IRENDERABLE_H_
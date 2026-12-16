#ifndef STATIC_BATCH_MODEL_H_
#define STATIC_BATCH_MODEL_H_

#include <memory>
#include <string>

#include "engine/math/transform.h"

struct ID3D11Device;
struct RenderContext;

namespace static_batch
{
    class StaticBatchModel
    {
    public:
        StaticBatchModel();
        ~StaticBatchModel();

        StaticBatchModel(
            ID3D11Device* device,
            const std::string& filename,
            const char* name);

        void UpdateTransform();

        void RenderForward(const RenderContext& rc);
        void RenderGBuffer(const RenderContext& rc);
        void RenderTransparent(const RenderContext& rc);

        void RenderShadow(const RenderContext& rc);
        void RenderDepth(const RenderContext& rc);

        void RenderGBufferDepthOnly(const RenderContext& rc);

        void DrawGUI();

        Transform& GetTransform();
        const Transform& GetTransform() const;

        void SetVisible(bool visible);
        bool IsVisible() const;

    private:
        // モデル固有のGPUリソースと描画処理を隠蔽する実装クラス。
        // D3D11関連の依存を公開ヘッダーに持ち込まないため、PImplで管理する。
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
}

#endif

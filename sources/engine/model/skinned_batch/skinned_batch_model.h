#ifndef SKINNED_BATCH_MODEL_H_
#define SKINNED_BATCH_MODEL_H_

#include <memory>
#include <string>

#include "engine/math/transform.h"

struct ID3D11Device;
struct RenderContext;

namespace skinned_batch
{
    class SkinnedBatchModel
    {
    public:
        SkinnedBatchModel();
        ~SkinnedBatchModel();

        SkinnedBatchModel(
            ID3D11Device* device,
            const std::string& filename,
            const char* name);

        void UpdateTransform();

        // Advances the current animation and marks the joint palette dirty.
        // The palette itself is uploaded lazily by the first Render*() call of the frame.
        void UpdateAnimation(float elapsed_time);

        void RenderForward(const RenderContext& rc);
        void RenderGBuffer(const RenderContext& rc);
        void RenderTransparent(const RenderContext& rc);

        void RenderShadow(const RenderContext& rc);
        void RenderDepth(const RenderContext& rc);

        void RenderGBufferDepthOnly(const RenderContext& rc);

        void DrawGUI();

        // Animation control
        void PlayAnimation(int index, bool loop = true);
        void StopAnimation();
        void SetAnimationSpeed(float speed);
        int GetAnimationCount() const;
        int GetCurrentAnimation() const;
        bool IsPlaying() const;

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

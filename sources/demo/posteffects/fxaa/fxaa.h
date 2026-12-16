#ifndef FXAA_H_
#define FXAA_H_

#include "demo/posteffects/posteffect.h"
#include "engine/resource/buffer/constants_buffer.h"

class FXAA : public PostEffect
{
  public:
    FXAA(ID3D11Device* device, float width, float height);
    ~FXAA() override;

    // シーンにFXAAを適用する
    void Execute(RenderContext& rc, FullscreenQuad* fullscreen_quad) override;

    // FXAAの設定GUIを表示する
    void DrawGUI() override;
};

#endif // FXAA_H_
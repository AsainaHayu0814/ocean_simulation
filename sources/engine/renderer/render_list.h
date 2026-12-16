#ifndef RENDER_SCENE_H_
#define RENDER_SCENE_H_

#include <vector>

#include "irenderable.h"

// •`‰æ‘ÎÛ‚Ìˆê——‚ğŠÇ—‚·‚éƒNƒ‰ƒX
class RenderList
{
  public:

    // “o˜^‚³‚ê‚Ä‚¢‚é•`‰æ‘ÎÛ‚ğ‚·‚×‚Äíœ‚·‚é
    void Clear() { renderables_.clear(); }

    // •`‰æ‘ÎÛ‚ğƒŠƒXƒg‚É’Ç‰Á‚·‚é -------------------------------
    // renderable: ’Ç‰Á‚·‚é•`‰æ‘ÎÛ
    //----------------------------------------------------------
    void Add(IRenderable* renderable)
    {
        if (renderable)
            renderables_.push_back(renderable);
    }

    // “o˜^‚³‚ê‚Ä‚¢‚é•`‰æ‘ÎÛ‚Ìˆê——‚ğæ“¾‚·‚é ---------------------
    // –ß‚è’l: •`‰æ‘ÎÛ‚Ìƒ|ƒCƒ“ƒ^‚ğŠi”[‚µ‚½ƒŠƒXƒg
    //----------------------------------------------------------
    const std::vector<IRenderable*>& GetRenderables() const { return renderables_; }

  private:
    std::vector<IRenderable*> renderables_; // “o˜^‚³‚ê‚Ä‚¢‚é•`‰æ‘ÎÛ‚Ìˆê——
};

#endif // !RENDER_SCENE_H_
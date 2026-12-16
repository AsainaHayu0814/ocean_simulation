#include "posteffect_manager.h"

#include "engine/renderer/fullscreen_quad.h"
#include "engine/resource/buffer/framebuffer.h"

#include "demo/posteffects/ocean_caustics/ocean_caustics.h"
#include "demo/posteffects/ambient_occlusion/ground_truth_ambient_occlusion.h"
#include "demo/posteffects/screen_space_reflection/ocean_screen_space_reflection.h"
#include "demo/posteffects/volumetric_cloudscapes/volumetric_cloudscapes.h"
#include "demo/posteffects/exponential_height_fog/exponential_height_fog.h"
#include "demo/posteffects/depth_of_field/depth_of_field.h"
#include "demo/posteffects/bloom/bloom.h"
#include "demo/posteffects/tone_mapping/tone_mapping.h"
#include "demo/posteffects/fxaa/fxaa.h"

#include <utility>

PostEffectManager::PostEffectManager(ID3D11Device* device)
{
    // ポストエフェクトで使用するフルスクリーンクアッドを生成
    fullscreen_quad_ = std::make_unique<FullscreenQuad>();
}

PostEffectManager::~PostEffectManager() {}

void PostEffectManager::DrawGUI()
{
    // 登録されているポストエフェクトを順番に処理
    for (const auto& effect : effects_)
    {
        // ポインタが有効な場合のみGUIを表示
        if (effect)
        {
            effect->DrawGUI();
        }
    }
}
#include "fullscreen_quad.h"

#include "engine/core/graphics.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/system/utility/misc.h"

#include "engine/system/utility/d3d11_helper.h"

#include <cstdio>
#include <Windows.h>

// フルスクリーンクアッドを使用してテクスチャを画面全体に描画する
void FullscreenQuad::Blit(ID3D11DeviceContext* immediate_context, ID3D11ShaderResourceView** srv, uint32_t start_slot,
                          uint32_t num_views, std::string replace_shader_name)
{
    // シェーダーマネージャーを取得
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

    // 頂点バッファを使用せず、三角形ストリップで描画する設定
    immediate_context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);
    immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

    // フルスクリーンクアッド用の頂点シェーダーを設定
    sm.Bind("fullscreen_quad_vs");

    // 差し替え用のピクセルシェーダーが指定されている場合はそちらを使用
    if (!replace_shader_name.empty())
    {
        sm.Bind(replace_shader_name);
    }
    else
    {
        // 指定がない場合は標準のピクセルシェーダーを使用
        sm.Bind("fullscreen_quad_ps");
    }

    // 指定されたスロットに入力テクスチャを設定
    immediate_context->PSSetShaderResources(start_slot, num_views, srv);

    // 4頂点を使用してフルスクリーンクアッドを描画
    immediate_context->Draw(4, 0);

    // ピクセルシェーダーに設定したSRVを解除
    D3D11Helper::ReleasePSSrvs(immediate_context);

    // 使用した頂点シェーダーとピクセルシェーダーの設定を解除
    sm.UnBind(ShaderManager::Type::VS);
    sm.UnBind(ShaderManager::Type::PS);
}
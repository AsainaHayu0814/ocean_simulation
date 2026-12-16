#ifndef RENDER_STATE_H_
#define RENDER_STATE_H_

#include <d3d11.h>
#include <wrl/client.h>

#include "engine/system/utility/misc.h" // ファイル名は小文字＋アンダースコア推奨

class RenderState
{
public:
    // ブレンドステート
    enum class BlendState
    {
        NONE,             // ブレンドなし（不透明描画）
        ALPHA,            // アルファブレンド（透過）
        ADD,              // 加算合成（光や炎）
        MULTIPLY,         // 乗算合成（影や暗くする）
        SUBTRACT,         // 減算（ソース - デスティネーション）
        REVERSE_SUBTRACT, // 逆減算（デスティネーション - ソース）
        MAX,              // 明るい方を残す
        MIN,              // 暗い方を残す

        COUNT
    };

    // 深度・ステンシルステート
    enum class DepthState
    {
        TEST_WRITE, // 深度テスト有効、深度書き込み有効
        TEST,       // 深度テスト有効、深度書き込み無効
        WRITE,      // 深度テスト無効、深度書き込み有効
        DISABLED,   // 深度テスト無効、深度書き込み無効

        STENCIL_WRITE,      // ステンシル書き込み（表裏両面）
        STENCIL_TEST,       // Stencil != Ref の場合のみ描画
        STENCIL_TEST_EQUAL, // Stencil == Ref の場合のみ描画（デバッグ用）

        COUNT
    };

    // サンプラーステート
    enum class SamplerState
    {
        POINT,
        LINEAR,
        ANISOTROPIC,

        LINEAR_BORDER_BLACK,
        LINEAR_BORDER_WHITE,
        LINEAR_CLAMP,
        LINEAR_WRAP,
        LINEAR_MIRROR,

        POINT_CLAMP,
        POINT_WRAP,
        POINT_MIRROR,

        MIN_MAG_LINEAR_MIP_POINT,
        MIN_MAG_POINT_MIP_LINEAR,

        COMPARISON,

        COUNT
    };

    // ラスタライザーステート
    enum class RasterizerState
    {
        SOLID_CULL_NONE,  // 塗りつぶし描画 & カリングなし
        SOLID_CULL_BACK,  // 塗りつぶし描画 & 背面カリング
        SOLID_CULL_FRONT, // 塗りつぶし描画 & 前面カリング
        WIRE_CULL_NONE,   // ワイヤーフレーム描画 & カリングなし
        WIRE_CULL_BACK,   // ワイヤーフレーム描画 & 背面カリング
        WIRE_CULL_FRONT,  // ワイヤーフレーム描画 & 前面カリング

        COUNT
    };

public:
    RenderState(ID3D11Device* device, ID3D11DeviceContext* context);
    ~RenderState();

    // ステート設定
    void SetBlendState(BlendState state);
    void SetDepthStencilState(DepthState state, UINT stencil_ref = 0);
    void SetSamplerState();
    void SetRasterizerState(RasterizerState state);
    void SetRenderState(BlendState blend_state, DepthState depth_state, RasterizerState rasterizer_state);

    // ステート取得
    ID3D11BlendState* GetBlendState(BlendState state) const
    {
        return blend_states_[static_cast<int>(state)].Get();
    }

    ID3D11DepthStencilState* GetDepthStencilState(DepthState state) const
    {
        return depth_states_[static_cast<int>(state)].Get();
    }

    ID3D11SamplerState* GetSamplerState(SamplerState state) const
    {
        return sampler_states_[static_cast<int>(state)].Get();
    }

    ID3D11RasterizerState* GetRasterizerState(RasterizerState state) const
    {
        return rasterizer_states_[static_cast<int>(state)].Get();
    }

private:
    void CreateStates(ID3D11Device* device);

private:
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> immediate_context_;

    Microsoft::WRL::ComPtr<ID3D11BlendState>
        blend_states_[static_cast<UINT>(BlendState::COUNT)];
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState>
        depth_states_[static_cast<UINT>(DepthState::COUNT)];
    Microsoft::WRL::ComPtr<ID3D11SamplerState>
        sampler_states_[static_cast<UINT>(SamplerState::COUNT)];
    Microsoft::WRL::ComPtr<ID3D11RasterizerState>
        rasterizer_states_[static_cast<UINT>(RasterizerState::COUNT)];
};

#endif // RENDER_STATE_H_

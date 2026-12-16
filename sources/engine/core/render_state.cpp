#include "render_state.h"

#include <array>
#include <cassert>

#include "engine/system/utility/misc.h"

RenderState::RenderState(ID3D11Device* device, ID3D11DeviceContext* immediate_context)
    : immediate_context_(immediate_context)
{
    assert(device != nullptr);
    assert(immediate_context_ != nullptr);
    CreateStates(device);
    SetSamplerState(); // 既定スロットに各種サンプラを割り当て
}

RenderState::~RenderState()
{
}

void RenderState::SetBlendState(BlendState state)
{
    if (!immediate_context_)
        return;
    auto* bs = blend_states_[static_cast<UINT>(state)].Get();
    immediate_context_->OMSetBlendState(bs, nullptr, 0xFFFFFFFF);
}

void RenderState::SetRasterizerState(RasterizerState state)
{
    if (!immediate_context_)
        return;
    auto* rs = rasterizer_states_[static_cast<UINT>(state)].Get();
    immediate_context_->RSSetState(rs);
}

void RenderState::SetRenderState(BlendState blend_state, DepthState depth_state, RasterizerState rasterizer_state)
{
    SetBlendState(blend_state);
    SetDepthStencilState(depth_state);
    SetRasterizerState(rasterizer_state);
}

void RenderState::SetDepthStencilState(DepthState state, UINT stencil_ref)
{
    if (!immediate_context_)
        return;
    auto* dss = depth_states_[static_cast<UINT>(state)].Get();
    immediate_context_->OMSetDepthStencilState(dss, stencil_ref);
}

// ---- サンプラ設定 ----
// 既定スロットに対して、PS/GS/CS へ一括でサンプラをバインド。
// [0] POINT, [1] LINEAR, [2] ANISOTROPIC, [3] LINEAR_BORDER_BLACK,
// [4] LINEAR_BORDER_WHITE, [5] COMPARISON
void RenderState::SetSamplerState()
{
    if (!immediate_context_)
        return;

    // ComPtr から ID3D11SamplerState* の配列を組み立てる
    auto sampler_ptr = [this](SamplerState s)
    {
        return sampler_states_[static_cast<UINT>(s)].Get();
    };

    ID3D11SamplerState* samplers[] =
        {
            sampler_ptr(SamplerState::POINT),
            sampler_ptr(SamplerState::LINEAR),
            sampler_ptr(SamplerState::ANISOTROPIC),

            sampler_ptr(SamplerState::LINEAR_BORDER_BLACK),
            sampler_ptr(SamplerState::LINEAR_BORDER_WHITE),

            sampler_ptr(SamplerState::LINEAR_CLAMP),
            sampler_ptr(SamplerState::LINEAR_WRAP),
            sampler_ptr(SamplerState::LINEAR_MIRROR),

            sampler_ptr(SamplerState::POINT_CLAMP),
            sampler_ptr(SamplerState::POINT_WRAP),
            sampler_ptr(SamplerState::POINT_MIRROR),

            sampler_ptr(SamplerState::MIN_MAG_LINEAR_MIP_POINT),
            sampler_ptr(SamplerState::MIN_MAG_POINT_MIP_LINEAR),

            sampler_ptr(SamplerState::COMPARISON),
        };
    constexpr UINT kStartSlot = 0;
    constexpr UINT kNumSamplers = static_cast<UINT>(SamplerState::COUNT);

    // 一括設定
    immediate_context_->VSSetSamplers(kStartSlot, kNumSamplers, samplers);
    immediate_context_->PSSetSamplers(kStartSlot, kNumSamplers, samplers);
    immediate_context_->GSSetSamplers(kStartSlot, kNumSamplers, samplers);
    immediate_context_->CSSetSamplers(kStartSlot, kNumSamplers, samplers);
}
void RenderState::CreateStates(ID3D11Device* device)
{
    HRESULT hr = S_OK;

#pragma region---- Blend State ----
    // None (ブレンドなし)
    {
        D3D11_BLEND_DESC desc = {};
        desc.AlphaToCoverageEnable = FALSE;
        desc.IndependentBlendEnable = FALSE;

        auto& rt = desc.RenderTarget[0];
        rt.BlendEnable = FALSE;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        hr = device->CreateBlendState(&desc, blend_states_[static_cast<UINT>(BlendState::NONE)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // Alpha (アルファブレンド)
    {
        D3D11_BLEND_DESC desc = {};
        auto& rt = desc.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;
        rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        rt.BlendOp = D3D11_BLEND_OP_ADD;

        rt.SrcBlendAlpha = D3D11_BLEND_ONE;
        rt.DestBlendAlpha = D3D11_BLEND_ZERO;
        rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;

        hr = device->CreateBlendState(&desc, blend_states_[static_cast<UINT>(BlendState::ALPHA)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // Add (加算合成)
    {
        D3D11_BLEND_DESC desc = {};
        auto& rt = desc.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        rt.SrcBlend = D3D11_BLEND_ONE;
        rt.DestBlend = D3D11_BLEND_ONE;
        rt.BlendOp = D3D11_BLEND_OP_ADD;

        rt.SrcBlendAlpha = D3D11_BLEND_ONE;
        rt.DestBlendAlpha = D3D11_BLEND_ONE;
        rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;

        hr = device->CreateBlendState(&desc, blend_states_[static_cast<UINT>(BlendState::ADD)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // Multiply (乗算合成)
    {
        D3D11_BLEND_DESC desc = {};
        auto& rt = desc.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        rt.SrcBlend = D3D11_BLEND_DEST_COLOR;
        rt.DestBlend = D3D11_BLEND_ZERO;
        rt.BlendOp = D3D11_BLEND_OP_ADD;

        rt.SrcBlendAlpha = D3D11_BLEND_ONE;
        rt.DestBlendAlpha = D3D11_BLEND_ZERO;
        rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;

        hr = device->CreateBlendState(&desc, blend_states_[static_cast<UINT>(BlendState::MULTIPLY)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // Subtract (減算)
    {
        D3D11_BLEND_DESC desc = {};
        auto& rt = desc.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        rt.SrcBlend = D3D11_BLEND_ONE;
        rt.DestBlend = D3D11_BLEND_ONE;
        rt.BlendOp = D3D11_BLEND_OP_SUBTRACT;

        rt.SrcBlendAlpha = D3D11_BLEND_ONE;
        rt.DestBlendAlpha = D3D11_BLEND_ZERO;
        rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;

        hr = device->CreateBlendState(&desc, blend_states_[static_cast<UINT>(BlendState::SUBTRACT)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // RevSubtract (逆減算)
    {
        D3D11_BLEND_DESC desc = {};
        auto& rt = desc.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        rt.SrcBlend = D3D11_BLEND_ONE;
        rt.DestBlend = D3D11_BLEND_ONE;
        rt.BlendOp = D3D11_BLEND_OP_REV_SUBTRACT;

        rt.SrcBlendAlpha = D3D11_BLEND_ONE;
        rt.DestBlendAlpha = D3D11_BLEND_ZERO;
        rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;

        hr = device->CreateBlendState(&desc, blend_states_[static_cast<UINT>(BlendState::REVERSE_SUBTRACT)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // Max (ソースとデスティネーションの最大値を選択)
    {
        D3D11_BLEND_DESC desc = {};
        auto& rt = desc.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        rt.SrcBlend = D3D11_BLEND_ONE;
        rt.DestBlend = D3D11_BLEND_ONE;
        rt.BlendOp = D3D11_BLEND_OP_MAX; // MIN にしたい場合は D3D11_BLEND_OP_MIN

        rt.SrcBlendAlpha = D3D11_BLEND_ONE;
        rt.DestBlendAlpha = D3D11_BLEND_ZERO;
        rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;

        hr = device->CreateBlendState(&desc, blend_states_[static_cast<UINT>(BlendState::MAX)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }
    // Min (ソースとデスティネーションの最小値を選択)
    {
        D3D11_BLEND_DESC desc = {};
        desc.AlphaToCoverageEnable = FALSE;
        desc.IndependentBlendEnable = FALSE;

        D3D11_RENDER_TARGET_BLEND_DESC& rt = desc.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        // 係数は両方とも ONE にしておく
        rt.SrcBlend = D3D11_BLEND_ONE;
        rt.DestBlend = D3D11_BLEND_ONE;
        // 演算を MIN に
        rt.BlendOp = D3D11_BLEND_OP_MIN;

        // アルファは通常の加算にしておく
        rt.SrcBlendAlpha = D3D11_BLEND_ONE;
        rt.DestBlendAlpha = D3D11_BLEND_ZERO;
        rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;

        hr = device->CreateBlendState(&desc, blend_states_[static_cast<UINT>(BlendState::MIN)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }
#pragma endregion

#pragma region---- Depth Stencil State ----
    // TestWrite (深度テストあり & 書き込みあり)
    {
        D3D11_DEPTH_STENCIL_DESC desc = {};
        desc.DepthEnable = TRUE;
        desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        desc.StencilEnable = FALSE;

        hr = device->CreateDepthStencilState(&desc, depth_states_[static_cast<UINT>(DepthState::TEST_WRITE)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // TestOnly (深度テストのみ、書き込みなし)
    {
        D3D11_DEPTH_STENCIL_DESC desc = {};
        desc.DepthEnable = TRUE;
        desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; // 書き込み禁止
        desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        desc.StencilEnable = FALSE;

        hr = device->CreateDepthStencilState(&desc, depth_states_[static_cast<UINT>(DepthState::TEST)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // WriteOnly (深度書き込みのみ、テストなし)
    {
        D3D11_DEPTH_STENCIL_DESC desc = {};
        desc.DepthEnable = FALSE;                         // テスト無効
        desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; // 書き込み有効
        desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        desc.StencilEnable = FALSE;

        hr = device->CreateDepthStencilState(&desc, depth_states_[static_cast<UINT>(DepthState::WRITE)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // Disabled (深度テストも書き込みもなし)
    {
        D3D11_DEPTH_STENCIL_DESC desc = {};
        desc.DepthEnable = FALSE;
        desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        desc.StencilEnable = FALSE;

        hr = device->CreateDepthStencilState(&desc, depth_states_[static_cast<UINT>(DepthState::DISABLED)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // ステンシル書き込み（表裏両面）
    {
        D3D11_DEPTH_STENCIL_DESC desc = {};

        desc.DepthEnable = TRUE;
        desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        desc.StencilEnable = TRUE;
        desc.StencilReadMask = 0xFF;
        desc.StencilWriteMask = 0xFF;

        // FrontFace
        desc.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        desc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_INCR;
        desc.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        desc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;

        // BackFace
        desc.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        desc.BackFace.StencilPassOp = D3D11_STENCIL_OP_DECR;
        desc.BackFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        desc.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;

        hr = device->CreateDepthStencilState(
            &desc,
            depth_states_[static_cast<UINT>(DepthState::STENCIL_WRITE)].GetAddressOf());

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // ステンシルテスト（Stencil != Ref）
    {
        D3D11_DEPTH_STENCIL_DESC desc = {};

        desc.DepthEnable = TRUE;
        desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        desc.StencilEnable = TRUE;
        desc.StencilReadMask = 0xFF;
        desc.StencilWriteMask = 0x00;

        desc.FrontFace.StencilFunc = D3D11_COMPARISON_NOT_EQUAL;
        desc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        desc.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        desc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;

        desc.BackFace = desc.FrontFace;

        hr = device->CreateDepthStencilState(
            &desc,
            depth_states_[static_cast<UINT>(DepthState::STENCIL_TEST)].GetAddressOf());

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // ステンシルテスト（Stencil == Ref）
    {
        D3D11_DEPTH_STENCIL_DESC desc = {};

        desc.DepthEnable = TRUE;
        desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        desc.StencilEnable = TRUE;
        desc.StencilReadMask = 0xFF;
        desc.StencilWriteMask = 0x00;

        desc.FrontFace.StencilFunc = D3D11_COMPARISON_EQUAL;
        desc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        desc.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        desc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;

        desc.BackFace = desc.FrontFace;

        hr = device->CreateDepthStencilState(
            &desc,
            depth_states_[static_cast<UINT>(DepthState::STENCIL_TEST_EQUAL)].GetAddressOf());

        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

#pragma endregion

#pragma region---- Sampler State ----
    // Point (最近傍補間)
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MipLODBias = 0;
        desc.MaxAnisotropy = 16;
        desc.BorderColor[0] = 0;
        desc.BorderColor[1] = 0;
        desc.BorderColor[2] = 0;
        desc.BorderColor[3] = 0;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::POINT)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // Linear (線形補間)
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::LINEAR)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // Anisotropic (異方性フィルタリング)
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_ANISOTROPIC;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.MaxAnisotropy = 16; // 高品質
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::ANISOTROPIC)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // LinearBorderBlack (範囲外は黒)
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        desc.BorderColor[0] = 0.0f;
        desc.BorderColor[1] = 0.0f;
        desc.BorderColor[2] = 0.0f;
        desc.BorderColor[3] = 1.0f;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::LINEAR_BORDER_BLACK)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // LinearBorderWhite (範囲外は白)
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        desc.BorderColor[0] = 1.0f;
        desc.BorderColor[1] = 1.0f;
        desc.BorderColor[2] = 1.0f;
        desc.BorderColor[3] = 1.0f;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::LINEAR_BORDER_WHITE)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // LinerClamp
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.BorderColor[0] = 1.0f;
        desc.BorderColor[1] = 1.0f;
        desc.BorderColor[2] = 1.0f;
        desc.BorderColor[3] = 1.0f;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::LINEAR_CLAMP)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // LinearWrap
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::LINEAR_WRAP)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // LinearMirror
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_MIRROR;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_MIRROR;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_MIRROR;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::LINEAR_MIRROR)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // PointClamp
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::POINT_CLAMP)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // PointWrap
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::POINT_WRAP)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // PointMirror
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_MIRROR;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_MIRROR;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_MIRROR;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::POINT_MIRROR)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // MipPoint
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.BorderColor[0] = 0.0f;
        desc.BorderColor[1] = 0.0f;
        desc.BorderColor[2] = 0.0f;
        desc.BorderColor[3] = 0.0f;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::MIN_MAG_LINEAR_MIP_POINT)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // MipLinear
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.BorderColor[0] = 0.0f;
        desc.BorderColor[1] = 0.0f;
        desc.BorderColor[2] = 0.0f;
        desc.BorderColor[3] = 0.0f;
        desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::MIN_MAG_POINT_MIP_LINEAR)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // Comparison (比較サンプラー、シャドウマップ用)
    {
        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL; // シャドウマップ用
        desc.MinLOD = 0;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        hr = device->CreateSamplerState(&desc, sampler_states_[static_cast<UINT>(SamplerState::COMPARISON)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

#pragma endregion

#pragma region---- Rasterizer State ----
    {
        // SolidCullNone (塗りつぶし、カリングなし)
        D3D11_RASTERIZER_DESC desc = {};
        desc.FillMode = D3D11_FILL_SOLID;
        desc.CullMode = D3D11_CULL_NONE;
        desc.FrontCounterClockwise = TRUE;
        desc.DepthBias = 0;
        desc.DepthBiasClamp = 0;
        desc.SlopeScaledDepthBias = 0;
        desc.DepthClipEnable = TRUE;
        desc.ScissorEnable = FALSE;
        desc.MultisampleEnable = FALSE;
        desc.AntialiasedLineEnable = TRUE;

        hr = device->CreateRasterizerState(&desc, rasterizer_states_[static_cast<UINT>(RasterizerState::SOLID_CULL_NONE)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        // SolidCullBack (塗りつぶし、背面カリングあり)
        desc.FillMode = D3D11_FILL_SOLID;
        desc.CullMode = D3D11_CULL_BACK;
        desc.AntialiasedLineEnable = FALSE;

        hr = device->CreateRasterizerState(&desc, rasterizer_states_[static_cast<UINT>(RasterizerState::SOLID_CULL_BACK)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        // SolidCullFront (塗りつぶし、前面カリング)
        desc.FillMode = D3D11_FILL_SOLID;
        desc.CullMode = D3D11_CULL_FRONT;
        desc.AntialiasedLineEnable = FALSE;

        hr = device->CreateRasterizerState(&desc, rasterizer_states_[static_cast<UINT>(RasterizerState::SOLID_CULL_FRONT)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        // WireCullNone (ワイヤーフレーム、カリングなし)
        desc.FillMode = D3D11_FILL_WIREFRAME;
        desc.CullMode = D3D11_CULL_NONE;
        desc.AntialiasedLineEnable = TRUE;

        hr = device->CreateRasterizerState(&desc, rasterizer_states_[static_cast<UINT>(RasterizerState::WIRE_CULL_NONE)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        // WireCullBack (ワイヤーフレーム、背面カリングあり)
        desc.FillMode = D3D11_FILL_WIREFRAME;
        desc.CullMode = D3D11_CULL_BACK;
        desc.AntialiasedLineEnable = TRUE;

        hr = device->CreateRasterizerState(&desc, rasterizer_states_[static_cast<UINT>(RasterizerState::WIRE_CULL_BACK)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        // WireCullNone (ワイヤーフレーム、前面カリング)
        desc.FillMode = D3D11_FILL_WIREFRAME;
        desc.CullMode = D3D11_CULL_FRONT;
        desc.AntialiasedLineEnable = TRUE;

        hr = device->CreateRasterizerState(&desc, rasterizer_states_[static_cast<UINT>(RasterizerState::WIRE_CULL_FRONT)].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }
#pragma endregion
}

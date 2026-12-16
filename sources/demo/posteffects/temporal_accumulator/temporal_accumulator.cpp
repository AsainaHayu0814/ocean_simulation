#include "temporal_accumulator.h"

#include <cassert>

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"

#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/buffer/framebuffer.h"

#include "engine/system/utility/d3d11_helper.h"

#include "engine/renderer/fullscreen_quad.h"
#include "engine/renderer/render_context.h"

TemporalAccumulator::TemporalAccumulator(ID3D11Device* device, const Desc& desc)
{
    // 過去のフレームのカラーを保存するフレームバッファを2つ作成する
    for (auto& history : history_)
    {
        history = std::make_unique<FrameBuffer>(device, desc.width, desc.height, desc.format, 1, false);
    }

    // 補助的な履歴を保存するフレームバッファを作成する
    if (desc.use_aux_history)
    {
        aux_history_ = std::make_unique<FrameBuffer>(device, desc.width, desc.height, desc.aux_format, 1, false);
    }

    // 定数バッファを作成する
    cb_ = std::make_unique<ConstantBuffer<TemporalConstants>>(device);

    // 時間蓄積の初期パラメータを設定する
    auto* params = cb_->GetData();
    params->current_frame_weight = desc.current_frame_weight;
    params->position_threshold = desc.position_threshold;
    params->history_valid = 0.0f;
}

TemporalAccumulator::~TemporalAccumulator() {}

// 現在のフレームと過去の履歴を合成し、時間蓄積を行う ---------
//
// rc                : 描画に必要なリソースやデバイスコンテキスト
// fullscreen_quad   : フルスクリーンクアッド
// shader_name       : 時間蓄積に使用するピクセルシェーダー名
// current_srvs      : 現在のフレームの入力テクスチャ
// current_count     : 入力テクスチャの数
// current_aux_texture: 次のフレーム用に保存する補助テクスチャ
//----------------------------------------------------------
void TemporalAccumulator::Resolve(RenderContext& rc, FullscreenQuad* fullscreen_quad, const char* shader_name,
                                  ID3D11ShaderResourceView* const* current_srvs, UINT current_count,
                                  ID3D11Resource* current_aux_texture)
{
    ID3D11DeviceContext* dc = rc.immediate_context;

    // 時間蓄積の描画に使用するレンダーステートを設定する
    auto* render_state = Graphics::Instance().GetRenderState();
    render_state->SetRenderState(RenderState::BlendState::NONE, RenderState::DepthState::DISABLED,
                                 RenderState::RasterizerState::SOLID_CULL_NONE);

    auto* params = cb_->GetData();
    params->history_valid = (has_previous_ && !reset_requested_) ? 1.0f : 0.0f;
    params->previous_view_projection = previous_view_projection_;
    cb_->UpdateBuffer(dc, POST_PROCESS_CB_SLOT);

    // シェーダーに渡す入力テクスチャを配列にまとめる
    // 現在の入力 → 過去のカラー履歴 → 過去の補助履歴
    constexpr UINT kMaxSrvs = 8;
    assert(current_count + 2 <= kMaxSrvs);

    ID3D11ShaderResourceView* srvs[kMaxSrvs] = {};
    UINT count = 0;

    // 現在のフレームの入力テクスチャを追加する
    for (UINT i = 0; i < current_count && count < kMaxSrvs; ++i)
        srvs[count++] = current_srvs[i];

    // 読み込み側のカラー履歴を追加する
    srvs[count++] = history_[read_]->GetColorBuffer()->GetShaderResourceView();

    // 補助履歴がある場合は入力に追加する
    if (aux_history_)
        srvs[count++] = aux_history_->GetColorBuffer()->GetShaderResourceView();

    // 履歴を読み込みながら、もう一方のフレームバッファに合成結果を書き込む
    FrameBuffer* write = history_[1 - read_].get();

    // 出力先をクリアして時間蓄積の結果を描画する
    write->Clear(dc, 0, 0, 0, 0);
    write->Activate(dc);
    fullscreen_quad->Blit(dc, srvs, 0, count, shader_name);
    write->Deactivate(dc);

    D3D11Helper::ReleasePSSrvs(dc, count);

    // 補助履歴として現在のフレームの位置情報などを保存する
    if (aux_history_ && current_aux_texture)
    {
        dc->CopyResource(aux_history_->GetColorBuffer()->GetTexture(), current_aux_texture);
    }

    // 次のフレームで使用する状態を更新する
    previous_view_projection_ = rc.view_projection;
    has_previous_ = true;
    reset_requested_ = false;
    read_ = 1 - read_; // 書き込み側を次の読み込み側に切り替える
}

void TemporalAccumulator::Reset()
{
    reset_requested_ = true;
}

ID3D11ShaderResourceView* TemporalAccumulator::GetResultSRV() const
{
    // 時間蓄積後の結果をシェーダーリソースビューとして取得する
    return history_[read_]->GetColorBuffer()->GetShaderResourceView();
}

FrameBuffer* TemporalAccumulator::GetResultBuffer() const
{
    // 時間蓄積後の結果をフレームバッファとして取得する
    return history_[read_].get();
}

TemporalConstants* TemporalAccumulator::GetParameters()
{
    // 時間蓄積のパラメータを取得する
    return cb_->GetData();
}
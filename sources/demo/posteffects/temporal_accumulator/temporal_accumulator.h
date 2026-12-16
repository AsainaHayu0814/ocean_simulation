#ifndef TEMPORAL_ACCUMULATOR_H_
#define TEMPORAL_ACCUMULATOR_H_

#include <memory>
#include <d3d11.h>
#include <DirectXMath.h>

template <typename T> class ConstantBuffer;
class FrameBuffer;
struct RenderContext;
class FullscreenQuad;

struct TemporalConstants
{
    DirectX::XMFLOAT4X4 previous_view_projection; // 前フレームのビュー・プロジェクション行列
    float current_frame_weight = 0.05f;           // 現在のフレームの合成割合
    float history_valid = 0.0f;                   // 過去の履歴が有効かどうか
    float position_threshold = 50.0f;             // 履歴を採用する位置の許容誤差
    float pad = 0.0f;                             // 定数バッファのアライメント調整用
};

class TemporalAccumulator
{
  public:
    // フレームバッファと時間蓄積の設定
    struct Desc
    {
        UINT width = 0;                                          // フレームバッファの幅
        UINT height = 0;                                         // フレームバッファの高さ
        DXGI_FORMAT format = DXGI_FORMAT_R16G16B16A16_FLOAT;     // カラー履歴のフォーマット
        bool use_aux_history = false;                            // 補助履歴を使用するか
        DXGI_FORMAT aux_format = DXGI_FORMAT_R16G16B16A16_FLOAT; // 補助履歴のフォーマット
        float current_frame_weight = 0.05f;                      // 現在のフレームの合成割合
        float position_threshold = 10.0f;                        // 履歴を採用する位置の許容誤差
    };

    TemporalAccumulator(ID3D11Device* device, const Desc& desc);
    ~TemporalAccumulator();

    TemporalAccumulator(const TemporalAccumulator&) = delete;
    TemporalAccumulator& operator=(const TemporalAccumulator&) = delete;
    TemporalAccumulator(TemporalAccumulator&&) = delete;
    TemporalAccumulator& operator=(TemporalAccumulator&&) = delete;

    // 現在のフレームと過去の履歴を合成する
    void Resolve(RenderContext& rc, FullscreenQuad* fullscreen_quad, const char* shader_name,
                 ID3D11ShaderResourceView* const* current_srvs, UINT current_count,
                 ID3D11Resource* current_aux_texture = nullptr);

    // 過去の履歴をリセットする
    void Reset();

    // 時間蓄積後の結果をシェーダーリソースビューとして取得する
    ID3D11ShaderResourceView* GetResultSRV() const;

    // 時間蓄積後の結果をフレームバッファとして取得する
    FrameBuffer* GetResultBuffer() const;

    // 時間蓄積のパラメータを取得する
    TemporalConstants* GetParameters();

  private:
    std::unique_ptr<FrameBuffer> history_[2];               // カラー履歴を交互に読み書きするフレームバッファ
    std::unique_ptr<FrameBuffer> aux_history_;              // 位置情報などの補助履歴
    std::unique_ptr<ConstantBuffer<TemporalConstants>> cb_; // 時間蓄積用定数バッファ
    DirectX::XMFLOAT4X4 previous_view_projection_{};        // 前フレームのビュー・プロジェクション行列
    int read_ = 0;                                          // 読み込み側の履歴バッファ番号
    bool has_previous_ = false;                             // 過去のフレームが存在するか
    bool reset_requested_ = false;                          // 履歴のリセットが要求されているか
};

#endif
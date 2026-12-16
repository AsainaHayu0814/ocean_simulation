#ifndef CASCADED_SHADOWMAPS_H_
#define CASCADED_SHADOWMAPS_H_

#define NOMINMAX

#include <d3d11.h>
#include <wrl.h>
#include <DirectXMath.h>

#include <memory>
#include <vector>

// 前方宣言
template <typename T> class ConstantBuffer;

struct RenderContext;

// カスケードシャドウマップを管理するクラス
class CascadedShadowMaps
{
  public:

    CascadedShadowMaps(ID3D11Device* device, UINT width, UINT height, UINT cascadeCount = 4);
    ~CascadedShadowMaps();

    // ウィンドウサイズなどの変更に合わせてシャドウマップを再作成
    void OnResize(ID3D11Device* device, UINT width, UINT height);

    // カスケードごとのシャドウマップを描画できる状態にし、必要な定数を設定
    // critical_depth_value : シャドウ計算に使用する深度の上限値
    void Active(const RenderContext& rc, float critical_depth_value);

    // シャドウマップの描画を終了し、元のレンダーターゲットやビューポートを復元
    void Deactive(ID3D11DeviceContext* immediateContext);

    // シャドウマップの深度バッファをクリア
    void Clear(ID3D11DeviceContext* immediateContext);

    // 深度マップを取得
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& DepthMap() { return shader_resource_view_; }

    // デバッグ用GUI
    void DrawGUI();

  private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> depth_stencil_buffer_{};      // 深度情報を保存するテクスチャ
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth_stencil_view_{}; // 深度テクスチャへの描画に使用するビュー
    D3D11_VIEWPORT viewport_{};                                           // シャドウマップ描画時に使用するビューポート

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>
        shader_resource_view_{}; // 深度テクスチャをシェーダーから参照するためのビュー

    struct ShadowConstants
    {
        DirectX::XMFLOAT4X4 cascaded_matrices[4]; // カスケードごとのライト空間への変換行列
        float cascaded_plane_distances[4];        // カスケードごとの分割深度

        DirectX::XMFLOAT3 shadow_color = {0.3f, 0.3f, 0.3f}; // 影の色
        float shadow_bias = 0.0001;                          // シャドウアクネを軽減するための深度バイアス

        float light_near[4]; // カスケードごとのライト視点から見た近クリップ面
        float light_far[4];  // カスケードごとのライト視点から見た遠クリップ面

        float cascade_texel_size[4];       // カスケードごとのテクセルサイズ
        float shadow_attenuation = {0.5f}; // 影の濃さを調整する値
        float light_size = 0.00001;        // 光源の大きさに関する値
        float pcf_radius = 2.0f;           // PCFによるシャドウのサンプリング範囲

        bool debug = false; // デバッグ表示の有効・無効
    };

    std::vector<DirectX::XMFLOAT4X4> cascaded_matrices_{};         // カスケードごとの変換行列
    std::vector<float> cascaded_plane_distances_{};                // カスケードごとの分割深度
    std::unique_ptr<ConstantBuffer<ShadowConstants>> shadow_cb_{}; // シャドウ計算用の定数バッファ

    const UINT cascade_count_ = 4;     // カスケードの分割数
    float split_scheme_weight_ = 0.8f; // 分割位置を決める際の対数分割と等間隔分割の混合比率
    bool fit_to_cascade_ = true;       // カスケードの範囲に合わせてシャドウの投影範囲を調整するか
    float z_mult_ = 20.0f;             // ライト方向の深度範囲を調整する倍率
    float width_ = 0;                  // シャドウマップの幅に関する値

    // 描画状態の保存 -----------------------------------------------

    // シャドウマップ描画前のビューポートとレンダーターゲットを保存する
    D3D11_VIEWPORT cached_viewports_[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
    UINT viewport_count_ = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> cached_rtv_; // 元のレンダーターゲット
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> cached_dsv_; // 元の深度ステンシルビュー
};

#endif // CASCADED_SHADOWMAPS_H_
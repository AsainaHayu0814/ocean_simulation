#ifndef RENDER_CONTEXT_H
#define RENDER_CONTEXT_H

#include <d3d11.h>
#include <DirectXMath.h>
#include <array>

// 海洋シミュレーションで使用するリソース
struct OceanResources
{
    std::array<ID3D11ShaderResourceView*, 3> displacement_srvs{}; // 各カスケードの変位テクスチャ
    std::array<ID3D11ShaderResourceView*, 3> derivative_srvs{};   // 各カスケードの微分テクスチャ
    std::array<ID3D11ShaderResourceView*, 3> turbulence_srvs{};   // 各カスケードの乱流テクスチャ

    ID3D11ShaderResourceView* ripple_derivative_srv = nullptr; // 波紋の微分テクスチャ
};

// 描画処理で共有するリソース
struct RenderResources
{
    ID3D11ShaderResourceView* shadow_map = nullptr; // シャドウマップ

    ID3D11ShaderResourceView* scene_color = nullptr;  // シーンのカラー情報
    ID3D11ShaderResourceView* scene_normal = nullptr; // シーンの法線情報
    ID3D11ShaderResourceView* scene_depth = nullptr;  // シーンの深度情報

    ID3D11ShaderResourceView* ocean_normal = nullptr; // 海面の法線テクスチャ
    ID3D11ShaderResourceView* ocean_fft = nullptr;    // FFTによる海面の計算結果
    ID3D11ShaderResourceView* ocean_depth = nullptr;  // 海面の深度情報

    OceanResources ocean; // 海洋シミュレーション用リソース

    ID3D11ShaderResourceView* gtao = nullptr; // GTAOの計算結果
    ID3D11ShaderResourceView* ssr = nullptr;  // SSRの計算結果

    ID3D11ShaderResourceView* environment_brdf = nullptr; // 環境BRDFの参照テクスチャ
    ID3D11ShaderResourceView* irradiance_map = nullptr;   // 拡散光用の環境マップ
    ID3D11ShaderResourceView* prefiltered_map = nullptr;  // プリフィルタ済み環境マップ
};

// 描画処理で共有する情報
struct RenderContext
{
    // D3D
    ID3D11Device* device = nullptr;                   // Direct3D11デバイス
    ID3D11DeviceContext* immediate_context = nullptr; // Direct3D11デバイスコンテキスト

    // Camera
    DirectX::XMFLOAT3 camera_position{}; // カメラのワールド座標
    float camera_near = 0.1f;            // カメラの近クリップ面までの距離
    float camera_far = 1000.0f;          // カメラの遠クリップ面までの距離

    DirectX::XMFLOAT4X4 view{};          // ビュー行列
    DirectX::XMFLOAT4X4 projection{};    // プロジェクション行列

    DirectX::XMFLOAT4X4 view_projection{};     // ビュー・プロジェクション行列

    DirectX::XMFLOAT4X4 inv_view{};            // ビュー行列の逆行列
    DirectX::XMFLOAT4X4 inv_projection{};      // プロジェクション行列の逆行列
    DirectX::XMFLOAT4X4 inv_view_projection{}; // ビュー・プロジェクション行列の逆行列

    DirectX::XMFLOAT4 light_direction{}; // ライトの方向

    // Resources
    RenderResources resources; // 描画処理で使用するリソース

    float delta_time = 0.0f; // 前フレームからの経過時間
    float total_time = 0.0f; // アプリケーション開始からの経過時間
};
#endif // RENDER_CONTEXT_H
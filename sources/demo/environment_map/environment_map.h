#ifndef ENVIRONMENT_MAP_
#define ENVIRONMENT_MAP_

#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl.h>

// 環境マップを管理するクラス
class EnvironmentMap
{
  public:

    EnvironmentMap(ID3D11Device* device, UINT width, UINT height);

    EnvironmentMap() = default;
    ~EnvironmentMap() = default;

    // 背景として環境マップを描画する
    void Render(ID3D11DeviceContext* immediate_context, ID3D11ShaderResourceView* scene_depth = nullptr);

    // IBL用のテクスチャをシェーダーに設定する
    void BindIBLResources(ID3D11DeviceContext* immediate_context);

  private:

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> env_map_;        // 背景の描画や環境反射に使用する環境マップ
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> diffuse_iem_;    // 環境光の拡散反射を計算するためのテクスチャ
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> specular_pmrem_; // 鏡面反射用に事前計算された環境マップ
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> brdf_lut_;       // 鏡面反射のBRDF計算に使用するルックアップテーブル

    Microsoft::WRL::ComPtr<ID3D11Buffer> sky_box_vertex_buffer_;    // スカイボックスの頂点データを格納するバッファ
    Microsoft::WRL::ComPtr<ID3D11Buffer> sky_box_index_buffer_;     // スカイボックスの頂点インデックスを格納するバッファ
    Microsoft::WRL::ComPtr<ID3D11InputLayout> sky_box_input_layout; // 頂点データの構造をGPUに伝える入力レイアウト
    Microsoft::WRL::ComPtr<ID3D11VertexShader> sky_box_vs_;         // スカイボックスの頂点シェーダー
    Microsoft::WRL::ComPtr<ID3D11PixelShader> sky_box_ps_;          // スカイボックスのピクセルシェーダー
};

#endif // ENVIRONMENT_MAP_
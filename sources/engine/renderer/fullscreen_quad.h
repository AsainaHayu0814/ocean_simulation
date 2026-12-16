#ifndef FULLSCREEN_QUAD_H_
#define FULLSCREEN_QUAD_H_

#include <d3d11.h>
#include <wrl.h>
#include <cstdint>
#include <string>

class FullscreenQuad
{
  public:
    FullscreenQuad() = default;
    ~FullscreenQuad() = default;

    // Blit ---------------------------------------------------
    // immediate_context_bool: Direct3D11デバイスコンテキスト
    // srv                   : 描画に使用するシェーダーリソースビュー
    // start_slot            : SRVの設定を開始するスロット
    // num_views             : 設定するSRVの数
    // replace_shader_name   : 使用するピクセルシェーダー名（省略時は標準のシェーダーを使用）
    //----------------------------------------------------------
    void Blit(ID3D11DeviceContext* immediate_context_bool, ID3D11ShaderResourceView** srv, uint32_t start_slot,
              uint32_t num_views, std::string replace_shader_name = "");

  private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> embedded_vertex_shader; // 頂点シェーダー
    Microsoft::WRL::ComPtr<ID3D11PixelShader> embedded_pixel_shader;   // ピクセルシェーダー
};

#endif // FULLSCREEN_QUAD_H_
#include "environment_map.h"

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"

#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/resource/texture.h"

#include "engine/system/utility/misc.h"
#include "engine/system/utility/d3d11_helper.h"

struct SkyboxVertex
{
    DirectX::XMFLOAT3 position;
    DirectX::XMFLOAT4 color;
    DirectX::XMFLOAT2 texcoord;
};

// 画面全体を覆う四角形の頂点データ。
// Render時に画面サイズに合わせてpositionを更新する。
SkyboxVertex vertices[] = {
    {{-1.0, +1.0, 0}, {1, 1, 1, 1}, {0, 0}},
    {{+1.0, +1.0, 0}, {1, 1, 1, 1}, {1, 0}},
    {{-1.0, -1.0, 0}, {1, 1, 1, 1}, {0, 1}},
    {{+1.0, -1.0, 0}, {1, 1, 1, 1}, {1, 1}},
};

// 四角形を構成するインデックス。
// 4頂点を使って2枚の三角形を構成する。
uint32_t indices[] = {0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6, 4, 5, 1, 4, 1, 0,
                      3, 2, 6, 3, 6, 7, 1, 5, 6, 1, 6, 2, 4, 0, 3, 4, 3, 7};

// スカイボックスとIBLで使用する環境テクスチャを読み込む。
// また、スカイボックス描画用の頂点バッファとインデックスバッファを作成する。
EnvironmentMap::EnvironmentMap(ID3D11Device* device, UINT width, UINT height)
{
    D3D11_TEXTURE2D_DESC texture2d_desc{};
    texture2d_desc.Width = 1280;
    texture2d_desc.Height = 720;
    texture2d_desc.MipLevels = 1;
    texture2d_desc.ArraySize = 1;
    texture2d_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    texture2d_desc.SampleDesc.Count = 1;
    texture2d_desc.SampleDesc.Quality = 0;
    texture2d_desc.Usage = D3D11_USAGE_DEFAULT;
    texture2d_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    texture2d_desc.CPUAccessFlags = 0;
    texture2d_desc.MiscFlags = 0;

    // スカイボックスの頂点情報をGPUに渡すための頂点バッファを作成する。
    {
        D3D11_BUFFER_DESC vb_desc{};
        vb_desc.Usage = D3D11_USAGE_DYNAMIC;
        vb_desc.ByteWidth = sizeof(vertices);
        vb_desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        vb_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        D3D11_SUBRESOURCE_DATA vb_data{};
        vb_data.pSysMem = vertices;

        device->CreateBuffer(&vb_desc, &vb_data, sky_box_vertex_buffer_.GetAddressOf());
    }

    // 三角形を構成する頂点の順番をGPUに渡すためのインデックスバッファを作成する。
    {
        D3D11_BUFFER_DESC ib_desc{};
        ib_desc.Usage = D3D11_USAGE_DEFAULT;
        ib_desc.ByteWidth = sizeof(indices);
        ib_desc.BindFlags = D3D11_BIND_INDEX_BUFFER;

        D3D11_SUBRESOURCE_DATA ib_data{};
        ib_data.pSysMem = indices;

        device->CreateBuffer(&ib_desc, &ib_data, sky_box_index_buffer_.GetAddressOf());
    }

    // 環境テクスチャの読み込み
    LoadTextureFromFile(device, L"./resources/environments/environment_map_textures/skybox.dds",
                        env_map_.GetAddressOf(), &texture2d_desc);
    LoadTextureFromFile(device, L"./resources/environments/environment_map_textures/diffuse_iem.dds",
                        diffuse_iem_.GetAddressOf(), &texture2d_desc);
    LoadTextureFromFile(device, L"./resources/environments/environment_map_textures/specular_pmrem.dds",
                        specular_pmrem_.GetAddressOf(), &texture2d_desc);
    LoadTextureFromFile(device, L"./resources/environments/environment_map_textures/lut_ggx.dds",
                        brdf_lut_.GetAddressOf(), &texture2d_desc);
}

// 環境マップを画面全体に描画する。
// シーンの深度情報もシェーダーに渡し、スカイボックスの描画に使用する。
void EnvironmentMap::Render(ID3D11DeviceContext* immediate_context, ID3D11ShaderResourceView* scene_depth)
{
    BindIBLResources(immediate_context);

    RenderState* render_state = Graphics::Instance().GetRenderState();
    render_state->SetBlendState(RenderState::BlendState::NONE);
    render_state->SetDepthStencilState(RenderState::DepthState::TEST);
    render_state->SetRasterizerState(RenderState::RasterizerState::SOLID_CULL_FRONT);

    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    sm.Bind("sky_box_vs");
    sm.Bind("sky_box_ps");

    // NDC座標への変換に、実際の描画領域の幅と高さを使用する。
    D3D11_VIEWPORT viewport{};
    UINT num_viewports{1};
    immediate_context->RSGetViewports(&num_viewports, &viewport);

    float width = Graphics::Instance().GetScreenWidth();
    float height = Graphics::Instance().GetScreenHeight();

    // 左上
    float x0{0};
    float y0{0};

    // 右上
    float x1{0 + width};
    float y1{0};

    // 左下
    float x2{0};
    float y2{0 + height};

    // 右下
    float x3{0 + width};
    float y3{0 + height};

    // スクリーン座標をNDC座標に変換する。
    // Xは左端が-1、右端が+1、Yは上端が+1、下端が-1になる。
    // ビューポートのサイズで割ることで、画面サイズに依存しない座標にする。

    x0 = 2.0f * x0 / viewport.Width - 1.0f;
    y0 = 1.0f - 2.0f * y0 / viewport.Height;

    x1 = 2.0f * x1 / viewport.Width - 1.0f;
    y1 = 1.0f - 2.0f * y1 / viewport.Height;

    x2 = 2.0f * x2 / viewport.Width - 1.0f;
    y2 = 1.0f - 2.0f * y2 / viewport.Height;

    x3 = 2.0f * x3 / viewport.Width - 1.0f;
    y3 = 1.0f - 2.0f * y3 / viewport.Height;

    // 頂点バッファの更新
    // MapでGPUの頂点バッファをCPUから書き換えられる状態にする。
    HRESULT hr{S_OK};
    D3D11_MAPPED_SUBRESOURCE mapped_subresource{};
    hr = immediate_context->Map(sky_box_vertex_buffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped_subresource);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // Mapで取得したメモリを頂点データとして扱う。
    SkyboxVertex* vertices{reinterpret_cast<SkyboxVertex*>(mapped_subresource.pData)};
    if (vertices != nullptr)
    {
        // 画面の四隅に対応する頂点座標を設定する。
        vertices[0].position = {x0, y0, 0};
        vertices[1].position = {x1, y1, 0};
        vertices[2].position = {x2, y2, 0};
        vertices[3].position = {x3, y3, 0};

        // 頂点カラーを白に設定する。
        vertices[0].color = vertices[1].color = vertices[2].color = vertices[3].color = {1, 1, 1, 1};

        // 四隅に対応するテクスチャ座標を設定する。
        vertices[0].texcoord = {0, 0};
        vertices[1].texcoord = {1, 0};
        vertices[2].texcoord = {0, 1};
        vertices[3].texcoord = {1, 1};
    }

    // CPUからの書き込みを終了し、バッファをGPUから使用できる状態に戻す。
    immediate_context->Unmap(sky_box_vertex_buffer_.Get(), 0);

    // 描画に使用するバッファとプリミティブを設定
    UINT stride{sizeof(SkyboxVertex)};
    UINT offset{0};

    immediate_context->IASetVertexBuffers(0, 1, sky_box_vertex_buffer_.GetAddressOf(), &stride, &offset);
    immediate_context->IASetIndexBuffer(sky_box_index_buffer_.Get(), DXGI_FORMAT_R32_UINT, 0);
    immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

    immediate_context->PSSetShaderResources(0, 1, env_map_.GetAddressOf());
    immediate_context->PSSetShaderResources(1, 1, &scene_depth);

    // 4頂点を使ってスカイボックスを描画する。
    immediate_context->Draw(4, 0);

    // 使用したシェーダーリソースの登録を解除
    ID3D11ShaderResourceView* srv[] = {nullptr};
    immediate_context->PSSetShaderResources(0, 1, srv);
    D3D11Helper::ReleasePSSrvs(immediate_context);
    sm.UnBindAll();
}

// IBLで使用する環境テクスチャをピクセルシェーダーに登録する。
// 登録したテクスチャは、マテリアルのライティング計算などで参照される。
void EnvironmentMap::BindIBLResources(ID3D11DeviceContext* immediate_context)
{
    // IBLで使用する4種類のテクスチャをまとめて登録する。
    ID3D11ShaderResourceView* srvs[] = {
        env_map_.Get(),        // 環境マップ
        diffuse_iem_.Get(),    // 拡散反射用の環境マップ
        specular_pmrem_.Get(), // 鏡面反射用の環境マップ
        brdf_lut_.Get(),       // BRDFルックアップテーブル
    };

    // ピクセルシェーダーのスロット32から4つのテクスチャを登録する。
    immediate_context->PSSetShaderResources(32, 4, srvs);
}
#include "cascaded_shadowmaps.h"

#include <array>
#include <memory>
#include <imgui.h>

#include "engine/resource/buffer/constants_buffer.h"
#include "engine/system/utility/imgui_helper.h"

#include "engine/renderer/render_context.h"

using namespace DirectX;
using namespace ImGuiHelper;

std::array<XMFLOAT4, 8> ExtractFrustumCorners(const XMFLOAT4X4& view, const XMFLOAT4X4& projection)
{
    // NDC空間におけるフラスタムの8頂点を定義する
    // X,Yは画面上の位置、Zは深度を表し、各軸の組み合わせで8頂点を表現する
    std::array<XMFLOAT4, 8> frustumCorners = {XMFLOAT4{-1.0f, -1.0f, -1.0f, 1.0f}, XMFLOAT4{-1.0f, -1.0f, 1.0f, 1.0f},
                                              XMFLOAT4{-1.0f, 1.0f, -1.0f, 1.0f},  XMFLOAT4{-1.0f, 1.0f, 1.0f, 1.0f},
                                              XMFLOAT4{1.0f, -1.0f, -1.0f, 1.0f},  XMFLOAT4{1.0f, -1.0f, 1.0f, 1.0f},
                                              XMFLOAT4{1.0f, 1.0f, -1.0f, 1.0f},   XMFLOAT4{1.0f, 1.0f, 1.0f, 1.0f}};

    // ビュー行列とプロジェクション行列の積を逆行列にする
    // ワールド座標からNDC空間へ変換する処理を逆にたどることで、NDC空間からワールド空間へ戻せる
    const DirectX::XMMATRIX inv_view_projection =
        DirectX::XMMatrixInverse(NULL, DirectX::XMLoadFloat4x4(&view) * DirectX::XMLoadFloat4x4(&projection));

    // 8頂点それぞれをNDC空間からワールド空間へ変換する
    for (std::array<DirectX::XMFLOAT4, 8>::reference frustumCorner : frustumCorners)
    {
        DirectX::XMStoreFloat4(&frustumCorner, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat4(&frustumCorner),
                                                                                inv_view_projection));
    }

    return frustumCorners;
}

CascadedShadowMaps::CascadedShadowMaps(ID3D11Device* device, UINT width, UINT height, UINT cascade_count)
    : cascade_count_(cascade_count), cascaded_matrices_(cascade_count), cascaded_plane_distances_(cascade_count + 1),
      width_(static_cast<float>(width))
{
    HRESULT hr = S_OK;

    // 深度テクスチャの生成 ----------------------------------------------
    // カスケードごとに深度を保存するためのテクスチャ配列を作成する
    // R32_TYPELESS : DSVとSRVの両方から異なる形式でアクセスするため、形式を固定しない
    // ------------------------------------------------------------------
    D3D11_TEXTURE2D_DESC texture2dDesc = {};
    texture2dDesc.Width = width;
    texture2dDesc.Height = height;
    texture2dDesc.MipLevels = 1;
    texture2dDesc.ArraySize = cascade_count;
    texture2dDesc.Format = DXGI_FORMAT_R32_TYPELESS;
    texture2dDesc.SampleDesc.Count = 1;
    texture2dDesc.SampleDesc.Quality = 0;
    texture2dDesc.Usage = D3D11_USAGE_DEFAULT;
    texture2dDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    texture2dDesc.CPUAccessFlags = 0;
    texture2dDesc.MiscFlags = 0;
    hr = device->CreateTexture2D(&texture2dDesc, 0, depth_stencil_buffer_.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // 深度ステンシルビューの生成 ----------------------------------------
    // Texture2DArrayを指定することで、複数のカスケードを配列として扱う
    // ------------------------------------------------------------------
    D3D11_DEPTH_STENCIL_VIEW_DESC depthStencilViewDesc = {};
    depthStencilViewDesc.Format = DXGI_FORMAT_D32_FLOAT;
    depthStencilViewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
    depthStencilViewDesc.Texture2DArray.FirstArraySlice = 0;
    depthStencilViewDesc.Texture2DArray.ArraySize = static_cast<UINT>(cascade_count);
    depthStencilViewDesc.Texture2DArray.MipSlice = 0;
    depthStencilViewDesc.Flags = 0;
    hr = device->CreateDepthStencilView(depth_stencil_buffer_.Get(), &depthStencilViewDesc,
                                        depth_stencil_view_.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // シェーダーリソースビューの生成
    D3D11_SHADER_RESOURCE_VIEW_DESC shaderResourceViewDesc = {};
    shaderResourceViewDesc.Format = DXGI_FORMAT_R32_FLOAT;
    shaderResourceViewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
    shaderResourceViewDesc.Texture2DArray.ArraySize = static_cast<UINT>(cascade_count);
    shaderResourceViewDesc.Texture2DArray.MipLevels = 1;
    shaderResourceViewDesc.Texture2DArray.FirstArraySlice = 0;
    shaderResourceViewDesc.Texture2DArray.MostDetailedMip = 0;
    hr = device->CreateShaderResourceView(depth_stencil_buffer_.Get(), &shaderResourceViewDesc,
                                          shader_resource_view_.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // ビューポートの設定
    viewport_.Width = static_cast<float>(width);
    viewport_.Height = static_cast<float>(height);
    viewport_.MinDepth = 0.0f;
    viewport_.MaxDepth = 1.0f;
    viewport_.TopLeftX = 0.0f;
    viewport_.TopLeftY = 0.0f;

    // シャドウ描画に使用する定数バッファを生成する
    shadow_cb_ = std::make_unique<ConstantBuffer<ShadowConstants>>(device);
}

// デストラクタ --------------------------------------------------------------
CascadedShadowMaps::~CascadedShadowMaps() {}

void CascadedShadowMaps::OnResize(ID3D11Device* device, UINT width, UINT height)
{
    HRESULT hr = S_OK;

    // 新しいサイズで深度テクスチャを再生成する
    D3D11_TEXTURE2D_DESC texture2dDesc = {};
    texture2dDesc.Width = width;
    texture2dDesc.Height = height;
    texture2dDesc.MipLevels = 1;
    texture2dDesc.ArraySize = cascade_count_;
    texture2dDesc.Format = DXGI_FORMAT_R32_TYPELESS;
    texture2dDesc.SampleDesc.Count = 1;
    texture2dDesc.SampleDesc.Quality = 0;
    texture2dDesc.Usage = D3D11_USAGE_DEFAULT;
    texture2dDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    texture2dDesc.CPUAccessFlags = 0;
    texture2dDesc.MiscFlags = 0;
    hr = device->CreateTexture2D(&texture2dDesc, 0, depth_stencil_buffer_.ReleaseAndGetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // 深度テスト用のDSVを再生成する
    D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
    dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
    dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
    dsvDesc.Texture2DArray.FirstArraySlice = 0;
    dsvDesc.Texture2DArray.ArraySize = cascade_count_;
    dsvDesc.Texture2DArray.MipSlice = 0;
    dsvDesc.Flags = 0;
    hr = device->CreateDepthStencilView(depth_stencil_buffer_.Get(), &dsvDesc,
                                        depth_stencil_view_.ReleaseAndGetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // シェーダーから深度情報を読み取るためのSRVを再生成する
    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = DXGI_FORMAT_R32_FLOAT;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
    srvDesc.Texture2DArray.ArraySize = cascade_count_;
    srvDesc.Texture2DArray.MipLevels = 1;
    srvDesc.Texture2DArray.FirstArraySlice = 0;
    srvDesc.Texture2DArray.MostDetailedMip = 0;
    hr = device->CreateShaderResourceView(depth_stencil_buffer_.Get(), &srvDesc,
                                          shader_resource_view_.ReleaseAndGetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // ビューポートを新しいサイズに更新する
    viewport_.Width = static_cast<float>(width);
    viewport_.Height = static_cast<float>(height);
    viewport_.MinDepth = 0.0f;
    viewport_.MaxDepth = 1.0f;
    viewport_.TopLeftX = 0.0f;
    viewport_.TopLeftY = 0.0f;

    width_ = static_cast<float>(width);
}

void CascadedShadowMaps::Active(const RenderContext& rc, float critical_depth_value)
{
    ShadowConstants* data = shadow_cb_->GetData();

    // シャドウマップの描画後に元の描画設定へ戻せるように保存する
    rc.immediate_context->RSGetViewports(&viewport_count_, cached_viewports_);
    rc.immediate_context->OMGetRenderTargets(1, cached_rtv_.ReleaseAndGetAddressOf(),
                                             cached_dsv_.ReleaseAndGetAddressOf());

    // プロジェクション行列からカメラの描画範囲を求める
    float m33 = rc.projection._33;
    float m43 = rc.projection._43;
    float zn = -m43 / m33;
    float zf = (m33 * zn) / (m33 - 1);

    // 指定された深度がある場合、Farをその範囲までに制限する
    // 不必要に遠い範囲までシャドウを計算しないことで、解像度を有効活用する
    zf = critical_depth_value > 0 ? std::min(zf, critical_depth_value) : zf;

    // カスケード分割距離の計算 -----------------------------------------
    // NearからFarまでを対数分割と均等分割の組み合わせで分割する
    // 対数分割はカメラに近い範囲を細かく、均等分割は全体を均等に分割する
    // ------------------------------------------------------------------
    for (size_t cascade_index = 0; cascade_index < cascade_count_; ++cascade_index)
    {
        // 対数分割した場合の距離を求める
        float idc = cascade_index / static_cast<float>(cascade_count_);
        float logarithmic_split_scheme = zn * pow(zf / zn, idc);

        // 均等分割した場合の距離を求める
        float uniform_split_scheme = zn + (zf - zn) * idc;

        // 2種類の分割方法をウェイトで混ぜ合わせる
        // split_scheme_weight_が大きいほど対数分割に近づく
        cascaded_plane_distances_.at(cascade_index) =
            logarithmic_split_scheme * split_scheme_weight_ + uniform_split_scheme * (1 - split_scheme_weight_);
    }

    // 最初と最後の分割距離をNearとFarに合わせる
    cascaded_plane_distances_.at(0) = zn;
    cascaded_plane_distances_.at(cascade_count_) = zf;

    // カスケードごとのライト行列の計算 -------------------------------
    // 各カスケードが担当するカメラの範囲を、ライトから見た範囲へ変換する
    // ------------------------------------------------------------------
    for (size_t cascade_index = 0; cascade_index < cascade_count_; ++cascade_index)
    {
        // カスケードに対応するNear・Farを設定する
        // fit_to_cascade_がfalseの場合は、Nearをカメラ全体のNearにする
        float near_plane = fit_to_cascade_ ? cascaded_plane_distances_.at(cascade_index) : zn;
        float far_plane = cascaded_plane_distances_.at(cascade_index + 1);

        // カスケードの範囲に合わせてプロジェクション行列のNear・Farを変更する
        DirectX::XMFLOAT4X4 cascaded_projection = rc.projection;
        cascaded_projection._33 = far_plane / (far_plane - near_plane);
        cascaded_projection._43 = -near_plane * far_plane / (far_plane - near_plane);

        // カスケードの範囲に対応するフラスタムの8頂点をワールド座標で取得する
        // この8頂点を使って、ライトから見た描画範囲を求める
        std::array<DirectX::XMFLOAT4, 8> corners = ExtractFrustumCorners(rc.view, cascaded_projection);

        // 8頂点の平均位置からカスケードの中心を求める
        // ライト用ビュー行列の注視点として使用する
        DirectX::XMFLOAT4 center = {0, 0, 0, 1};
        for (DirectX::XMFLOAT4 corner : corners)
        {
            center.x += corner.x;
            center.y += corner.y;
            center.z += corner.z;
        }
        center.x /= corners.size();
        center.y /= corners.size();
        center.z /= corners.size();

        // ライト用ビュー行列の生成 ------------------------------------
        // カスケードの中心をライト方向から見たときの座標系を作成する
        // ----------------------------------------------------------------
        DirectX::XMMATRIX V;
        V = DirectX::XMMatrixLookAtLH(
            DirectX::XMVectorSet(center.x - rc.light_direction.x, center.y - rc.light_direction.y,
                                 center.z - rc.light_direction.z, 1.0f),
            DirectX::XMVectorSet(center.x, center.y, center.z, 1.0f), DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));

        // ライト空間でのフラスタムの範囲を求める -----------------------
        // 8頂点をライト空間へ変換し、各軸の最小値と最大値を求める
        // ----------------------------------------------------------------
        float min_x = std::numeric_limits<float>::max();
        float max_x = std::numeric_limits<float>::lowest();
        float min_y = std::numeric_limits<float>::max();
        float max_y = std::numeric_limits<float>::lowest();
        float min_z = std::numeric_limits<float>::max();
        float max_z = std::numeric_limits<float>::lowest();

        for (DirectX::XMFLOAT4 corner : corners)
        {
            DirectX::XMStoreFloat4(&corner, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat4(&corner), V));
            min_x = std::min(min_x, corner.x);
            max_x = std::max(max_x, corner.x);
            min_y = std::min(min_y, corner.y);
            max_y = std::max(max_y, corner.y);
            min_z = std::min(min_z, corner.z);
            max_z = std::max(max_z, corner.z);
        }

        // シャドウマップの深度範囲の調整 -------------------------------
        // ライト空間のZ方向の範囲を拡張し、影を計算する対象を調整する
        // ----------------------------------------------------------------
        z_mult_ = std::max<float>(1.0f, z_mult_);

        // Z方向の最小値を調整する
        if (min_z < 0)
        {
            min_z *= z_mult_;
        }
        else
        {
            min_z /= z_mult_;
        }

        // Z方向の最大値を調整する
        if (max_z < 0)
        {
            max_z /= z_mult_;
        }
        else
        {
            max_z *= z_mult_;
        }

        // カスケードごとのライト空間におけるNear・Farを保存する
        data->light_near[cascade_index] = min_z;
        data->light_far[cascade_index] = max_z;

        // シャドウマップの投影範囲とテクセルサイズを求める ----------
        // X・Y方向の範囲から、正射影の範囲と1テクセルの大きさを計算する
        // ----------------------------------------------------------------
        float cascade_width = max_x - min_x;
        float cascade_height = max_y - min_y;

        float shadowmap_size = static_cast<float>(width_);

        // シャドウマップの1テクセルがライト空間で占める大きさを求める
        float texel_world_size = cascade_width / shadowmap_size;

        // カスケードごとのテクセルサイズを定数バッファへ保存する
        data->cascade_texel_size[cascade_index] = texel_world_size;

        // 正射影行列の生成 --------------------------------------------
        // ライト空間の範囲を覆う正射影行列を作成する
        // 透視投影ではなく正射影を使うことで、ライトからの距離によって大きさが変化しない
        // ----------------------------------------------------------------
        DirectX::XMMATRIX P = DirectX::XMMatrixOrthographicOffCenterLH(min_x, max_x, min_y, max_y, min_z, max_z);

        // ビュー行列とプロジェクション行列を掛け合わせ、カスケードの変換行列を保存する
        data->cascaded_matrices[cascade_index] = {};
        DirectX::XMStoreFloat4x4(&data->cascaded_matrices[cascade_index], V * P);
    }

    // シェーダーでカスケードを選択するための境界距離を渡す
    data->cascaded_plane_distances[0] = cascaded_plane_distances_.at(1);
    data->cascaded_plane_distances[1] = cascaded_plane_distances_.at(2);
    data->cascaded_plane_distances[2] = cascaded_plane_distances_.at(3);
    data->cascaded_plane_distances[3] = cascaded_plane_distances_.at(4);

    shadow_cb_->UpdateBuffer(rc.immediate_context, SHADOW_CB_SLOT);

    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> null_rtv;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> null_dsv;

    rc.immediate_context->ClearDepthStencilView(depth_stencil_view_.Get(), D3D11_CLEAR_DEPTH, 1, 0);
    rc.immediate_context->OMSetRenderTargets(1, null_rtv.GetAddressOf(), depth_stencil_view_.Get());
    rc.immediate_context->RSSetViewports(1, &viewport_);
}

void CascadedShadowMaps::Deactive(ID3D11DeviceContext* immediate_context)
{
    // Activeで退避しておいたビューポートとレンダーターゲットを復元する
    immediate_context->RSSetViewports(viewport_count_, cached_viewports_);

    ID3D11RenderTargetView* rtv = cached_rtv_.Get();
    immediate_context->OMSetRenderTargets(1, &rtv, cached_dsv_.Get());
}

void CascadedShadowMaps::Clear(ID3D11DeviceContext* immediate_context)
{
    // 深度バッファを1.0（最も遠い深度）で初期化する
    immediate_context->ClearDepthStencilView(depth_stencil_view_.Get(), D3D11_CLEAR_DEPTH, 1, 0);
}

void CascadedShadowMaps::DrawGUI()
{
    auto* data = shadow_cb_->GetData();

    // カスケードシャドウの設定項目を表示する
    if (ImGui::TreeNodeEx(L("cascade shadow parameter", "カスケードシャドウ設定"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Checkbox(L("debug", "デバッグ"), &data->debug);
        ImGui::DragFloat(L("split scheme weight", "分割ウェイト"), &split_scheme_weight_, 0.01f, 0.0f, 1.0f);
        ImGui::DragFloat(L("z mult", "Z倍率"), &z_mult_, 0.1f, 0.0f, 50.0f);
        ImGui::Checkbox(L("fit to cascade_", "カスケードにフィット"), &fit_to_cascade_);
        ImGui::DragFloat(L("shadow bias", "シャドウバイアス"), &data->shadow_bias, 0.0001f, 0.0f, 1.0f, "%.5f");
        ImGui::ColorEdit3(L("shadow color", "シャドウカラー"), &data->shadow_color.x);
        ImGui::DragFloat(L("pcf radius", "PCF半径"), &data->pcf_radius, 0.1f, 0.0f, 20.0f, "%.5f");

        ImGui::Image(reinterpret_cast<ImTextureID>(shader_resource_view_.Get()), ImVec2{256, 256});

        ImGui::TreePop();
    }
}

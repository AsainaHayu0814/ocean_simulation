#include "camera.h"

using namespace DirectX;

// コンストラクタ
Camera::Camera()
{
    // 初期プロジェクション行列を設定する
    SetPerspectiveFov(
        XMConvertToRadians(45.0f),
        1280.0f / 720.0f,
        0.01f,
        1000.0f);

    // 初期カメラ位置と注視点を設定する
    SetLookAt(
        XMFLOAT3(0.0f, 0.0f, -5.0f),
        XMFLOAT3(0.0f, 0.0f, 0.0f),
        XMFLOAT3(0.0f, 1.0f, 0.0f));
}

void Camera::SetLookAt(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& focus, const DirectX::XMFLOAT3& up)
{
    //視点、注視点、上方向からビュー行列を作成
    DirectX::XMVECTOR Eye = DirectX::XMLoadFloat3(&eye); //フロート型がベクトルに変換
    DirectX::XMVECTOR Focus = DirectX::XMLoadFloat3(&focus);
    DirectX::XMVECTOR Up = DirectX::XMLoadFloat3(&up);
    DirectX::XMMATRIX View = DirectX::XMMatrixLookAtLH(Eye, Focus, Up);
    DirectX::XMStoreFloat4x4(&view_, View); //store XMMATRIXからFLOATデータに変換

    //カメラの方向を取り出す
    this->right_.x = view_._11;
    this->right_.y = view_._21;
    this->right_.z = view_._31;

    this->up_.x = view_._12;
    this->up_.y = view_._22;
    this->up_.z = view_._32;

    this->front_.x = view_._13;
    this->front_.y = view_._23;
    this->front_.z = view_._33;

    //視点、注視点を保存
    this->eye_ = eye;
    this->focus_ = focus;
}

void Camera::SetPerspectiveFov(float fovY, float aspect, float near_z, float far_z)
{
    //画角、画面比率、クリップ距離からプロジェクション行列を作成
    DirectX::XMMATRIX projection = DirectX::XMMatrixPerspectiveFovLH(fovY, aspect, near_z, far_z);
    DirectX::XMStoreFloat4x4(&projection_, projection);
}

DirectX::BoundingFrustum Camera::GetFrustum() const
{
    using namespace DirectX;

    BoundingFrustum frustum;
    BoundingFrustum::CreateFromMatrix(frustum, XMLoadFloat4x4(&projection_));
    XMMATRIX inv_view = XMMatrixInverse(nullptr, XMLoadFloat4x4(&view_));
    frustum.Transform(frustum, inv_view);

    return frustum;
}

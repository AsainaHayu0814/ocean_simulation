#ifndef CAMERA_H_
#define CAMERA_H_

#include <DirectXMath.h>
#include <DirectXCollision.h>

class Camera
{
public:
    // コンストラクタ
    Camera();

    // デストラクタ
    ~Camera() = default;

    // カメラの注視点を設定する
    void SetLookAt(
        const DirectX::XMFLOAT3& eye,
        const DirectX::XMFLOAT3& focus,
        const DirectX::XMFLOAT3& up);

    // プロジェクション行列を設定する
    void SetPerspectiveFov(
        float fov_y,
        float aspect,
        float near_z,
        float far_z);

    // ビュー行列を取得する
    const DirectX::XMFLOAT4X4& GetView() const { return view_; }

    // プロジェクション行列を取得する
    const DirectX::XMFLOAT4X4& GetProjection() const { return projection_; }

    // カメラの位置を取得する
    const DirectX::XMFLOAT3& GetEye() const { return eye_; }

    // 注視点を取得する
    const DirectX::XMFLOAT3& GetFocus() const { return focus_; }

    // カメラの上方向を取得する
    const DirectX::XMFLOAT3& GetUp() const { return up_; }

    // カメラの前方向を取得する
    const DirectX::XMFLOAT3& GetFront() const { return front_; }

    // カメラの右方向を取得する
    const DirectX::XMFLOAT3& GetRight() const { return right_; }

    // カメラの前方向を設定する
    void SetFront(const DirectX::XMFLOAT3& front) { front_ = front; }

    // カメラの視錐台を取得する
    DirectX::BoundingFrustum GetFrustum() const;

private:
    // ビュー行列
    DirectX::XMFLOAT4X4 view_;

    // プロジェクション行列
    DirectX::XMFLOAT4X4 projection_;

    // カメラの位置
    DirectX::XMFLOAT3 eye_;

    // 注視点
    DirectX::XMFLOAT3 focus_;

    // カメラの上方向
    DirectX::XMFLOAT3 up_;

    // カメラの前方向
    DirectX::XMFLOAT3 front_;

    // カメラの右方向
    DirectX::XMFLOAT3 right_;
};

#endif

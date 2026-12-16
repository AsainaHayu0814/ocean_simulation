#include "camera_component.h"

#include <imgui.h>

// カメラの更新
void CameraComponent::Update(float elapsed_time)
{
    // 現時点ではカメラ情報の更新処理は行わない
}

// カメラの位置を取得する
const DirectX::XMFLOAT3& CameraComponent::GetEye() const
{
    return camera_.GetEye();
}

// カメラの注視点を取得する
const DirectX::XMFLOAT3& CameraComponent::GetFocus() const
{
    return camera_.GetFocus();
}

// ビュー行列を取得する
const DirectX::XMFLOAT4X4& CameraComponent::GetView() const
{
    return camera_.GetView();
}

// プロジェクション行列を取得する
const DirectX::XMFLOAT4X4& CameraComponent::GetProjection() const
{
    return camera_.GetProjection();
}

// カメラの前方向を取得する
DirectX::XMFLOAT3 CameraComponent::GetForward() const
{
    return camera_.GetFront();
}

// カメラの右方向を取得する
DirectX::XMFLOAT3 CameraComponent::GetRight() const
{
    return camera_.GetRight();
}

// カメラの上方向を取得する
DirectX::XMFLOAT3 CameraComponent::GetUp() const
{
    return camera_.GetUp();
}

// カメラの視錐台を取得する
DirectX::BoundingFrustum CameraComponent::GetFrustum() const
{
    return camera_.GetFrustum();
}

// Inspector
void CameraComponent::DrawInspector()
{
    const auto& eye = GetEye();
    const auto& focus = GetFocus();

    ImGui::Text("Position: %.2f, %.2f, %.2f", eye.x, eye.y, eye.z);
    ImGui::Text("Focus: %.2f, %.2f, %.2f", focus.x, focus.y, focus.z);
}

void CameraComponent::DrawDemoGUI()
{
}

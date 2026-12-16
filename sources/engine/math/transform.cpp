#include "transform.h"
#include <imgui.h>
#include "engine/editor/editor_gui.h"
#include "engine/system/utility/imgui_helper.h"

void Transform::UpdateTransform()
{
    using namespace DirectX;

    // スケールファクター
    XMMATRIX C = DirectX::XMLoadFloat4x4(&kCoordinateSystemTransform[static_cast<int>(coordinate_system_)]) * DirectX::XMMatrixScaling(scale_factor_, scale_factor_, scale_factor_);
    // スケール
    XMMATRIX S = DirectX::XMMatrixScaling(scale_.x, scale_.y, scale_.z);
    // ローテーション(クォータニオン)
    XMMATRIX R = DirectX::XMMatrixRotationRollPitchYaw(rotation_.x, rotation_.y, rotation_.z);
    // ポジション
    XMMATRIX T = DirectX::XMMatrixTranslation(position_.x, position_.y, position_.z);
    // 行列の計算(ローカル座標)
    XMMATRIX W = C * S * R * T;

    XMStoreFloat4x4(&world_, W);
}

void Transform::DrawInspector()
{
    using ImGuiHelper::L;

    // The header ("Transform" bar with the Reset menu) is drawn by the caller
    // (GameObject::DrawInspector); only the fields are drawn here.
    EditorGui::Vec3(L("Position", "位置"), &position_.x, 0.1f);
    // rotation_ holds radians (x=pitch, y=yaw, z=roll); shown in degrees
    EditorGui::Vec3Rotation(L("Rotation", "回転"), &rotation_.x);
    EditorGui::Vec3(L("Scale", "スケール"), &scale_.x, 0.01f);
    EditorGui::Float(L("Scale Factor", "スケール係数"), &scale_factor_, 0.01f);
}

void Transform::ResetInspector()
{
    position_ = {0, 0, 0};
    rotation_ = {0, 0, 0, 1};
    scale_ = {1, 1, 1};
    scale_factor_ = 1;
}

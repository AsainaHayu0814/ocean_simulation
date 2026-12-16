#include "camera_controller.h"

#include <imgui.h>
#include "engine/editor/editor_gui.h"

#include "engine/core/graphics.h"
#include "engine/system/input/input.h"
#include "engine/system/input/keyboard.h"
#include "engine/system/input/mouse.h"

#include <cmath>

namespace
{
    constexpr float kMaxPitch = DirectX::XMConvertToRadians(89.0f);
    constexpr float kSeaLevel = 0.0f;
    constexpr float kCameraMinHeight = kSeaLevel + 5.0f;
}

float DeltaAngle(float a, float b)
{
    float d = b - a;

    while (d > DirectX::XM_PI)
        d -= DirectX::XM_2PI;

    while (d < -DirectX::XM_PI)
        d += DirectX::XM_2PI;

    return d;
}

void CameraController::Update(float elapsed_time)
{
    ImGuiIO& io = ImGui::GetIO();

    bool block_camera_input =
        io.WantCaptureMouse && is_initialized;

    Mouse& mouse = Input::Instance().GetMouse();
    Keyboard& keyboard = Input::Instance().GetKeyboard();

    int dx = mouse.GetPositionX() - mouse.GetOldPositionX();
    int dy = mouse.GetPositionY() - mouse.GetOldPositionY();

    bool right_down =
        (mouse.GetButton() & Mouse::BTN_RIGHT);

    float rotate_speed = 0.005f;

    float current_move_speed = move_speed_;

    //=================================================
    // 入力処理だけ止める
    //=================================================
    if (!block_camera_input)
    {
        // 回転
        if (right_down)
        {
            target_angle_.y += dx * rotate_speed;
            target_angle_.x += dy * rotate_speed;

            target_angle_.x = std::max<float>(
                -kMaxPitch, std::min<float>(target_angle_.x, kMaxPitch));

            target_angle_.y =
                std::fmod(target_angle_.y, DirectX::XM_2PI);

            if (target_angle_.y < -DirectX::XM_PI)
                target_angle_.y += DirectX::XM_2PI;
            else if (target_angle_.y > DirectX::XM_PI)
                target_angle_.y -= DirectX::XM_2PI;
        }

        // 速度変更
        if (keyboard.GetKey(VK_SHIFT))
        {
            current_move_speed *= 3.0f;
        }

        // 現在の角度から移動方向生成
        DirectX::XMMATRIX moveRot =
            DirectX::XMMatrixRotationRollPitchYaw(
                angle_.x,
                angle_.y,
                0);

        DirectX::XMFLOAT3 front;
        DirectX::XMFLOAT3 up;
        DirectX::XMFLOAT3 right;

        DirectX::XMStoreFloat3(&front, moveRot.r[2]);
        DirectX::XMStoreFloat3(&up, moveRot.r[1]);
        DirectX::XMStoreFloat3(&right, moveRot.r[0]);

        // 移動
        if (right_down)
        {
            if (keyboard.GetKey('W'))
            {
                target_position_.x += front.x * current_move_speed * elapsed_time;
                target_position_.y += front.y * current_move_speed * elapsed_time;
                target_position_.z += front.z * current_move_speed * elapsed_time;
            }

            if (keyboard.GetKey('S'))
            {
                target_position_.x -= front.x * current_move_speed * elapsed_time;
                target_position_.y -= front.y * current_move_speed * elapsed_time;
                target_position_.z -= front.z * current_move_speed * elapsed_time;
            }

            if (keyboard.GetKey('A'))
            {
                target_position_.x -= right.x * current_move_speed * elapsed_time;
                target_position_.y -= right.y * current_move_speed * elapsed_time;
                target_position_.z -= right.z * current_move_speed * elapsed_time;
            }

            if (keyboard.GetKey('D'))
            {
                target_position_.x += right.x * current_move_speed * elapsed_time;
                target_position_.y += right.y * current_move_speed * elapsed_time;
                target_position_.z += right.z * current_move_speed * elapsed_time;
            }

            if (keyboard.GetKey('Q'))
            {
                target_position_.x -= up.x * current_move_speed * elapsed_time;
                target_position_.y -= up.y * current_move_speed * elapsed_time;
                target_position_.z -= up.z * current_move_speed * elapsed_time;
            }

            if (keyboard.GetKey('E'))
            {
                target_position_.x += up.x * current_move_speed * elapsed_time;
                target_position_.y += up.y * current_move_speed * elapsed_time;
                target_position_.z += up.z * current_move_speed * elapsed_time;
            }
        }
    }

#if _DEBUG
#else
    // 海面より下には行かない
    position_.y = std::max<float>(position_.y, kCameraMinHeight);

    if (target_position_.y < kCameraMinHeight)
    {
        target_position_.y = kCameraMinHeight;

        if (position_.y < kCameraMinHeight)
            position_.y = kCameraMinHeight;
    }
#endif

    //DirectX::XMMATRIX rot =
    //    DirectX::XMMatrixRotationRollPitchYaw(
    //        angle_.x,
    //        angle_.y,
    //        0);

    //float move_t =
    //    1.0f - expf(-move_smooth_ * elapsed_time);

    //    Camera::Instance().SetPerspectiveFov(
    //        fov_y_,
    //        Graphics::Instance().GetViewPort().Width /
    //        Graphics::Instance().GetViewPort().Height,
    //        near_z_,
    //        far_z_);

    //    dirty_projection_ = false;

    //    is_initialized = true;
}

void CameraController::DrawGUI()
{
    using EditorGui::T;

    if (EditorGui::Vec3(T("Position", "位置"), &position_.x))
    {
        target_position_ = position_;
    }

    // angle_ is radians; shown in degrees
    if (EditorGui::Vec3Rotation(T("Angle", "角度"), &angle_.x))
    {
        target_angle_ = angle_;
    }

    float fov_deg = DirectX::XMConvertToDegrees(fov_y_);

    bool changed = false;
    changed |= EditorGui::Slider(T("FOV (deg)", "視野角(度)"), &fov_deg, 10.0f, 120.0f, "%.1f");
    changed |= EditorGui::Float(T("Near", "ニアクリップ"), &near_z_, 0.01f, 0.001f, 100.0f, "%.4f");
    changed |= EditorGui::Float(T("Far", "ファークリップ"), &far_z_, 1.0f, 1.0f, 10000.0f, "%.1f");

    // 値の正規化（near < far を保証）
    if (changed)
    {
        fov_y_ = DirectX::XMConvertToRadians(fov_deg);

        // near/far の破綻を防ぐ
        near_z_ = std::max<float>(0.0001f, near_z_);
        far_z_ = std::max<float>(far_z_, near_z_ + 0.001f);

        dirty_projection_ = true;
    }

    EditorGui::Float(T("Move Speed", "移動速度"), &move_speed_, 0.2f, 0.5f, 50.0f);
}

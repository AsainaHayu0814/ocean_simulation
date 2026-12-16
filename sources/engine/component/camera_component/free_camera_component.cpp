#include "free_camera_component.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>

#include "camera_component.h"
#include "engine/object/game_object.h"
#include "engine/system/input/input.h"
#include "engine/system/input/keyboard.h"
#include "engine/system/input/mouse.h"
#include "engine/system/utility/imgui_helper.h"
#include "engine/core/graphics.h"

using namespace DirectX;
using namespace ImGuiHelper;

// 操作対象のカメラを設定する
void FreeCameraComponent::SetCameraComponent(CameraComponent* camera)
{
    camera_component_ = camera;
}

// 更新
void FreeCameraComponent::Update(float elapsed_time)
{
    // 経過時間が0以下、またはカメラ未設定なら処理しない
    if (elapsed_time <= 0.0f || !camera_component_)
        return;

    auto& transform = GetGameObject()->GetTransform();

    // 初回、またはTransformが外部(Inspector等)から変更された場合はTransformに同期する
    if (!is_initialized_ || IsTransformChangedExternally(transform))
    {
        SyncFromTransform(transform);
        is_initialized_ = true;
    }

    // 入力に応じて目標位置・角度を更新する
    UpdateInput(elapsed_time);

    // スムージングしてTransformへ書き込む
    UpdateTransform(elapsed_time);

    // Transformからカメラのビューを設定する
    UpdateCameraView();

    // プロジェクション行列を更新する
    if (dirty_projection_)
        UpdateProjection();
}

// Transformから内部状態(位置・pitch/yaw)を取り出す
// ※ Transform::rotation_ はクォータニオンではなくオイラー角(ラジアン)
//    x=pitch, y=yaw, z=roll
void FreeCameraComponent::SyncFromTransform(const Transform& transform)
{
    position_ = target_position_ = transform.GetPosition();

    const XMFLOAT4& r = transform.GetRotation();

    target_angle_ = {std::clamp(r.x, min_angle_x_, max_angle_x_), r.y, r.z};

    angle_ = target_angle_;

    last_written_position_ = position_;
    last_written_rotation_ = {target_angle_.x, target_angle_.y, target_angle_.z, 1.0f};
}

// 自分が書き込んだ値と違えば、外部から動かされたと判断する
bool FreeCameraComponent::IsTransformChangedExternally(const Transform& transform) const
{
    const XMFLOAT3& p = transform.GetPosition();
    const XMFLOAT4& r = transform.GetRotation();

    auto differs = [](float a, float b)
    { return std::abs(a - b) > 1e-4f; };

    return differs(p.x, last_written_position_.x) ||
           differs(p.y, last_written_position_.y) ||
           differs(p.z, last_written_position_.z) ||
           differs(r.x, last_written_rotation_.x) ||
           differs(r.y, last_written_rotation_.y) ||
           differs(r.z, last_written_rotation_.z);
}

// 入力処理
void FreeCameraComponent::UpdateInput(float elapsed_time)
{
    auto& input = Input::Instance();
    auto& keyboard = input.GetKeyboard();
    auto& mouse = input.GetMouse();

    // ImGuiがマウスを使用していない場合のみ回転する
    const ImGuiIO& io = ImGui::GetIO();
    if (!io.WantCaptureMouse && (mouse.GetButton() & Mouse::BTN_RIGHT))
    {
        const float dx = static_cast<float>(
            mouse.GetPositionX() - mouse.GetOldPositionX());
        const float dy = static_cast<float>(
            mouse.GetPositionY() - mouse.GetOldPositionY());

        target_angle_.y += dx * rotate_speed_;
        target_angle_.x += dy * rotate_speed_;
    }

    // 上下角度を制限する
    target_angle_.x = std::clamp(target_angle_.x, min_angle_x_, max_angle_x_);

    // Shift キーで移動速度を上げる
    float speed = move_speed_;
    if (keyboard.GetKey(VK_SHIFT))
        speed *= 3.0f;

    // 向きは yaw/pitch のみ(GameObjectの回転は SyncFromTransform で取り込み済み)
    const XMMATRIX rotation = XMMatrixRotationRollPitchYaw(angle_.x, angle_.y, angle_.z);

    const XMVECTOR forward = XMVector3TransformNormal(
        XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotation);
    const XMVECTOR right = XMVector3TransformNormal(
        XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), rotation);

    // 上下移動はワールドY方向
    const XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

    XMVECTOR move = XMVectorZero();

    // WASD で前後左右に移動する
    if (keyboard.GetKey('W'))
        move += forward;
    if (keyboard.GetKey('S'))
        move -= forward;
    if (keyboard.GetKey('D'))
        move += right;
    if (keyboard.GetKey('A'))
        move -= right;

    // Q / E で上下に移動する
    if (keyboard.GetKey('E'))
        move += up;
    if (keyboard.GetKey('Q'))
        move -= up;

    // 移動入力がある場合のみ正規化して反映する
    if (XMVectorGetX(XMVector3LengthSq(move)) > 0.0001f)
    {
        move = XMVector3Normalize(move);

        XMVECTOR target = XMLoadFloat3(&target_position_);
        target += move * speed * elapsed_time;

        XMStoreFloat3(&target_position_, target);
    }
}

// スムージングして GameObject の Transform に書き込む
void FreeCameraComponent::UpdateTransform(float elapsed_time)
{
    const float move_t = 1.0f - std::exp(-move_smooth_ * elapsed_time);
    const float rotate_t = 1.0f - std::exp(-rotate_smooth_ * elapsed_time);

    position_.x += (target_position_.x - position_.x) * move_t;
    position_.y += (target_position_.y - position_.y) * move_t;
    position_.z += (target_position_.z - position_.z) * move_t;

    angle_.x += (target_angle_.x - angle_.x) * rotate_t;
    angle_.y += (target_angle_.y - angle_.y) * rotate_t;
    angle_.z += (target_angle_.z - angle_.z) * rotate_t;

#ifndef _DEBUG // 海面より下に移動しないように制限する    
    {
        constexpr float water_height = 4.5f;        
        position_.y = std::max(position_.y, water_height);        
        target_position_.y = std::max(target_position_.y, water_height);
    }
#endif

    // Transformの回転はオイラー角(ラジアン)
    const XMFLOAT4 rotation = {angle_.x, angle_.y, angle_.z, 1.0f};
    
    auto& transform = GetGameObject()->GetTransform();
    transform.SetPosition(position_);
    transform.SetRotation(rotation);

    // 外部変更検知用に、書き込んだ値を保持する
    last_written_position_ = position_;
    last_written_rotation_ = rotation;
}

// Transformからカメラのビューを設定する
// ※ CameraComponent::Update がTransformからビューを作る実装なら、この関数は不要
void FreeCameraComponent::UpdateCameraView()
{
    const auto& transform = GetGameObject()->GetTransform();
    const XMFLOAT3& pos = transform.GetPosition();
    const XMFLOAT4& rot = transform.GetRotation();

    // Transform::UpdateTransform と同じ回転の作り方にそろえる
    const XMMATRIX rotation = XMMatrixRotationRollPitchYaw(angle_.x, angle_.y, angle_.z);

    const XMVECTOR eye = XMLoadFloat3(&pos);
    const XMVECTOR forward = XMVector3TransformNormal(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotation);
    const XMVECTOR up = XMVector3TransformNormal(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), rotation);

    XMFLOAT3 eye_position, focus_position, up_vector;
    XMStoreFloat3(&eye_position, eye);
    XMStoreFloat3(&focus_position, eye + forward * range_);
    XMStoreFloat3(&up_vector, up);

    camera_component_->GetCamera().SetLookAt(eye_position, focus_position, up_vector);    
}

// プロジェクション行列を更新する
void FreeCameraComponent::UpdateProjection()
{
    // ビューポートのサイズを取得する
    const auto& viewport = Graphics::Instance().GetViewPort();

    // アスペクト比を計算する
    const float aspect =
        static_cast<float>(viewport.Width) /
        static_cast<float>(viewport.Height);

    // プロジェクション行列を設定する
    camera_component_->GetCamera().SetPerspectiveFov(
        fov_y_,
        aspect,
        near_z_,
        far_z_);

    dirty_projection_ = false;
}

// Inspector
void FreeCameraComponent::DrawInspector()
{
    // 位置・回転はTransformコンポーネントで編集する
    ImGui::TextDisabled("%s", L("Position / Rotation: edit in Transform", "位置・回転は Transform で編集"));
    
    // 移動速度
    ImGui::DragFloat(L("Move Speed", "移動速度"), &move_speed_, 0.1f, 0.1f, 100.0f);

    // 移動スムージング
    ImGui::DragFloat(L("Move Smooth", "移動スムージング"), &move_smooth_, 0.1f, 0.0f, 50.0f);

    // 回転スムージング
    ImGui::DragFloat(L("Rotate Smooth", "回転スムージング"), &rotate_smooth_, 0.1f, 0.0f, 50.0f);

    // 注視点までの距離
    ImGui::DragFloat(L("Range", "注視点までの距離"), &range_, 0.1f, 0.1f, 500.0f);

    ImGui::Separator();

    // FOV
    float fov_degrees = XMConvertToDegrees(fov_y_);

    if (ImGui::SliderFloat(L("FOV", "視野角"), &fov_degrees, 10.0f, 120.0f))
    {
        fov_y_ = XMConvertToRadians(fov_degrees);
        dirty_projection_ = true;
    }

    // Near / Far
    if (ImGui::DragFloat(L("Near", "ニアクリップ"), &near_z_, 0.01f, 0.01f, 100.0f))
        dirty_projection_ = true;

    if (ImGui::DragFloat(L("Far", "ファークリップ"), &far_z_, 1.0f, 1.0f, 10000.0f))
        dirty_projection_ = true;
}

void FreeCameraComponent::DrawDemoGUI()
{
    // Release にはTransformの欄がないので、ここで位置・回転を編集する
    // (変更は次フレームの IsTransformChangedExternally で内部状態に同期される)
    if (GetGameObject())
    {
        auto& transform = GetGameObject()->GetTransform();

        XMFLOAT3 pos = transform.GetPosition();
        if (ImGui::DragFloat3(L("Position", "位置"), &pos.x, 0.1f))
            transform.SetPosition(pos);

        // Transformの回転はオイラー角（ラジアン）
        // Inspectorでは度数法でXYZ各軸を編集する
        const XMFLOAT4 rot = transform.GetRotation();

        float rotation[3] = {XMConvertToDegrees(rot.x), XMConvertToDegrees(rot.y), XMConvertToDegrees(rot.z)};

        if (ImGui::DragFloat3(L("Rotation", "回転"), rotation, 0.1f, -180.0f, 180.0f, "%.1f deg"))
        {
            transform.SetRotation({XMConvertToRadians(rotation[0]), XMConvertToRadians(rotation[1]),
                                   XMConvertToRadians(rotation[2]), 1.0f});
        }

        ImGui::Separator();
    }

    DrawInspector();
}

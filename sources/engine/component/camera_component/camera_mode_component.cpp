#include "camera_mode_component.h"

#include <imgui.h>

#include "engine/system/input/input.h"
#include "engine/system/input/keyboard.h"

#include "free_camera_component.h"

// 自由カメラを設定する
void CameraModeComponent::SetFreeCameraComponent(
    FreeCameraComponent* camera)
{
    free_camera_component_ = camera;

    // 現在のモードを反映する
    ApplyMode();
}

// 更新
void CameraModeComponent::Update(float elapsed_time)
{
    // モード切り替え入力を取得する
    UpdateModeInput();
}

// キーボードによるモード切り替え
void CameraModeComponent::UpdateModeInput()
{
    auto& keyboard = Input::Instance().GetKeyboard();

    SetMode(Mode::FREE);
}

// カメラモードを設定する
void CameraModeComponent::SetMode(Mode mode)
{
    // 同じモードなら変更しない
    if (current_mode_ == mode)
        return;

    current_mode_ = mode;

    // モードを反映する
    ApplyMode();
}

// モードに応じてコンポーネントを有効化する
void CameraModeComponent::ApplyMode()
{
    // 自由カメラを有効化する
    if (free_camera_component_)
    {
        free_camera_component_->SetEnabled(current_mode_ == Mode::FREE);
    }
}

// Inspector
void CameraModeComponent::DrawInspector()
{
}

void CameraModeComponent::DrawDemoGUI()
{
}

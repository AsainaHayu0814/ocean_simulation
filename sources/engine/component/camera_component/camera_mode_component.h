#ifndef CAMERA_MODE_COMPONENT_H_
#define CAMERA_MODE_COMPONENT_H_

#include "engine/component/component.h"

class FreeCameraComponent;

class CameraModeComponent : public Component
{
public:
    // カメラモード
    enum class Mode
    {
        FREE,
        THIRD_PERSON,
        FIRST_PERSON
    };

public:
    CameraModeComponent() = default;
    ~CameraModeComponent() override = default;

    // 更新
    void Update(float elapsed_time) override;

    // カメラ操作コンポーネントを設定する
    void SetFreeCameraComponent(FreeCameraComponent* camera);

    // カメラモードを設定する
    void SetMode(Mode mode);

    // 現在のカメラモードを取得する
    Mode GetMode() const { return current_mode_; }

    // Inspector
    const char* GetInspectorName() const override
    {
        return "Camera Mode";
    }

    void DrawInspector() override;
    void DrawDemoGUI() override;

private:
    // キーボードによるモード切り替え
    void UpdateModeInput();

    // モードに応じてコンポーネントを有効化する
    void ApplyMode();

private:
    // 現在のカメラモード
    Mode current_mode_ = Mode::FREE;

    // 自由カメラ
    FreeCameraComponent* free_camera_component_ = nullptr;
};

#endif

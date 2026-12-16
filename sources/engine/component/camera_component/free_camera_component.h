#ifndef FREE_CAMERA_COMPONENT_H_
#define FREE_CAMERA_COMPONENT_H_

#include "engine/component/component.h"
#include "engine/math/transform.h"
#include <DirectXMath.h>

class Transform;
class CameraComponent;

class FreeCameraComponent : public Component
{
public:
    FreeCameraComponent() = default;
    ~FreeCameraComponent() override = default;

    // 更新
    void Update(float elapsed_time) override;

    // 操作対象のカメラを設定する
    void SetCameraComponent(CameraComponent* camera);

    // Inspector
    const char* GetInspectorName() const override
    {
        return "Free Camera";
    }

    void DrawInspector() override;

    void DrawDemoGUI() override;

private:
    // 入力処理
    void UpdateInput(float elapsed_time);

    // カメラの位置・角度を更新する
    void UpdateTransform(float elapsed_time); // 旧UpdateCamera

    // カメラのプロジェクションを更新する
    void UpdateProjection();

    void UpdateCameraView();

    void SyncFromTransform(const Transform& transform);
    bool IsTransformChangedExternally(const Transform& transform) const;

private:
    // 操作対象のカメラ
    CameraComponent* camera_component_ = nullptr;

    // 現在のカメラ位置
    DirectX::XMFLOAT3 position_ = {0.0f, 0.0f, 0.0f};

    // 目標カメラ位置
    DirectX::XMFLOAT3 target_position_ = {0.0f, 0.0f, 0.0f};

    // 現在のカメラ角度（ラジアン）
    DirectX::XMFLOAT3 angle_ = {0.0f, 0.0f, 0.0f};

    // 目標カメラ角度
    DirectX::XMFLOAT3 target_angle_ = {0.0f, 0.0f, 0.0f};

    // 外部から動かされたかの判定用(自分が最後に書き込んだ値)
    DirectX::XMFLOAT3 last_written_position_ = {0, 0, 0};
    DirectX::XMFLOAT4 last_written_rotation_ = {0, 0, 0, 1};

    // 注視点までの距離
    float range_ = 50.0f;

    // 移動スムージング
    float move_smooth_ = 10.0f;

    // 回転スムージング
    float rotate_smooth_ = 30.0f;

    // 移動速度
    float move_speed_ = 10.0f;

    // 回転速度
    float rotate_speed_ = 0.005f;

    // 上下角度の制限
    float min_angle_x_ = DirectX::XMConvertToRadians(-89.0f);
    float max_angle_x_ = DirectX::XMConvertToRadians(89.0f);

    // プロジェクション設定
    float fov_y_ = DirectX::XMConvertToRadians(60.0f);
    float near_z_ = 0.1f;
    float far_z_ = 1000.0f;

    // 初期化済みか
    bool is_initialized_ = false;

    // プロジェクション更新フラグ
    bool dirty_projection_ = true;
};

#endif

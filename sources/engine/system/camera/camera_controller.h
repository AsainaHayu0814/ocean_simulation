#ifndef CAMERA_CONTROLLER_H_
#define CAMERA_CONTROLLER_H_

#include "camera.h"

class CameraController
{
public:
    CameraController() = default;
    ~CameraController() = default;

public:
    //更新処理
    void Update(float elapsed_time);

    // 位置
    void SetPosition(const DirectX::XMFLOAT3& pos)
    {
        position_ = pos;
        target_position_ = pos;
    }

    // 回転角（pitch, yaw, roll）
    void SetAngle(const DirectX::XMFLOAT3& angle)
    {
        angle_ = angle;
        target_angle_ = angle;
    }

    // ターゲット（すでにあるが統一）
    void SetTarget(const DirectX::XMFLOAT3& target) { target_ = target; }

    // 距離（ズーム）
    void SetRange(float range) { range_ = range; }

    // 回転速度
    void SetRollSpeed(float speed) { roll_speed_ = speed; }

    // X角度制限（上下の向き制御）
    void SetAngleLimit(float min_x, float max_x)
    {
        min_angle_x = min_x;
        max_angle_x = max_x;
    }

    void DrawGUI();

    // 画角/クリップ面を外部からも設定したい場合
    void SetPerspectiveParams(float fov_y, float near_z, float far_z)
    {
        fov_y_ = fov_y;
        near_z_ = near_z;
        far_z_ = far_z;
        dirty_projection_ = true;
    }

    float GetFar() const { return far_z_; }
    float GetNear() const { return near_z_; }

private:
private:
    // 現在値
    DirectX::XMFLOAT3 position_ = {0, 0, 0};
    DirectX::XMFLOAT3 angle_ = {0, 0, 0};

    // 目標値
    DirectX::XMFLOAT3 target_position_ = {0, 0, 0};
    DirectX::XMFLOAT3 target_angle_ = {0, 0, 0};

    float move_smooth_ = 10.0f;
    float rotate_smooth_ = 30.0f;

    DirectX::XMFLOAT3 target_ = {0, 0, 0};
    float range_ = 50; //カメラの距離

    float roll_speed_ = DirectX::XMConvertToRadians(90);
    float max_angle_x = DirectX::XMConvertToRadians(80);
    float min_angle_x = DirectX::XMConvertToRadians(-80);

    // Projection制御パラメータ
    float fov_y_ = DirectX::XMConvertToRadians(60.0f);
    float near_z_ = 0.1f;
    float far_z_ = 1000.0f;

    // 変更があった時だけ再計算
    bool dirty_projection_ = true;

    float move_speed_ = 10.0f;
    bool is_initialized = false;
};

#endif // CAMERA_CONTROLLER_H_

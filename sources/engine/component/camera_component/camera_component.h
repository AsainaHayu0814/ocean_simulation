#ifndef CAMERA_COMPONENT_H_
#define CAMERA_COMPONENT_H_

#include "engine/component/component.h"
#include "engine/system/camera/camera.h"

class CameraComponent : public Component
{
public:
    CameraComponent() = default;
    ~CameraComponent() override = default;

    // カメラの更新
    void Update(float elapsed_time) override;

    // カメラ本体を取得する
    Camera& GetCamera() { return camera_; }
    const Camera& GetCamera() const { return camera_; }

    // カメラの位置を取得する
    const DirectX::XMFLOAT3& GetEye() const;

    // カメラの注視点を取得する
    const DirectX::XMFLOAT3& GetFocus() const;

    // ビュー行列を取得する
    const DirectX::XMFLOAT4X4& GetView() const;

    // プロジェクション行列を取得する
    const DirectX::XMFLOAT4X4& GetProjection() const;

    // カメラの前方向を取得する
    DirectX::XMFLOAT3 GetForward() const;

    // カメラの右方向を取得する
    DirectX::XMFLOAT3 GetRight() const;

    // カメラの上方向を取得する
    DirectX::XMFLOAT3 GetUp() const;

    // カメラの視錐台を取得する
    DirectX::BoundingFrustum GetFrustum() const;

    // Inspector
    const char* GetInspectorName() const override
    {
        return "Camera Component";
    }

    void DrawInspector() override;

    void DrawDemoGUI();

private:
    // カメラ情報
    Camera camera_;
};

#endif

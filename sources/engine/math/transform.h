#ifndef TRANSFORM_H_
#define TRANSFORM_H_

#include "engine/editor/ieditor_inspectable.h"

#include <DirectXMath.h>

class Transform : public IEditorInspectable
{
public:
    // モデル座標系
    enum class CoordinateSystem
    {
        RHS_Y_UP,
        LHS_Y_UP,
        RHS_Z_UP,
        LHS_Z_UP,

        EnumCount
    };

public:
    Transform() = default;
    ~Transform() = default;

    void UpdateTransform();

    const char* GetInspectorName() const override
    {
        return "Transform";
    }
    // Draws the fields only. The caller draws the component header.
    void DrawInspector() override;
    bool SupportsReset() const override { return true; }
    void ResetInspector() override;

    // -----------------------------
    // Transform Setter / Getter
    // -----------------------------
    void SetPosition(const DirectX::XMFLOAT3& pos) { position_ = pos; }
    void SetPositionX(const float x) { position_.x = x; }
    void SetPositionY(const float y) { position_.y = y; }
    void SetPositionZ(const float z) { position_.z = z; }

    void SetRotation(const DirectX::XMFLOAT4& rot) { rotation_ = rot; }
    void SetRotationX(const float x) { rotation_.x = x; }
    void SetRotationY(const float y) { rotation_.y = y; }
    void SetRotationZ(const float z) { rotation_.z = z; }

    void SetScale(const DirectX::XMFLOAT3& scl) { scale_ = scl; }
    void SetScaleX(const float x) { scale_.x = x; }
    void SetScaleY(const float y) { scale_.y = y; }
    void SetScaleZ(const float z) { scale_.z = z; }

    void SetScaleFactor(const float scl) { scale_factor_ = scl; }

    const DirectX::XMFLOAT3& GetPosition() const { return position_; }
    const DirectX::XMFLOAT4& GetRotation() const { return rotation_; }
    const DirectX::XMFLOAT3& GetScale() const { return scale_; }
    const float& GetScaleFactor() const { return scale_factor_; }

    const DirectX::XMFLOAT4X4& GetWorld() const { return world_; }

    void SetCoordinateSystem(CoordinateSystem coordinateSystem) { coordinate_system_ = coordinateSystem; }

private:
    DirectX::XMFLOAT3 position_ = {0, 0, 0};
    DirectX::XMFLOAT4 rotation_ = {0, 0, 0, 1};
    DirectX::XMFLOAT3 scale_ = {1, 1, 1};
    DirectX::XMFLOAT4X4 world_ = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1};

    float scale_factor_ = 1;

    CoordinateSystem coordinate_system_ = CoordinateSystem::RHS_Y_UP;

    static constexpr DirectX::XMFLOAT4X4 kCoordinateSystemTransform[static_cast<int>(CoordinateSystem::EnumCount)]{
        {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1},  // 0:RHS Y-UP
        {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1},   // 1:LHS Y-UP
        {-1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1}, // 2:RHS Z-UP
        {1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1},   // 3:LHS Z-UP
    };
};

#endif // TRANSFORM_H_

#ifndef BOAT_COMPONENT_H_
#define BOAT_COMPONENT_H_

#include "engine/component/component.h"

#include <DirectXMath.h>

class BoxWaterQueryComponent;
class BoatRenderer;

class BoatComponent : public Component
{
public:
    BoatComponent(
        BoxWaterQueryComponent* water_query,
        BoatRenderer* boat_render);

    void Initialize() override;
    void Update(float elapsed_time) override;

    const char* GetInspectorName() const override
    {
        return "Boat Component";
    }
    void DrawInspector() override;

    void SetBasePosition(const DirectX::XMFLOAT3& position)
    {
        base_position_ = position;
        base_set_ = true;
    }

    const DirectX::XMFLOAT3& GetBasePosition() const
    {
        return base_position_;
    }

private:
    BoxWaterQueryComponent* water_query_ = nullptr;
    BoatRenderer* boat_render_ = nullptr;

    float pitch_ = 0.0f;
    float roll_ = 0.0f;

    bool base_set_ = false;
    DirectX::XMFLOAT3 base_position_ = {0.0f, 0.0f, 0.0f};
};

#endif

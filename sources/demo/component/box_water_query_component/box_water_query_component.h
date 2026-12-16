#ifndef BOX_WATER_QUERY_COMPONENT_H_
#define BOX_WATER_QUERY_COMPONENT_H_

#include "engine/component/component.h"

#include <DirectXMath.h>

class OceanSystem;
class WaterQueryHandle;
class ShapeRenderer;
struct RenderContext;

class BoxWaterQueryComponent : public Component
{
public:
    explicit BoxWaterQueryComponent(OceanSystem* ocean_system);
    ~BoxWaterQueryComponent() override;

    void Initialize() override;
    void Update(float elapsed_time) override;
    void Finalize() override;

    const char* GetInspectorName() const override
    {
        return "Box Water Query Component";
    }
    void DrawInspector() override;

    void SetCenter(const DirectX::XMFLOAT2& center);
    void SetSize(DirectX::XMFLOAT3 size);

    DirectX::XMFLOAT2 GetCenter() const { return center_; }
    DirectX::XMFLOAT3 GetSize() const { return size_; }

    WaterQueryHandle* GetQuery() const { return query_; }

    bool IsValid() const { return query_ != nullptr; }

    // Pin the query to a fixed world XZ instead of the GameObject's Transform.
    // Use this when the owner moves the Transform itself from the query result
    // (e.g. a floating boat), otherwise the result feeds back into the query.
    // The local offset (center_) is added to the anchor unrotated.
    void SetWorldAnchor(const DirectX::XMFLOAT2& xz)
    {
        world_anchor_ = xz;
        use_world_anchor_ = true;
    }
    void ClearWorldAnchor() { use_world_anchor_ = false; }    

private:
    void UpdateQuery();

private:
    OceanSystem* ocean_system_ = nullptr;
    WaterQueryHandle* query_ = nullptr;

    // ローカルの XZ オフセット
    DirectX::XMFLOAT2 center_{0.0f, 0.0f};

    // length, height, width
    DirectX::XMFLOAT3 size_{13.0f, 4.0f, 4.0f};   

    bool use_world_anchor_ = false;
    DirectX::XMFLOAT2 world_anchor_{0.0f, 0.0f};
};

#endif

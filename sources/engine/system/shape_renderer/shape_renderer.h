#ifndef SHAPE_RENDERER_H_
#define SHAPE_RENDERER_H_

#include <memory>
#include <vector>

#include <d3d11.h>
#include <wrl.h>
#include <DirectXMath.h>

struct RenderContext;

template <class T>
class ConstantBuffer;

class ShapeRenderer
{
public:
    ShapeRenderer(ID3D11Device* device);
    ~ShapeRenderer();

    ShapeRenderer(const ShapeRenderer&) = delete;
    ShapeRenderer& operator=(const ShapeRenderer&) = delete;

    // 箱描画
    void RenderBox(
        const RenderContext& rc,
        const DirectX::XMFLOAT3& position,
        const DirectX::XMFLOAT3& angle,
        const DirectX::XMFLOAT3& size,
        const DirectX::XMFLOAT4& color) const;

    // 球描画
    void RenderSphere(
        const RenderContext& rc,
        const DirectX::XMFLOAT3& position,
        float radius,
        const DirectX::XMFLOAT4& color) const;

    // 円柱描画
    void RenderCylinder(
        const RenderContext& rc,
        const DirectX::XMFLOAT3& position,
        float radius,
        float height,
        const DirectX::XMFLOAT4& color) const;

    // カプセル描画
    void RenderCapsule(
        const RenderContext& rc,
        const DirectX::XMFLOAT4X4& transform,
        float radius,
        float height,
        const DirectX::XMFLOAT4& color) const;

private:
    struct Mesh
    {
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer;
        UINT vertexCount = 0;
    };

    struct MeshConstants
    {
        DirectX::XMFLOAT4X4 worldViewProjection;
        DirectX::XMFLOAT4 color;
    };

    void Render(
        const RenderContext& rc,
        const Mesh& mesh,
        const DirectX::XMFLOAT4X4& transform,
        const DirectX::XMFLOAT4& color) const;

    void CreateMesh(
        ID3D11Device* device,
        const std::vector<DirectX::XMFLOAT3>& vertices,
        Mesh& mesh);

    void CreateBoxMesh(ID3D11Device* device, float width, float height, float depth);
    void CreateSphereMesh(ID3D11Device* device, float radius, int subdivisions);
    void CreateHalfSphereMesh(ID3D11Device* device, float radius, int subdivisions);

    void CreateCylinderMesh(
        ID3D11Device* device,
        float radius1,
        float radius2,
        float start,
        float height,
        int subdivisions);

private:
    Mesh box_mesh;
    Mesh sphere_mesh;
    Mesh half_sphere_mesh;
    Mesh cylinder_mesh;

    std::unique_ptr<ConstantBuffer<MeshConstants>> mesh_cb_;
};

#endif // SHAPE_RENDERER_H_

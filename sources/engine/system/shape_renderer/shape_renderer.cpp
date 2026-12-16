#include "shape_renderer.h"

#include "engine/core/graphics.h"
#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/system/utility/misc.h"

#include "engine/renderer/render_context.h"

// コンストラクタ
ShapeRenderer::ShapeRenderer(ID3D11Device* device)
{
    mesh_cb_ = std::make_unique<ConstantBuffer<MeshConstants>>(device);

    // 箱メッシュ生成
    CreateBoxMesh(device, 1.0f, 1.0f, 1.0f);

    // 球メッシュ生成
    CreateSphereMesh(device, 1.0f, 32);

    // 半球メッシュ生成
    CreateHalfSphereMesh(device, 1.0f, 32);

    // 円柱メッシュ生成
    CreateCylinderMesh(device, 1.0f, 1.0f, -0.5f, 1.0f, 32);
}

ShapeRenderer::~ShapeRenderer()
{
}

// 箱描画
void ShapeRenderer::RenderBox(
    const RenderContext& rc,
    const DirectX::XMFLOAT3& position,
    const DirectX::XMFLOAT3& angle,
    const DirectX::XMFLOAT3& size,
    const DirectX::XMFLOAT4& color) const
{
    DirectX::XMMATRIX S = DirectX::XMMatrixScaling(size.x, size.y, size.z);
    DirectX::XMMATRIX R = DirectX::XMMatrixRotationRollPitchYaw(angle.x, angle.y, angle.z);
    DirectX::XMMATRIX T = DirectX::XMMatrixTranslation(position.x, position.y, position.z);
    DirectX::XMFLOAT4X4 transform;
    DirectX::XMStoreFloat4x4(&transform, S * R * T);

    Render(rc, box_mesh, transform, color);
}

// 球描画
void ShapeRenderer::RenderSphere(
    const RenderContext& rc,
    const DirectX::XMFLOAT3& position,
    float radius,
    const DirectX::XMFLOAT4& color) const
{
    DirectX::XMMATRIX S = DirectX::XMMatrixScaling(radius, radius, radius);
    DirectX::XMMATRIX T = DirectX::XMMatrixTranslation(position.x, position.y, position.z);
    DirectX::XMFLOAT4X4 transform;
    DirectX::XMStoreFloat4x4(&transform, S * T);

    Render(rc, sphere_mesh, transform, color);
}

// 円柱描画
void ShapeRenderer::RenderCylinder(
    const RenderContext& rc,
    const DirectX::XMFLOAT3& position,
    float radius,
    float height,
    const DirectX::XMFLOAT4& color) const
{
    DirectX::XMMATRIX S = DirectX::XMMatrixScaling(radius, height, radius);
    DirectX::XMMATRIX T = DirectX::XMMatrixTranslation(position.x, position.y + height * 0.5f, position.z);
    DirectX::XMFLOAT4X4 transform;
    DirectX::XMStoreFloat4x4(&transform, S * T);

    Render(rc, cylinder_mesh, transform, color);
}

// カプセル描画
void ShapeRenderer::RenderCapsule(
    const RenderContext& rc,
    const DirectX::XMFLOAT4X4& transform,
    float radius,
    float height,
    const DirectX::XMFLOAT4& color) const
{
    DirectX::XMMATRIX Transform = DirectX::XMLoadFloat4x4(&transform);

    // 上半球
    {
        DirectX::XMVECTOR Position = DirectX::XMVector3Transform(DirectX::XMVectorSet(0, height * 0.5f, 0, 0), Transform);
        DirectX::XMMATRIX World = DirectX::XMMatrixScaling(radius, radius, radius);
        World.r[3] = DirectX::XMVectorSetW(Position, 1.0f);
        DirectX::XMFLOAT4X4 world;
        DirectX::XMStoreFloat4x4(&world, World);
        Render(rc, half_sphere_mesh, world, color);
    }
    // 円柱
    {
        DirectX::XMMATRIX World;
        World.r[0] = DirectX::XMVectorScale(Transform.r[0], radius);
        World.r[1] = DirectX::XMVectorScale(Transform.r[1], height);
        World.r[2] = DirectX::XMVectorScale(Transform.r[2], radius);
        World.r[3] = Transform.r[3];
        DirectX::XMFLOAT4X4 world;
        DirectX::XMStoreFloat4x4(&world, World);
        Render(rc, cylinder_mesh, world, color);
    }
    // 下半球
    {
        DirectX::XMMATRIX World = DirectX::XMMatrixRotationX(DirectX::XM_PI);
        DirectX::XMVECTOR Position = DirectX::XMVector3Transform(DirectX::XMVectorSet(0, -height * 0.5f, 0, 0), Transform);
        Transform.r[3] = DirectX::XMVectorSet(0, 0, 0, 1);
        World = DirectX::XMMatrixMultiply(World, Transform);
        World.r[0] = DirectX::XMVectorScale(World.r[0], radius);
        World.r[1] = DirectX::XMVectorScale(World.r[1], radius);
        World.r[2] = DirectX::XMVectorScale(World.r[2], radius);
        World.r[3] = DirectX::XMVectorSetW(Position, 1.0f);
        DirectX::XMFLOAT4X4 world;
        DirectX::XMStoreFloat4x4(&world, World);
        Render(rc, half_sphere_mesh, world, color);
    }
}

// メッシュ生成
void ShapeRenderer::CreateMesh(ID3D11Device* device, const std::vector<DirectX::XMFLOAT3>& vertices, Mesh& mesh)
{
    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = static_cast<UINT>(sizeof(DirectX::XMFLOAT3) * vertices.size());
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = 0;
    desc.MiscFlags = 0;
    desc.StructureByteStride = 0;
    D3D11_SUBRESOURCE_DATA subresourceData = {};
    subresourceData.pSysMem = vertices.data();
    subresourceData.SysMemPitch = 0;
    subresourceData.SysMemSlicePitch = 0;

    HRESULT hr = device->CreateBuffer(&desc, &subresourceData, mesh.vertexBuffer.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    mesh.vertexCount = static_cast<UINT>(vertices.size());
}

// 箱メッシュ作成
void ShapeRenderer::CreateBoxMesh(ID3D11Device* device, float width, float height, float depth)
{
    DirectX::XMFLOAT3 positions[8] =
        {
            // top
            {-width, height, -depth},
            {width, height, -depth},
            {width, height, depth},
            {-width, height, depth},
            // bottom
            {-width, -height, -depth},
            {width, -height, -depth},
            {width, -height, depth},
            {-width, -height, depth},
        };

    std::vector<DirectX::XMFLOAT3> vertices;
    vertices.reserve(24);

    // top
    vertices.emplace_back(positions[0]);
    vertices.emplace_back(positions[1]);
    vertices.emplace_back(positions[1]);
    vertices.emplace_back(positions[2]);
    vertices.emplace_back(positions[2]);
    vertices.emplace_back(positions[3]);
    vertices.emplace_back(positions[3]);
    vertices.emplace_back(positions[0]);
    // bottom
    vertices.emplace_back(positions[4]);
    vertices.emplace_back(positions[5]);
    vertices.emplace_back(positions[5]);
    vertices.emplace_back(positions[6]);
    vertices.emplace_back(positions[6]);
    vertices.emplace_back(positions[7]);
    vertices.emplace_back(positions[7]);
    vertices.emplace_back(positions[4]);
    // side
    vertices.emplace_back(positions[0]);
    vertices.emplace_back(positions[4]);
    vertices.emplace_back(positions[1]);
    vertices.emplace_back(positions[5]);
    vertices.emplace_back(positions[2]);
    vertices.emplace_back(positions[6]);
    vertices.emplace_back(positions[3]);
    vertices.emplace_back(positions[7]);

    // メッシュ生成
    CreateMesh(device, vertices, box_mesh);
}

// 球メッシュ作成
void ShapeRenderer::CreateSphereMesh(ID3D11Device* device, float radius, int subdivisions)
{
    float step = DirectX::XM_2PI / subdivisions;

    std::vector<DirectX::XMFLOAT3> vertices;

    // XZ平面
    for (int i = 0; i < subdivisions; ++i)
    {
        for (int j = 0; j < 2; ++j)
        {
            float theta = step * ((i + j) % subdivisions);

            DirectX::XMFLOAT3& p = vertices.emplace_back();
            p.x = sinf(theta) * radius;
            p.y = 0.0f;
            p.z = cosf(theta) * radius;
        }
    }
    // XY平面
    for (int i = 0; i < subdivisions; ++i)
    {
        for (int j = 0; j < 2; ++j)
        {
            float theta = step * ((i + j) % subdivisions);

            DirectX::XMFLOAT3& p = vertices.emplace_back();
            p.x = sinf(theta) * radius;
            p.y = cosf(theta) * radius;
            p.z = 0.0f;
        }
    }
    // YZ平面
    for (int i = 0; i < subdivisions; ++i)
    {
        for (int j = 0; j < 2; ++j)
        {
            float theta = step * ((i + j) % subdivisions);

            DirectX::XMFLOAT3& p = vertices.emplace_back();
            p.x = 0.0f;
            p.y = sinf(theta) * radius;
            p.z = cosf(theta) * radius;
        }
    }

    // メッシュ生成
    CreateMesh(device, vertices, sphere_mesh);
}

// 半球メッシュ作成
void ShapeRenderer::CreateHalfSphereMesh(ID3D11Device* device, float radius, int subdivisions)
{
    std::vector<DirectX::XMFLOAT3> vertices;

    float theta_step = DirectX::XM_2PI / subdivisions;

    // XZ平面
    for (int i = 0; i < subdivisions; ++i)
    {
        for (int j = 0; j < 2; ++j)
        {
            float theta = theta_step * ((i + j) % subdivisions);

            DirectX::XMFLOAT3& v = vertices.emplace_back();

            v.x = sinf(theta) * radius;
            v.y = 0.0f;
            v.z = cosf(theta) * radius;
        }
    }
    // XY平面
    for (int i = 0; i < subdivisions / 2; ++i)
    {
        for (int j = 0; j < 2; ++j)
        {
            float theta = theta_step * ((i + j) % subdivisions) - DirectX::XM_PIDIV2;

            DirectX::XMFLOAT3& v = vertices.emplace_back();

            v.x = sinf(theta) * radius;
            v.y = cosf(theta) * radius;
            v.z = 0.0f;
        }
    }
    // YZ平面
    for (int i = 0; i < subdivisions / 2; ++i)
    {
        for (int j = 0; j < 2; ++j)
        {
            float theta = theta_step * ((i + j) % subdivisions);

            DirectX::XMFLOAT3& v = vertices.emplace_back();

            v.x = 0.0f;
            v.y = sinf(theta) * radius;
            v.z = cosf(theta) * radius;
        }
    }

    // メッシュ生成
    CreateMesh(device, vertices, half_sphere_mesh);
}

// 円柱
void ShapeRenderer::CreateCylinderMesh(ID3D11Device* device, float radius1, float radius2, float start, float height, int subdivisions)
{
    std::vector<DirectX::XMFLOAT3> vertices;

    float theta_step = DirectX::XM_2PI / subdivisions;

    // XZ平面
    for (int i = 0; i < subdivisions; ++i)
    {
        for (int j = 0; j < 2; ++j)
        {
            float theta = theta_step * ((i + j) % subdivisions);

            DirectX::XMFLOAT3& v = vertices.emplace_back();

            v.x = sinf(theta) * radius1;
            v.y = start;
            v.z = cosf(theta) * radius1;
        }
    }
    for (int i = 0; i < subdivisions; ++i)
    {
        for (int j = 0; j < 2; ++j)
        {
            float theta = theta_step * ((i + j) % subdivisions);

            DirectX::XMFLOAT3& v = vertices.emplace_back();

            v.x = sinf(theta) * radius2;
            v.y = start + height;
            v.z = cosf(theta) * radius2;
        }
    }
    // XY平面
    {
        vertices.emplace_back(DirectX::XMFLOAT3(0.0f, start, radius1));
        vertices.emplace_back(DirectX::XMFLOAT3(0.0f, start + height, radius2));
        vertices.emplace_back(DirectX::XMFLOAT3(0.0f, start, -radius1));
        vertices.emplace_back(DirectX::XMFLOAT3(0.0f, start + height, -radius2));
    }
    // YZ平面
    {
        vertices.emplace_back(DirectX::XMFLOAT3(radius1, start, 0.0f));
        vertices.emplace_back(DirectX::XMFLOAT3(radius2, start + height, 0.0f));
        vertices.emplace_back(DirectX::XMFLOAT3(-radius1, start, 0.0f));
        vertices.emplace_back(DirectX::XMFLOAT3(-radius2, start + height, 0.0f));
    }

    // メッシュ生成
    CreateMesh(device, vertices, cylinder_mesh);
}

// 描画実行
void ShapeRenderer::Render(const RenderContext& rc, const Mesh& mesh, const DirectX::XMFLOAT4X4& transform, const DirectX::XMFLOAT4& color) const
{
    ID3D11DeviceContext* dc = rc.immediate_context;

    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

    sm.Bind("shape_renderer_vs");
    sm.Bind("shape_renderer_ps");

    // ワールドビュープロジェクション行列作成
    DirectX::XMMATRIX W = DirectX::XMLoadFloat4x4(&transform);
    DirectX::XMMATRIX VP = DirectX::XMLoadFloat4x4(&rc.view_projection);
    DirectX::XMMATRIX WVP = W * VP;

    // 定数バッファ更新
    auto* data = mesh_cb_->GetData();
    DirectX::XMStoreFloat4x4(&data->worldViewProjection, WVP);
    data->color = color;
    mesh_cb_->UpdateBuffer(dc, 1);

    // プリミティブ設定
    UINT stride = sizeof(DirectX::XMFLOAT3);
    UINT offset = 0;
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    dc->IASetVertexBuffers(0, 1, mesh.vertexBuffer.GetAddressOf(), &stride, &offset);

    // 描画
    dc->Draw(mesh.vertexCount, 0);
}

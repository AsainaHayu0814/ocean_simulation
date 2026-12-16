#include "static_batch_model.h"

#include <stdexcept>
#include <imgui.h>

#include "static_batch_resource.h"
#include "engine/core/graphics.h"
#include "engine/core/render_state.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/resource/buffer/constants_buffer.h"
#include <wrl.h>
#include <d3d11.h>

#include "engine/renderer/render_context.h"

using namespace DirectX;

namespace static_batch
{
    struct StaticBatchModel::Impl
    {
        struct PrimitiveConstants {
            DirectX::XMFLOAT4X4 world;
            int material = -1;
            int wind_type = 0;
            int has_tangent = 0;
            int pad__[2];
        };

        enum class RenderFilter { OPAQUE_PASS, MASK_PASS, BLEND_PASS, OPAQUE_MASK_PASS, ALL };
        Microsoft::WRL::ComPtr<ID3D11Device> device_;
        std::unique_ptr<ConstantBuffer<PrimitiveConstants>> primitive_cb_;


        void RenderForward(const RenderContext& rc, const resource::ModelAsset& asset, const DirectX::XMFLOAT4X4& world);
        void RenderGBuffer(const RenderContext& rc, const resource::ModelAsset& asset, const DirectX::XMFLOAT4X4& world);
        void RenderTransparent(const RenderContext& rc, const resource::ModelAsset& asset, const DirectX::XMFLOAT4X4& world);
        void RenderShadow(const RenderContext& rc, const resource::ModelAsset& asset, const DirectX::XMFLOAT4X4& world);
        void RenderDepth(const RenderContext& rc, const resource::ModelAsset& asset, const DirectX::XMFLOAT4X4& world);
        void RenderGBufferDepthOnly(const RenderContext& rc, const resource::ModelAsset& asset, const DirectX::XMFLOAT4X4& world);
        void RenderGeometryPass(const RenderContext& rc, const resource::ModelAsset& asset, const DirectX::XMFLOAT4X4& world, RenderFilter filter, bool deferred);
        bool BindMaterial(const resource::ModelAsset& asset, int material_index, RenderFilter filter);
        void BindPrimitiveGeometry(ID3D11DeviceContext* immediate_context, const resource::PrimitiveData& primitive, const DirectX::XMFLOAT4X4& world);
        void BindPrimitiveMaterialTextures(ID3D11DeviceContext* immediate_context, const resource::ModelAsset& asset, const resource::PrimitiveData& primitive);

        resource::ModelAsset asset;
        Transform transform;
        bool visible = true;
        const char* name = "object";

        Impl(ID3D11Device* device, const std::string& filename, const char* name)
            : name(name)
        {
            std::string err;
            if (!resource::LoadGltfAsset(device, filename, asset, &err))
            {
                throw std::runtime_error("Failed to load glTF: " + err);
            }


            device_ = device;
            primitive_cb_ = std::make_unique<ConstantBuffer<PrimitiveConstants>>(device);
        }
    };    

    void StaticBatchModel::Impl::RenderForward(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        RenderGeometryPass(rc, asset, world, RenderFilter::ALL, false);
    }

    void StaticBatchModel::Impl::RenderGBuffer(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        RenderGeometryPass(rc, asset, world, RenderFilter::OPAQUE_MASK_PASS, true);
    }

    void StaticBatchModel::Impl::RenderTransparent(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        RenderGeometryPass(rc, asset, world, RenderFilter::BLEND_PASS, false);
    }

    void StaticBatchModel::Impl::RenderShadow(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        using namespace DirectX;

        auto* dc = rc.immediate_context;
        auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

        sm.Bind("cascaded_shadow_static_batch_vs");
        sm.Bind("cascaded_shadow_ps");
        sm.Bind("cascaded_shadow_gs");

        dc->IASetPrimitiveTopology(
            D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        for (const auto& primitive : asset.primitives)
        {
            BindPrimitiveGeometry(dc, primitive, world);

            const auto& material = asset.materials.at(primitive.material);

            int texture_index = material.data.pbr.base_color_texture.index;

            if (texture_index >= 0)
            {
                ID3D11ShaderResourceView* srv = asset.texture_srvs.at(
                                                                      asset.textures.at(texture_index).source)
                                                    .Get();

                dc->PSSetShaderResources(0, 1, &srv);
            }

            dc->DrawIndexedInstanced((UINT)primitive.index_buffer_view.Count(), 4, 0, 0, 0);
        }

        sm.UnBindAll();
    }

    void StaticBatchModel::Impl::RenderGeometryPass(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world,
        RenderFilter filter,
        bool deferred)
    {
        using namespace DirectX;

        auto* dc = rc.immediate_context;
        ID3D11ShaderResourceView* material_srv = asset.material_srv.Get();

        dc->PSSetShaderResources(0, 1, &material_srv);
        dc->VSSetShaderResources(0, 1, &material_srv);

        if (!deferred)
        {
            dc->PSSetShaderResources(6, 1, &rc.resources.shadow_map);
            dc->PSSetShaderResources(7, 1, &rc.resources.ocean_depth);
        }

        auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

        sm.Bind("gltf_model_static_batch_vs");

        if (deferred)
            sm.Bind("deferred_geometry_ps");
        else
            sm.Bind("gltf_model_ps");

        dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        for (const auto& primitive : asset.primitives)
        {
            BindPrimitiveGeometry(dc, primitive, world);
            BindPrimitiveMaterialTextures(dc, asset, primitive);

            if (!BindMaterial(asset, primitive.material, filter))
            {
                continue;
            }

            dc->DrawIndexed((UINT)primitive.index_buffer_view.Count(), 0, 0);
        }

        sm.UnBindAll();
    }

    void StaticBatchModel::Impl::RenderDepth(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        auto* dc = rc.immediate_context;
        auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

        //rs->SetRenderState(RenderState::BlendState::NONE,
        //    RenderState::DepthState::TEST_WRITE, RenderState::RasterizerState::SOLID_CULL_BACK);

        sm.Bind("gltf_model_static_batch_vs");
        sm.UnBind(ShaderManager::Type::PS);

        dc->IASetPrimitiveTopology(
            D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        for (const auto& primitive : asset.primitives)
        {
            BindPrimitiveGeometry(dc, primitive, world);
            dc->DrawIndexed((UINT)primitive.index_buffer_view.Count(), 0, 0);
        }

        sm.UnBind(ShaderManager::Type::VS);
    }

    void StaticBatchModel::Impl::RenderGBufferDepthOnly(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        auto* dc = rc.immediate_context;
        auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

        auto* rs = Graphics::Instance().GetRenderState();

        rs->SetRenderState(
            RenderState::BlendState::NONE,
            RenderState::DepthState::TEST_WRITE,
            RenderState::RasterizerState::SOLID_CULL_NONE);

        sm.Bind("gltf_model_static_batch_vs");
        sm.UnBind(ShaderManager::Type::PS);

        dc->IASetPrimitiveTopology(
            D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        for (const auto& primitive : asset.primitives)
        {
            BindPrimitiveGeometry(dc, primitive, world);

            dc->DrawIndexed((UINT)primitive.index_buffer_view.Count(), 0, 0);
        }

        sm.UnBindAll();
    }

    bool StaticBatchModel::Impl::BindMaterial(
        const static_batch::resource::ModelAsset& asset,
        int material_index,
        RenderFilter filter)
    {
        const auto& mat = asset.materials.at(material_index).data;

        RenderState* render_state = Graphics::Instance().GetRenderState();

        if (mat.double_sided)
        {
            render_state->SetRasterizerState(
                RenderState::RasterizerState::SOLID_CULL_NONE);
        }
        else
        {
            render_state->SetRasterizerState(
                RenderState::RasterizerState::SOLID_CULL_BACK);
        }

        switch (filter)
        {
            case RenderFilter::OPAQUE_PASS:

                if (mat.alpha_mode != 0)
                    return false;

                render_state->SetBlendState(RenderState::BlendState::NONE);
                render_state->SetDepthStencilState(RenderState::DepthState::TEST_WRITE);

                return true;

            case RenderFilter::MASK_PASS:

                if (mat.alpha_mode != 1)
                    return false;

                render_state->SetBlendState(RenderState::BlendState::NONE);
                render_state->SetDepthStencilState(RenderState::DepthState::TEST_WRITE);

                return true;

            case RenderFilter::BLEND_PASS:

                if (mat.alpha_mode != 2)
                    return false;

                render_state->SetBlendState(RenderState::BlendState::ALPHA);
                render_state->SetDepthStencilState(RenderState::DepthState::TEST_WRITE);

                return true;

            case RenderFilter::OPAQUE_MASK_PASS:

                if (mat.alpha_mode == 2)
                    return false;

                render_state->SetBlendState(RenderState::BlendState::NONE);
                render_state->SetDepthStencilState(RenderState::DepthState::TEST_WRITE);

                return true;

            case RenderFilter::ALL:

                if (mat.alpha_mode == 2)
                {
                    render_state->SetBlendState(RenderState::BlendState::ALPHA);
                    render_state->SetDepthStencilState(RenderState::DepthState::TEST);
                }
                else
                {
                    render_state->SetBlendState(RenderState::BlendState::NONE);
                    render_state->SetDepthStencilState(RenderState::DepthState::TEST_WRITE);
                }

                return true;
        }

        return false;
    }

    void StaticBatchModel::Impl::BindPrimitiveGeometry(
        ID3D11DeviceContext* immediate_context,
        const resource::PrimitiveData& primitive,
        const DirectX::XMFLOAT4X4& world)
    {
        using namespace DirectX;

        ID3D11Buffer* vbs[] =
            {
                primitive.vertex_buffer_views.at("POSITION").buffer.Get(),
                primitive.vertex_buffer_views.at("NORMAL").buffer.Get(),
                primitive.vertex_buffer_views.at("TANGENT").buffer.Get(),
                primitive.vertex_buffer_views.at("TEXCOORD_0").buffer.Get(),
                primitive.vertex_buffer_views.at("COLOR_0").buffer.Get(),
            };

        UINT strides[] =
            {
                (UINT)primitive.vertex_buffer_views.at("POSITION").stride_in_bytes,
                (UINT)primitive.vertex_buffer_views.at("NORMAL").stride_in_bytes,
                (UINT)primitive.vertex_buffer_views.at("TANGENT").stride_in_bytes,
                (UINT)primitive.vertex_buffer_views.at("TEXCOORD_0").stride_in_bytes,
                (UINT)primitive.vertex_buffer_views.at("COLOR_0").stride_in_bytes,
            };

        UINT offsets[_countof(vbs)] = {};

        immediate_context->IASetVertexBuffers(0, _countof(vbs), vbs, strides, offsets);
        immediate_context->IASetIndexBuffer(primitive.index_buffer_view.buffer.Get(), primitive.index_buffer_view.format, 0);

        PrimitiveConstants* pcb = primitive_cb_->GetData();

        pcb->material = primitive.material;
        pcb->wind_type = primitive.wind_type;
        pcb->has_tangent = primitive.has_tangent;
        XMStoreFloat4x4(&pcb->world, XMLoadFloat4x4(&world));

        primitive_cb_->UpdateBuffer(immediate_context, PRIMITIVE_CB_SLOT);
    }

    void StaticBatchModel::Impl::BindPrimitiveMaterialTextures(
        ID3D11DeviceContext* immediate_context,
        const resource::ModelAsset& asset,
        const resource::PrimitiveData& primitive)
    {
        const auto& material = asset.materials.at(primitive.material);

        const int texture_indices[] =
            {
                material.data.pbr.base_color_texture.index,
                material.data.pbr.metallic_roughness_texture.index,
                material.data.normal_texture.index,
                material.data.emissive_texture.index,
                material.data.occlusion_texture.index,
            };

        ID3D11ShaderResourceView* null_srv = nullptr;

        std::vector<ID3D11ShaderResourceView*> texture_srvs(_countof(texture_indices));

        for (size_t i = 0; i < texture_srvs.size(); ++i)
        {
            int texture_index = texture_indices[i];

            texture_srvs[i] = texture_index >= 0 ? asset.texture_srvs.at(asset.textures.at(texture_index).source).Get() : null_srv;
        }

        immediate_context->PSSetShaderResources(1, (UINT)texture_srvs.size(), texture_srvs.data());
    }


    StaticBatchModel::StaticBatchModel() = default;
    StaticBatchModel::~StaticBatchModel() = default;

    StaticBatchModel::StaticBatchModel(ID3D11Device* device, const std::string& filename, const char* name)
        : impl_(std::make_unique<Impl>(device, filename, name))
    {
    }

    void StaticBatchModel::UpdateTransform()
    {
        impl_->transform.UpdateTransform();
    }

    void StaticBatchModel::RenderForward(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->RenderForward(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void StaticBatchModel::RenderGBuffer(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->RenderGBuffer(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void StaticBatchModel::RenderTransparent(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->RenderTransparent(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void StaticBatchModel::RenderShadow(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->RenderShadow(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void StaticBatchModel::RenderDepth(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->RenderDepth(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void StaticBatchModel::RenderGBufferDepthOnly(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->RenderGBufferDepthOnly(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void StaticBatchModel::DrawGUI()
    {
        ImGui::PushID(impl_->name);
        if (ImGui::TreeNodeEx(impl_->name, ImGuiTreeNodeFlags_DefaultOpen))
        {
#if _DEBUG
            ImGui::Checkbox("Visible", &impl_->visible);
#else
            ImGui::Checkbox("表示", &impl_->visible);
#endif
            ImGui::BeginDisabled(!impl_->visible);
            impl_->transform.DrawInspector();
            ImGui::EndDisabled();

            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    Transform& StaticBatchModel::GetTransform()
    {
        return impl_->transform;
    }

    const Transform& StaticBatchModel::GetTransform() const
    {
        return impl_->transform;
    }

    void StaticBatchModel::SetVisible(bool visible)
    {
        impl_->visible = visible;
    }

    bool StaticBatchModel::IsVisible() const
    {
        return impl_->visible;
    }
}

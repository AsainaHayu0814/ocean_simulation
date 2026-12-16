#include "skinned_batch_model.h"

#include <algorithm>
#include <stdexcept>
#include <imgui.h>
#include <cstring>

#include "skinned_batch_resource.h"
#include "engine/core/graphics.h"
#include "engine/core/render_state.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/resource/buffer/constants_buffer.h"
#include <wrl.h>
#include <d3d11.h>

#include "engine/renderer/render_context.h"

using namespace DirectX;

namespace skinned_batch
{
    struct SkinnedBatchModel::Impl
    {
        struct PrimitiveCB {
            DirectX::XMFLOAT4X4 world;
            int material = -1;
            int wind_type = 0;
            int has_tangent = 0;
            int skinned = 0;
            int pad__ = 0;
        };

        enum class RenderFilter { OPAQUE_PASS, MASK_PASS, BLEND_PASS, OPAQUE_MASK_PASS, ALL };
        Microsoft::WRL::ComPtr<ID3D11Device> device_;
        std::unique_ptr<ConstantBuffer<PrimitiveCB>> primitive_cb_;
        Microsoft::WRL::ComPtr<ID3D11Buffer> joint_buffer_;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> joint_srv_;
        std::vector<DirectX::XMFLOAT4X4> joint_palette_;
        static constexpr UINT JOINT_PALETTE_SRV_SLOT = 1;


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

        void UpdateJointPalette(ID3D11DeviceContext* immediate_context, const resource::ModelAsset& asset);
        void BindJointPalette(ID3D11DeviceContext* immediate_context);

        resource::ModelAsset asset;
        Transform transform;
        bool visible = true;
        const char* name = "object";

        // animation state
        int animation_index = -1; // -1: none
        float animation_time = 0.0f;
        float animation_speed = 1.0f;
        bool playing = false;
        bool loop = true;
        bool palette_dirty = true;

        Impl(ID3D11Device* device, const std::string& filename, const char* name)
            : name(name)
        {
            std::string err;
            if (!resource::LoadGltfAsset(device, filename, asset, &err))
            {
                throw std::runtime_error("Failed to load glTF: " + err);
            }


            device_ = device;
            primitive_cb_ = std::make_unique<ConstantBuffer<PrimitiveCB>>(device);
            if (asset.total_joint_count > 0) {
                D3D11_BUFFER_DESC desc = {};
                desc.ByteWidth = static_cast<UINT>(sizeof(DirectX::XMFLOAT4X4) * asset.total_joint_count);
                desc.StructureByteStride = sizeof(DirectX::XMFLOAT4X4);
                desc.Usage = D3D11_USAGE_DYNAMIC;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
                desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
                HRESULT hr = device->CreateBuffer(&desc, nullptr, joint_buffer_.GetAddressOf());
                _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
                D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
                srv_desc.Format = DXGI_FORMAT_UNKNOWN;
                srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
                srv_desc.Buffer.FirstElement = 0;
                srv_desc.Buffer.NumElements = asset.total_joint_count;
                hr = device->CreateShaderResourceView(joint_buffer_.Get(), &srv_desc, joint_srv_.GetAddressOf());
                _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
            }

            if (!asset.animations.empty())
            {
                animation_index = 0;
                playing = true;
            }
        }

        // Uploads the joint palette once per animation update, however many passes draw this frame.
        void EnsurePalette(const RenderContext& rc)
        {
            if (!palette_dirty)
                return;
            UpdateJointPalette(rc.immediate_context, asset);
            palette_dirty = false;
        }
    };
     
    void SkinnedBatchModel::Impl::UpdateJointPalette(
        ID3D11DeviceContext* immediate_context,
        const resource::ModelAsset& asset)
    {
        if (!joint_buffer_)
        {
            return;
        }

        resource::ComputeJointPalette(asset, joint_palette_);

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        HRESULT hr = immediate_context->Map(joint_buffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
        if (FAILED(hr))
        {
            return;
        }

        std::memcpy(mapped.pData, joint_palette_.data(), sizeof(DirectX::XMFLOAT4X4) * joint_palette_.size());
        immediate_context->Unmap(joint_buffer_.Get(), 0);
    }

    void SkinnedBatchModel::Impl::BindJointPalette(ID3D11DeviceContext* immediate_context)
    {
        ID3D11ShaderResourceView* srv = joint_srv_.Get();
        immediate_context->VSSetShaderResources(JOINT_PALETTE_SRV_SLOT, 1, &srv);
    }

    void SkinnedBatchModel::Impl::RenderForward(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        RenderGeometryPass(rc, asset, world, RenderFilter::ALL, false);
    }

    void SkinnedBatchModel::Impl::RenderGBuffer(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        RenderGeometryPass(rc, asset, world, RenderFilter::OPAQUE_MASK_PASS, true);
    }

    void SkinnedBatchModel::Impl::RenderTransparent(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        RenderGeometryPass(rc, asset, world, RenderFilter::BLEND_PASS, false);
    }

    void SkinnedBatchModel::Impl::RenderShadow(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        using namespace DirectX;

        auto* dc = rc.immediate_context;
        auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

        sm.Bind("cascaded_shadow_skinned_batch_vs");
        sm.Bind("cascaded_shadow_ps");
        sm.Bind("cascaded_shadow_gs");

        // VSのt0にマテリアルバッファを設定
        ID3D11ShaderResourceView* material_srv = asset.material_srv.Get();
        dc->VSSetShaderResources(0, 1, &material_srv);

        BindJointPalette(dc);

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

    void SkinnedBatchModel::Impl::RenderGeometryPass(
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
        BindJointPalette(dc);

        if (!deferred)
        {
            dc->PSSetShaderResources(6, 1, &rc.resources.shadow_map);
            dc->PSSetShaderResources(7, 1, &rc.resources.ocean_depth);
        }

        auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

        sm.Bind("gltf_model_skinned_batch_vs");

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

    void SkinnedBatchModel::Impl::RenderDepth(
        const RenderContext& rc,
        const resource::ModelAsset& asset,
        const DirectX::XMFLOAT4X4& world)
    {
        auto* dc = rc.immediate_context;
        auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

        sm.Bind("gltf_model_skinned_batch_vs");
        sm.UnBind(ShaderManager::Type::PS);

        BindJointPalette(dc);

        dc->IASetPrimitiveTopology(
            D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        for (const auto& primitive : asset.primitives)
        {
            BindPrimitiveGeometry(dc, primitive, world);
            dc->DrawIndexed((UINT)primitive.index_buffer_view.Count(), 0, 0);
        }

        sm.UnBind(ShaderManager::Type::VS);
    }

    void SkinnedBatchModel::Impl::RenderGBufferDepthOnly(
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

        sm.Bind("gltf_model_skinned_batch_vs");
        sm.UnBind(ShaderManager::Type::PS);

        BindJointPalette(dc);

        dc->IASetPrimitiveTopology(
            D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        for (const auto& primitive : asset.primitives)
        {
            BindPrimitiveGeometry(dc, primitive, world);

            dc->DrawIndexed((UINT)primitive.index_buffer_view.Count(), 0, 0);
        }

        sm.UnBindAll();
    }

    bool SkinnedBatchModel::Impl::BindMaterial(
        const skinned_batch::resource::ModelAsset& asset,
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

    void SkinnedBatchModel::Impl::BindPrimitiveGeometry(
        ID3D11DeviceContext* immediate_context,
        const resource::PrimitiveData& primitive,
        const DirectX::XMFLOAT4X4& world)
    {
        using namespace DirectX;

        const char* semantics[] =
            {
                "POSITION",
                "NORMAL",
                "TANGENT",
                "TEXCOORD_0",
                "COLOR_0",
                "JOINTS_0",
                "WEIGHTS_0",
            };

        ID3D11Buffer* vbs[_countof(semantics)] = {};
        UINT strides[_countof(semantics)] = {};
        UINT offsets[_countof(semantics)] = {};

        for (size_t i = 0; i < _countof(semantics); ++i)
        {
            const auto& view = primitive.vertex_buffer_views.at(semantics[i]);
            vbs[i] = view.buffer.Get();
            strides[i] = (UINT)view.stride_in_bytes;
        }

        immediate_context->IASetVertexBuffers(0, _countof(vbs), vbs, strides, offsets);
        immediate_context->IASetIndexBuffer(primitive.index_buffer_view.buffer.Get(), primitive.index_buffer_view.format, 0);

        PrimitiveCB* pcb = primitive_cb_->GetData();

        pcb->material = primitive.material;
        pcb->wind_type = 0; // skinned_batch は風の影響を受けない
        pcb->has_tangent = primitive.has_tangent;
        pcb->skinned = primitive.skinned ? 1 : 0;
        XMStoreFloat4x4(&pcb->world, XMLoadFloat4x4(&world));

        primitive_cb_->UpdateBuffer(immediate_context, PRIMITIVE_CB_SLOT);
    }

    void SkinnedBatchModel::Impl::BindPrimitiveMaterialTextures(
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


    SkinnedBatchModel::SkinnedBatchModel() = default;
    SkinnedBatchModel::~SkinnedBatchModel() = default;

    SkinnedBatchModel::SkinnedBatchModel(ID3D11Device* device, const std::string& filename, const char* name)
        : impl_(std::make_unique<Impl>(device, filename, name))
    {
    }

    void SkinnedBatchModel::UpdateTransform()
    {
        impl_->transform.UpdateTransform();
    }

    void SkinnedBatchModel::UpdateAnimation(float elapsed_time)
    {
        Impl& m = *impl_;

        if (m.animation_index < 0 || m.animation_index >= static_cast<int>(m.asset.animations.size()))
            return;

        const float duration = m.asset.animations[m.animation_index].duration;

        if (m.playing)
        {
            m.animation_time += elapsed_time * m.animation_speed;

            if (duration > 0.0f)
            {
                if (m.loop)
                {
                    m.animation_time = std::fmod(m.animation_time, duration);
                    if (m.animation_time < 0.0f)
                        m.animation_time += duration;
                }
                else if (m.animation_time >= duration)
                {
                    m.animation_time = duration;
                    m.playing = false;
                }
            }
        }

        // Always re-sample: also covers scrubbing the time slider while paused.
        resource::UpdateAnimation(m.asset, static_cast<size_t>(m.animation_index), m.animation_time);
        m.palette_dirty = true;
    }

    void SkinnedBatchModel::RenderForward(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->EnsurePalette(rc);
        impl_->RenderForward(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void SkinnedBatchModel::RenderGBuffer(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->EnsurePalette(rc);
        impl_->RenderGBuffer(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void SkinnedBatchModel::RenderTransparent(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->EnsurePalette(rc);
        impl_->RenderTransparent(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void SkinnedBatchModel::RenderShadow(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->EnsurePalette(rc);
        impl_->RenderShadow(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void SkinnedBatchModel::RenderDepth(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->EnsurePalette(rc);
        impl_->RenderDepth(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void SkinnedBatchModel::RenderGBufferDepthOnly(const RenderContext& rc)
    {
        if (!impl_->visible)
            return;
        impl_->EnsurePalette(rc);
        impl_->RenderGBufferDepthOnly(rc, impl_->asset, impl_->transform.GetWorld());
    }

    void SkinnedBatchModel::DrawGUI()
    {
        Impl& m = *impl_;

        ImGui::PushID(m.name);
        if (ImGui::TreeNodeEx(m.name, ImGuiTreeNodeFlags_DefaultOpen))
        {
#if _DEBUG
            ImGui::Checkbox("Visible", &m.visible);
#else
            ImGui::Checkbox("表示", &m.visible);
#endif
            ImGui::BeginDisabled(!m.visible);
            m.transform.DrawInspector();

            if (!m.asset.animations.empty())
            {
                ImGui::Separator();

                const char* current_name = (m.animation_index >= 0)
                                               ? m.asset.animations[m.animation_index].name.c_str()
                                               : "None";

                if (ImGui::BeginCombo("Animation", current_name))
                {
                    for (int i = 0; i < static_cast<int>(m.asset.animations.size()); ++i)
                    {
                        const std::string& n = m.asset.animations[i].name;
                        const std::string label = (n.empty() ? "Animation " + std::to_string(i) : n) + "##" + std::to_string(i);
                        if (ImGui::Selectable(label.c_str(), i == m.animation_index))
                        {
                            PlayAnimation(i, m.loop);
                        }
                    }
                    ImGui::EndCombo();
                }

                ImGui::Checkbox("Playing", &m.playing);
                ImGui::SameLine();
                ImGui::Checkbox("Loop", &m.loop);
                ImGui::SliderFloat("Speed", &m.animation_speed, 0.0f, 4.0f);

                if (m.animation_index >= 0)
                {
                    const float duration = m.asset.animations[m.animation_index].duration;
                    ImGui::SliderFloat("Time", &m.animation_time, 0.0f, (std::max)(duration, 0.001f));
                }
            }
            ImGui::EndDisabled();

            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void SkinnedBatchModel::PlayAnimation(int index, bool loop)
    {
        Impl& m = *impl_;
        if (index < 0 || index >= static_cast<int>(m.asset.animations.size()))
            return;

        m.animation_index = index;
        m.animation_time = 0.0f;
        m.loop = loop;
        m.playing = true;
    }

    void SkinnedBatchModel::StopAnimation()
    {
        impl_->playing = false;
    }

    void SkinnedBatchModel::SetAnimationSpeed(float speed)
    {
        impl_->animation_speed = speed;
    }

    int SkinnedBatchModel::GetAnimationCount() const
    {
        return static_cast<int>(impl_->asset.animations.size());
    }

    int SkinnedBatchModel::GetCurrentAnimation() const
    {
        return impl_->animation_index;
    }

    bool SkinnedBatchModel::IsPlaying() const
    {
        return impl_->playing;
    }

    Transform& SkinnedBatchModel::GetTransform()
    {
        return impl_->transform;
    }

    const Transform& SkinnedBatchModel::GetTransform() const
    {
        return impl_->transform;
    }

    void SkinnedBatchModel::SetVisible(bool visible)
    {
        impl_->visible = visible;
    }

    bool SkinnedBatchModel::IsVisible() const
    {
        return impl_->visible;
    }
}

#include "ocean_renderer.h"

// 外部ライブラリ
#include <imgui.h>

// Engine Core
#include "engine/core/graphics.h"
#include "engine/core/render_state.h"

// Resource
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/resource/buffer/constants_buffer.h"

// System
#include "engine/system/gpu_timer/gpu_timer.h"
#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/imgui_helper.h"

// Scene
#include "engine/renderer/render_context.h"

using namespace DirectX;
using namespace ImGuiHelper;

OceanRenderer::OceanRenderer(ID3D11Device* device)
{
    ocean_obj_cb_ = std::make_unique<ConstantBuffer<OceanObjectConstants>>(device);
}

OceanRenderer::~OceanRenderer() {}

void OceanRenderer::Render(const RenderContext& rc, const OceanClipmap& clipmap)
{
    ID3D11DeviceContext* immediate_context = rc.immediate_context;
    auto& profiler = Graphics::Instance().GetGpuProfiler();
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    auto* render_state = Graphics::Instance().GetRenderState();
    {
        GPU_EVENT(profiler, "Setup");
        // 通常描画: 背景色・深度・海面深度・シャドウ・SSRをPSへ渡す
        ID3D11ShaderResourceView* srvs[] = {
            rc.resources.scene_color, rc.resources.scene_depth, rc.resources.ocean_depth,
            rc.resources.shadow_map,  rc.resources.ssr,
        };

        immediate_context->PSSetShaderResources(0, _countof(srvs), srvs);
        BindVSResources(immediate_context, rc);
        BindPSResources(immediate_context, rc);
        render_state->SetRenderState(RenderState::BlendState::ALPHA, RenderState::DepthState::TEST_WRITE,
                                     RenderState::RasterizerState::SOLID_CULL_NONE);
        // パイプライン設定
        immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if (debug_wire_)
            render_state->SetRasterizerState(RenderState::RasterizerState::WIRE_CULL_NONE);
        // 中心/スカートは単体描画(ocean_vs)
        sm.Bind("ocean_ps");
        sm.Bind("ocean_vs");
    }

    // Center
    {
        GPU_EVENT(profiler, "Center");
        if (debug_draw_center_)
            DrawElement(immediate_context, clipmap.GetCenter());
    }

    // Skirt
    {
        GPU_EVENT(profiler, "Skirt");
        if (debug_draw_skirt_)
            DrawElement(immediate_context, clipmap.GetSkirt());
    }

    // リング/トリムはインスタンス描画(ocean_instance_vs)。LODごとのバッチを順に描く
    sm.Bind("ocean_instance_vs");
    // Rings
    {
        GPU_EVENT(profiler, "Rings");
        if (debug_draw_rings_)
        {
            for (int lod = 0; lod < OceanClipmap::kRingLODCount; ++lod)
            {
                const OceanClipmap::Mesh* mesh = clipmap.GetRingMeshLOD(lod);
                const OceanClipmap::InstanceBatch& batch = clipmap.GetRingBatchLOD(lod);
                if (mesh == nullptr || batch.instance_count == 0)
                    continue;
                DrawInstanced(immediate_context, *mesh, batch);
            }
        }
    }

    // Trims
    {
        GPU_EVENT(profiler, "Trims");
        if (debug_draw_trims_)
            DrawInstanced(immediate_context, clipmap.GetTrimMesh(), clipmap.GetTrimBatch());
    }

    // 使い終わった海面用SRVとシェーダーを解除する(次のパスでRTV/UAVと衝突しないように)
    D3D11Helper::ReleaseVSSrvs(immediate_context, 10, 3);
    D3D11Helper::ReleasePSSrvs(immediate_context, 10, 9);
    sm.UnBind(ShaderManager::Type::VS);
    sm.UnBind(ShaderManager::Type::PS);
    render_state->SetRasterizerState(RenderState::RasterizerState::SOLID_CULL_NONE);
}

void OceanRenderer::RenderGBuffer(const RenderContext& rc, const OceanClipmap& clipmap)
{
    ID3D11DeviceContext* immediate_context = rc.immediate_context;
    auto& profiler = Graphics::Instance().GetGpuProfiler();
    auto* render_state = Graphics::Instance().GetRenderState();
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    {
        GPU_EVENT(profiler, "Setup");
        // Oceanリソース
        BindVSResources(immediate_context, rc);
        BindPSResources(immediate_context, rc);
        // パイプライン設定
        immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        // GBuffer描画: 背景を読まず、法線・表面情報・深度のみ出力する
        sm.Bind("ocean_geometry_ps");
        sm.Bind("ocean_vs");
    }

    // 非インスタンス描画
    // Center
    {
        GPU_EVENT(profiler, "Center");
        if (debug_draw_center_)
            DrawElement(immediate_context, clipmap.GetCenter(), false);
    }
    // Skirt
    {
        GPU_EVENT(profiler, "Skirt");
        if (debug_draw_skirt_)
            DrawElement(immediate_context, clipmap.GetSkirt(), false);
    }

    // インスタンス描画
    sm.Bind("ocean_instance_vs");
    // Rings
    {
        GPU_EVENT(profiler, "Rings");
        if (debug_draw_rings_)
        {
            for (int lod = 0; lod < OceanClipmap::kRingLODCount; ++lod)
            {
                const OceanClipmap::Mesh* mesh = clipmap.GetRingMeshLOD(lod);
                const OceanClipmap::InstanceBatch& batch = clipmap.GetRingBatchLOD(lod);
                if (mesh == nullptr || batch.instance_count == 0)
                    continue;
                DrawInstanced(immediate_context, *mesh, batch);
            }
        }
    }

    // Trims
    {
        GPU_EVENT(profiler, "Trims");
        if (debug_draw_trims_)
            DrawInstanced(immediate_context, clipmap.GetTrimMesh(), clipmap.GetTrimBatch());
    }

    // シェーダーリソースのクリア
    D3D11Helper::ReleaseVSSrvs(immediate_context, 10, 3);
    D3D11Helper::ReleasePSSrvs(immediate_context, 10, 10);
    sm.UnBindAll();
    render_state->SetRasterizerState(RenderState::RasterizerState::SOLID_CULL_NONE);
}

void OceanRenderer::RenderWireframe(const RenderContext& rc, const OceanClipmap& clipmap)
{
    // デバッグ用: ワイヤーフレームON時のみ、専用PSで重ね描きする
    if (!debug_wire_)
        return;
    auto* dc = rc.immediate_context;
    auto& profiler = Graphics::Instance().GetGpuProfiler();
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    auto* rs = Graphics::Instance().GetRenderState();
    GPU_EVENT(profiler, "OceanWireframe");
    // VSで波の変位を参照して頂点を動かす
    // VSで波の変位を参照する
    BindVSResources(dc, rc);
    rs->SetRenderState(RenderState::BlendState::NONE, RenderState::DepthState::TEST,
                       RenderState::RasterizerState::WIRE_CULL_NONE);
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    // ワイヤーフレーム専用ピクセルシェーダー
    sm.Bind("ocean_wire_ps");
    sm.Bind("ocean_vs");
    // Center
    if (debug_draw_center_)
        DrawElement(dc, clipmap.GetCenter(), true);
    // Skirt
    if (debug_draw_skirt_)
        DrawElement(dc, clipmap.GetSkirt(), true);
    // Rings
    sm.Bind("ocean_instance_vs");
    if (debug_draw_rings_)
    {
        for (int lod = 0; lod < OceanClipmap::kRingLODCount; ++lod)
        {
            const auto* mesh = clipmap.GetRingMeshLOD(lod);
            const auto& batch = clipmap.GetRingBatchLOD(lod);
            if (!mesh || batch.instance_count == 0)
                continue;
            DrawInstanced(dc, *mesh, batch);
        }
    }

    // Trims
    if (debug_draw_trims_)
    {
        DrawInstanced(dc, clipmap.GetTrimMesh(), clipmap.GetTrimBatch());
    }

    // リソース解放
    D3D11Helper::ReleaseVSSrvs(dc, 10, 3);
    sm.UnBindAll();
    rs->SetRasterizerState(RenderState::RasterizerState::SOLID_CULL_NONE);
}

void OceanRenderer::DrawGUI()
{
    if (ImGui::CollapsingHeader(L("Ocean Mesh", "海面メッシュ"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Checkbox(L("Draw Wire", "ワイヤーフレーム"), &debug_wire_);
        ImGui::Checkbox(L("Draw Center", "中央メッシュ"), &debug_draw_center_);
        ImGui::Checkbox(L("Draw Rings", "リング"), &debug_draw_rings_);
        ImGui::Checkbox(L("Draw Trims", "トリム"), &debug_draw_trims_);
        ImGui::Checkbox(L("Draw Skirt", "スカート"), &debug_draw_skirt_);
    }
}

void OceanRenderer::DrawElement(ID3D11DeviceContext* immediate_context, const OceanClipmap::OceanElement& element,
                                bool is_debug)
{
    if (!element.active || !element.mesh)
        return;
    // オブジェクト単位の定数(ワールド行列・LOD)を更新して描画する
    auto* data = ocean_obj_cb_->GetData();
    data->world = element.transform.GetWorld();
    data->lod_mode = static_cast<int>(element.lod);
    data->is_debug = is_debug ? 1 : 0;
    ocean_obj_cb_->UpdateBuffer(immediate_context, OCEAN_OBJECT_CB_SLOT);
    UINT stride = sizeof(OceanClipmap::Vertex);
    UINT offset = 0;
    ID3D11Buffer* vb = element.mesh->vertex_buffer.Get();
    immediate_context->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    immediate_context->IASetIndexBuffer(element.mesh->index_buffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    immediate_context->DrawIndexed(static_cast<UINT>(element.mesh->indices.size()), 0, 0);
}

void OceanRenderer::DrawInstanced(ID3D11DeviceContext* immediate_context, const OceanClipmap::Mesh& mesh,
                                  const OceanClipmap::InstanceBatch& batch)
{
    if (immediate_context == nullptr || batch.instance_count == 0 || batch.index_count == 0 || !mesh.vertex_buffer ||
        !mesh.index_buffer || !batch.buffer)
    {
        return;
    }

    // ストリーム0:メッシュ頂点 / ストリーム1:インスタンスデータ(ワールド行列・LOD)
    UINT strides[2] = {sizeof(OceanClipmap::Vertex), sizeof(OceanClipmap::OceanInstance)};
    UINT offsets[2] = {0, 0};
    ID3D11Buffer* buffers[2] = {mesh.vertex_buffer.Get(), batch.buffer.Get()};
    immediate_context->IASetVertexBuffers(0, 2, buffers, strides, offsets);
    immediate_context->IASetIndexBuffer(mesh.index_buffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    immediate_context->DrawIndexedInstanced(batch.index_count, batch.instance_count, 0, 0, 0);
}

void OceanRenderer::BindVSResources(ID3D11DeviceContext* immediate_context, const RenderContext& rc)
{
    const auto& ocean = rc.resources.ocean;
    // VS: 変位(10〜12)
    immediate_context->VSSetShaderResources(10, static_cast<UINT>(ocean.displacement_srvs.size()),
                                            ocean.displacement_srvs.data());
}

void OceanRenderer::BindPSResources(ID3D11DeviceContext* immediate_context, const RenderContext& rc)
{
    const auto& ocean = rc.resources.ocean;
    // PS: 変位(10〜12)、微分=法線(13〜15)、乱流(16〜18)、波紋(19)
    immediate_context->PSSetShaderResources(10, static_cast<UINT>(ocean.displacement_srvs.size()),
                                            ocean.displacement_srvs.data());
    immediate_context->PSSetShaderResources(13, static_cast<UINT>(ocean.derivative_srvs.size()),
                                            ocean.derivative_srvs.data());
    immediate_context->PSSetShaderResources(16, static_cast<UINT>(ocean.turbulence_srvs.size()),
                                            ocean.turbulence_srvs.data());
    if (ocean.ripple_derivative_srv)
    {
        auto* srv = ocean.ripple_derivative_srv;
        immediate_context->PSSetShaderResources(19, 1, &srv);
    }
}
#include "ocean_geometry_buffer.h"

#include <imgui.h>

#include "engine/resource/buffer/depth_buffer.h"
#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/imgui_helper.h"
#include "engine/system/utility/misc.h"

#include "engine/renderer/fullscreen_quad.h"
#include "engine/renderer/render_context.h"

#include "demo/ocean/wave/wave_settings.h"

OceanGeometryBuffer::OceanGeometryBuffer(ID3D11Device* device, UINT width, UINT height)
{
    CreateRenderTargets(device, width, height);
    CreateDepthBuffer(device, width, height);
    CreateViewport(width, height);
    fullscreen_quad_ = std::make_unique<FullscreenQuad>();
}

OceanGeometryBuffer::~OceanGeometryBuffer() {}

void OceanGeometryBuffer::CreateRenderTargets(ID3D11Device* device, UINT width, UINT height)
{
    // GB_NORMAL_LOD / GB_SURFACE はFP16、GB_DEPTHはFP32で保持する
    constexpr DXGI_FORMAT formats[GB_MAX]{
        DXGI_FORMAT_R16G16B16A16_FLOAT,
        DXGI_FORMAT_R16G16B16A16_FLOAT,
        DXGI_FORMAT_R32_FLOAT,
    };

    for (size_t i = 0; i < GB_MAX; ++i)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = formats[i];
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        HRESULT hr = device->CreateTexture2D(&desc, nullptr, render_target_buffers_[i].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
        hr = device->CreateRenderTargetView(render_target_buffers_[i].Get(), nullptr,
                                            render_target_views_[i].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
        hr = device->CreateShaderResourceView(render_target_buffers_[i].Get(), nullptr,
                                              render_target_shader_resource_views_[i].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }
}

void OceanGeometryBuffer::CreateDepthBuffer(ID3D11Device* device, UINT width, UINT height)
{
    depth_buffer_ = std::make_unique<DepthBuffer>(device, width, height);
}

void OceanGeometryBuffer::CreateViewport(UINT width, UINT height)
{
    viewport_.Width = static_cast<float>(width);
    viewport_.Height = static_cast<float>(height);
    viewport_.TopLeftX = 0.0f;
    viewport_.TopLeftY = 0.0f;
    viewport_.MinDepth = 0.0f;
    viewport_.MaxDepth = 1.0f;
}

void OceanGeometryBuffer::Clear(ID3D11DeviceContext* immediate_context)
{
    // w=-1で「海面が描かれていないピクセル」を判別できるようにする
    const float clear_colors[GB_MAX][4] = {{0.0f, 0.0f, 0.0f, -1.0f}, // xyz : Normal, w : 未描画LOD
                                           {0.0f, 0.0f, 0.0f, 0.0f},
                                           {0.0f, 0.0f, 0.0f, 0.0f}};
    for (size_t i = 0; i < GB_MAX; ++i)
    {
        immediate_context->ClearRenderTargetView(render_target_views_[i].Get(), clear_colors[i]);
    }

    depth_buffer_->Clear(immediate_context);
}

void OceanGeometryBuffer::BeginGeometryPass(ID3D11DeviceContext* immediate_context)
{
    // 呼び出し元の描画先とビューポートを退避する(End時に復元)
    cached_viewport_count_ = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    immediate_context->RSGetViewports(&cached_viewport_count_, cached_viewports_);
    // 前回の参照を解放してから取得する
    for (auto& rtv : cached_render_target_views_)
        rtv.Reset();
    cached_depth_stencil_view_.Reset();
    ID3D11RenderTargetView* rtvs[GB_MAX]{};
    immediate_context->OMGetRenderTargets(GB_MAX, rtvs, cached_depth_stencil_view_.GetAddressOf());
    for (size_t i = 0; i < GB_MAX; ++i)
        cached_render_target_views_[i].Attach(rtvs[i]); // 所有権を ComPtr に移す
    immediate_context->RSSetViewports(1, &viewport_);
    ID3D11RenderTargetView* gb_rtvs[GB_MAX];
    for (size_t i = 0; i < GB_MAX; ++i)
        gb_rtvs[i] = render_target_views_[i].Get();
    immediate_context->OMSetRenderTargets(GB_MAX, gb_rtvs, depth_buffer_->GetDepthStencilView());
}

void OceanGeometryBuffer::EndGeometryPass(ID3D11DeviceContext* immediate_context)
{
    immediate_context->RSSetViewports(cached_viewport_count_, cached_viewports_);
    ID3D11RenderTargetView* rtv = cached_render_target_views_[0].Get();
    immediate_context->OMSetRenderTargets(1, &rtv, cached_depth_stencil_view_.Get());
}

void OceanGeometryBuffer::LightingPass(const RenderContext& rc)
{
    auto* dc = rc.immediate_context;
    // SRVの並びは ocean_lighting_ps のレジスタ順に合わせている
    // GBufferをPSへ渡す
    ID3D11ShaderResourceView* srvs[]{
        rc.resources.scene_color,
        rc.resources.scene_depth,
        render_target_shader_resource_views_[GB_NORMAL_LOD].Get(),
        render_target_shader_resource_views_[GB_SURFACE].Get(),
        render_target_shader_resource_views_[GB_DEPTH].Get(),
        rc.resources.shadow_map,
        rc.resources.ssr,
    };
    dc->PSSetShaderResources(0, _countof(srvs), srvs);
    // Fullscreen Quad描画
    fullscreen_quad_->Blit(dc, srvs, 0, _countof(srvs), "ocean_lighting_ps");
    D3D11Helper::ReleasePSSrvs(dc, 0, _countof(srvs));
}

void OceanGeometryBuffer::DrawGUI()
{
    ImGui::PushID(this);
    const float available_width = ImGui::GetContentRegionAvail().x;
    const float image_width = (available_width - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const float image_height = image_width * 9.0f / 16.0f;

#if _DEBUG

    ImGuiHelper::ShowTexture("Normal", render_target_shader_resource_views_[GB_NORMAL_LOD].Get(),
                             {image_width, image_height});
    ImGui::SameLine();
    ImGuiHelper::ShowTexture("FFT Data(R : turbulence,G : curvature, B : foam, A : lod scale)",
                             render_target_shader_resource_views_[GB_SURFACE].Get(), {image_width, image_height});
    ImGuiHelper::ShowTexture("Depth", render_target_shader_resource_views_[GB_DEPTH].Get(),
                             {image_width, image_height});

#else

    ImGuiHelper::ShowTexture("法線", render_target_shader_resource_views_[GB_NORMAL_LOD].Get(),
                             {image_width, image_height});
    ImGui::SameLine();
    ImGuiHelper::ShowTexture("FFT データ(R : turbulence,G : curvature, B : foam, A : lod scale)",
                             render_target_shader_resource_views_[GB_SURFACE].Get(), {image_width, image_height});
    ImGuiHelper::ShowTexture("深度", render_target_shader_resource_views_[GB_DEPTH].Get(), {image_width, image_height});

#endif

    ImGui::PopID();
}
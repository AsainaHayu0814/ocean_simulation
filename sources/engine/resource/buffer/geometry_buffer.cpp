#include "geometry_buffer.h"

#include <imgui.h>

#include "engine/core/graphics.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"

#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/imgui_helper.h"
#include "engine/system/utility/misc.h"
#include "engine/renderer/render_context.h"

GeometryBuffer::GeometryBuffer(ID3D11Device* device, UINT width, UINT height)
{
    HRESULT hr = S_OK;

    DXGI_FORMAT formats[GB_MAX] =
        {
            DXGI_FORMAT_R16G16B16A16_FLOAT,
            DXGI_FORMAT_R16G16B16A16_FLOAT,
            DXGI_FORMAT_R16G16B16A16_FLOAT,
            DXGI_FORMAT_R16G16B16A16_FLOAT,
            DXGI_FORMAT_R32_FLOAT,
        };

    for (size_t render_target_index = 0; render_target_index < GB_MAX; ++render_target_index)
    {
        D3D11_TEXTURE2D_DESC texture2d_desc = {};
        texture2d_desc.Width = width;
        texture2d_desc.Height = height;
        texture2d_desc.MipLevels = 1;
        texture2d_desc.ArraySize = 1;
        texture2d_desc.Format = formats[render_target_index];
        texture2d_desc.SampleDesc.Count = 1;
        texture2d_desc.SampleDesc.Quality = 0;
        texture2d_desc.Usage = D3D11_USAGE_DEFAULT;
        texture2d_desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        texture2d_desc.CPUAccessFlags = 0;
        texture2d_desc.MiscFlags = 0;

        hr = device->CreateTexture2D(&texture2d_desc, 0,
                                     render_target_buffers_[render_target_index].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        D3D11_RENDER_TARGET_VIEW_DESC render_target_view_desc = {};
        render_target_view_desc.Format = texture2d_desc.Format;
        render_target_view_desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;

        hr = device->CreateRenderTargetView(render_target_buffers_[render_target_index].Get(),
                                            &render_target_view_desc, &render_target_views_[render_target_index]);
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        D3D11_SHADER_RESOURCE_VIEW_DESC shader_resource_view_desc = {};
        shader_resource_view_desc.Format = texture2d_desc.Format;
        shader_resource_view_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        shader_resource_view_desc.Texture2D.MipLevels = 1;

        hr = device->CreateShaderResourceView(render_target_buffers_[render_target_index].Get(),
                                              &shader_resource_view_desc, &render_target_shader_resource_views_[render_target_index]);
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    fullscreen_quad_ = std::make_unique<FullscreenQuad>();
    depth_buffer_ = std::make_unique<DepthBuffer>(device, width, height);

    viewport_.Width = static_cast<float>(width);
    viewport_.Height = static_cast<float>(height);
    viewport_.MinDepth = 0.0f;
    viewport_.MaxDepth = 1.0f;
    viewport_.TopLeftX = 0.0f;
    viewport_.TopLeftY = 0.0f;
}

void GeometryBuffer::Clear(ID3D11DeviceContext* immediate_context)
{
    float color[4] = {0, 0, 0, 0};
    for (size_t render_target_index = 0; render_target_index < GB_MAX; ++render_target_index)
    {
        immediate_context->ClearRenderTargetView(render_target_views_[render_target_index].Get(), color);
    }
    depth_buffer_->Clear(immediate_context);
}

void GeometryBuffer::DrawGUI()
{
    ImGui::PushID(this);

    const float available_width = ImGui::GetContentRegionAvail().x;
    const float image_width = (available_width - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const float image_height = image_width * 9.0f / 16.0f;

#if _DEBUG

    ImGuiHelper::ShowTexture("Albedo", render_target_shader_resource_views_[GB_BASECOLOR].Get(), {image_width, image_height});
    ImGui::SameLine();
    ImGuiHelper::ShowTexture("Emissive", render_target_shader_resource_views_[GB_EMISSIVE].Get(), {image_width, image_height});

    ImGuiHelper::ShowTexture("Normal", render_target_shader_resource_views_[GB_NORMAL].Get(), {image_width, image_height});
    ImGui::SameLine();
    ImGuiHelper::ShowTexture("Depth", render_target_shader_resource_views_[GB_DEPTH].Get(), {image_width, image_height});

    ImGuiHelper::ShowTexture("Parameter(roughness, metalness, occlusion_factor, occlusion_strength)", render_target_shader_resource_views_[GB_PARAMETER].Get(), {image_width, image_height});

#else

    ImGuiHelper::ShowTexture("ベースカラー", render_target_shader_resource_views_[GB_BASECOLOR].Get(), {image_width, image_height});
    ImGui::SameLine();
    ImGuiHelper::ShowTexture("発光", render_target_shader_resource_views_[GB_EMISSIVE].Get(), {image_width, image_height});

    ImGuiHelper::ShowTexture("法線", render_target_shader_resource_views_[GB_NORMAL].Get(), {image_width, image_height});
    ImGui::SameLine();
    ImGuiHelper::ShowTexture("深度", render_target_shader_resource_views_[GB_DEPTH].Get(), {image_width, image_height});

    ImGuiHelper::ShowTexture("パラメータ(roughness, metalness, occlusion_factor, occlusion_strength)", render_target_shader_resource_views_[GB_PARAMETER].Get(), {image_width, image_height});

#endif

    ImGui::PopID();
}

void GeometryBuffer::BeginGeometryPass(ID3D11DeviceContext* immediate_context)
{
    cached_viewport_count_ = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    immediate_context->RSGetViewports(&cached_viewport_count_, cached_viewports_);

    // 前回の参照を解放してから取得する
    for (auto& rtv : cached_render_target_views_)
        rtv.Reset();
    cached_depth_stencil_view_.Reset();

    ID3D11RenderTargetView* old_rtvs[GB_MAX]{};
    immediate_context->OMGetRenderTargets(GB_MAX, old_rtvs, cached_depth_stencil_view_.GetAddressOf());
    for (size_t i = 0; i < GB_MAX; ++i)
        cached_render_target_views_[i].Attach(old_rtvs[i]);

    immediate_context->RSSetViewports(1, &viewport_);

    ID3D11RenderTargetView* gb_rtvs[GB_MAX];
    for (size_t i = 0; i < GB_MAX; ++i)
        gb_rtvs[i] = render_target_views_[i].Get();
    immediate_context->OMSetRenderTargets(GB_MAX, gb_rtvs, depth_buffer_->GetDepthStencilView());
}

void GeometryBuffer::EndGeometryPass(ID3D11DeviceContext* immediate_context)
{
    immediate_context->RSSetViewports(cached_viewport_count_, cached_viewports_);

    ID3D11RenderTargetView* rtv = cached_render_target_views_[0].Get();
    immediate_context->OMSetRenderTargets(1, &rtv, cached_depth_stencil_view_.Get());
}

void GeometryBuffer::LightingPass(RenderContext& rc)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    auto* dc = rc.immediate_context;

    // GBufferをPSへ渡す
    ID3D11ShaderResourceView* srvs[]{
        render_target_shader_resource_views_[GB_BASECOLOR].Get(),
        render_target_shader_resource_views_[GB_EMISSIVE].Get(),
        render_target_shader_resource_views_[GB_NORMAL].Get(),
        render_target_shader_resource_views_[GB_PARAMETER].Get(),
        render_target_shader_resource_views_[GB_DEPTH].Get(),
        rc.resources.gtao,
        rc.resources.shadow_map,
    };
    dc->PSSetShaderResources(0, _countof(srvs), srvs);

    // Fullscreen Quad描画
    fullscreen_quad_->Blit(dc, srvs, 0, _countof(srvs), "deferred_lighting_ps");

    D3D11Helper::ReleasePSSrvs(dc, 0, _countof(srvs));
}

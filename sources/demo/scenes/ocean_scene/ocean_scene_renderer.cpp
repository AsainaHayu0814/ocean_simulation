#include "ocean_scene_renderer.h"

#include <DirectXMath.h>
#include <imgui.h>

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"
#include "engine/system/utility/d3d11_helper.h"
#include "engine/renderer/irenderable.h"
#include "engine/resource/buffer/framebuffer.h"
#include "engine/resource/buffer/geometry_buffer.h"
#include "engine/system/shape_renderer/shape_renderer.h"
#include "engine/renderer/render_context.h"
#include "engine/renderer/render_list.h"
#include "demo/ocean/ocean_system.h"
#include "demo/ocean/render/ocean_geometry_buffer.h"
#include "demo/environment_map/environment_map.h"
#include "demo/environment_system/environment_system.h"
#include "demo/cascaded_shadowmaps/cascaded_shadowmaps.h"
#include "engine/renderer/fullscreen_quad.h"
#include "demo/posteffects/posteffect_manager.h"
#include "demo/posteffects/ocean_caustics/ocean_caustics.h"
#include "demo/posteffects/ambient_occlusion/ground_truth_ambient_occlusion.h"
#include "demo/posteffects/screen_space_reflection/ocean_screen_space_reflection.h"
#include "demo/posteffects/volumetric_cloudscapes/volumetric_cloudscapes.h"
#include "demo/posteffects/exponential_height_fog/exponential_height_fog.h"
#include "demo/posteffects/depth_of_field/depth_of_field.h"
#include "demo/posteffects/bloom/bloom.h"
#include "demo/posteffects/tone_mapping/tone_mapping.h"
#include "demo/posteffects/fxaa/fxaa.h"

namespace
{
using Blend = RenderState::BlendState;
using Depth = RenderState::DepthState;
using Raster = RenderState::RasterizerState;

constexpr UINT kShadowMapSize = 2048;
constexpr UINT kCascadeCount = 4;
constexpr unsigned int kShadowUpdateInterval = 2;
constexpr float kHalfResolution = 0.5f;
constexpr UINT kStencilRefCaustics = 1;
constexpr UINT kStencilRefOcean = 0;

// GPUプロファイラとレンダーステートへのアクセスを集約する
auto& Profiler()
{
    return Graphics::Instance().GetGpuProfiler();
}

RenderState* GetRS()
{
    return Graphics::Instance().GetRenderState();
}

// 描画パスごとのステート設定を共通化する
void ApplyRenderState(Blend blend, Depth depth, Raster raster)
{
    GetRS()->SetRenderState(blend, depth, raster);
}

// 一時的にシーン深度を差し替え、スコープ終了時に元の深度へ戻す
class ScopedSceneDepth
{
  public:
    ScopedSceneDepth(RenderContext& rc, ID3D11ShaderResourceView* depth) : rc_(rc), previous_(rc.resources.scene_depth)
    {
        rc_.resources.scene_depth = depth;
    }

    ~ScopedSceneDepth() { rc_.resources.scene_depth = previous_; }

    ScopedSceneDepth(const ScopedSceneDepth&) = delete;
    ScopedSceneDepth& operator=(const ScopedSceneDepth&) = delete;

  private:
    RenderContext& rc_;
    ID3D11ShaderResourceView* previous_;
};
} // namespace

// ============================================================================
// Initialize
// ============================================================================

OceanSceneRenderer::OceanSceneRenderer(ID3D11Device* device, float width, float height,
                                       EnvironmentSystem* environment_system)
{
    scene_cb_ = std::make_unique<ConstantBuffer<SceneConstants>>(device);
    environment_system_ = environment_system;
    shape_renderer_ = std::make_unique<ShapeRenderer>(device);
    fullscreen_quad_ = std::make_unique<FullscreenQuad>();

    // 描画に必要なバッファとポストエフェクトを初期化する
    CreateRenderTargets(device, width, height);
    CreatePostEffects(device, width, height, environment_system);
}

OceanSceneRenderer::~OceanSceneRenderer() = default;

void OceanSceneRenderer::CreateRenderTargets(ID3D11Device* device, float width, float height)
{
    // シーン描画・海面描画・シャドウ描画に使用するバッファを生成する
    environment_map_ = std::make_unique<EnvironmentMap>(device, width, height);
    geometry_buffer_ = std::make_unique<GeometryBuffer>(device, width, height);
    ocean_geometry_buffer_ = std::make_unique<OceanGeometryBuffer>(device, width, height);
    cascaded_shadowmaps_ = std::make_unique<CascadedShadowMaps>(device, kShadowMapSize, kShadowMapSize, kCascadeCount);

    // ライティング結果、深度合成結果、最終描画結果を保持する
    lighting_buffer_ = std::make_unique<FrameBuffer>(device, width, height, true);
    depth_composite_buffer_ = std::make_unique<FrameBuffer>(device, width, height, true);
    final_buffer_ = std::make_unique<FrameBuffer>(device, width, height, true);
}

void OceanSceneRenderer::CreatePostEffects(ID3D11Device* device, float width, float height,
                                           EnvironmentSystem* environment_system)
{
    // SSRとボリューメトリッククラウドは半解像度で処理負荷を抑える
    const float half_width = width * kHalfResolution;
    const float half_height = height * kHalfResolution;

    posteffect_manager_ = std::make_unique<PostEffectManager>(device);

    // 海面由来のコースティクスと環境遮蔽
    posteffect_manager_->AddEffect<OceanCaustics>(device, width, height);
    posteffect_manager_->AddEffect<GTAO>(device, width, height);

    // スクリーンスペース反射とボリューメトリック表現
    posteffect_manager_->AddEffect<OceanSSR>(device, half_width, half_height);
    posteffect_manager_->AddEffect<VolumetricCloudscapes>(device, half_width, half_height, environment_system);
    posteffect_manager_->AddEffect<ExponentialHeightFog>(device, width, height, environment_system);

    // 画面全体に適用するポストエフェクト
    posteffect_manager_->AddEffect<DepthOfField>(device, width, height);
    posteffect_manager_->AddEffect<Bloom>(device, width, height);
    posteffect_manager_->AddEffect<ToneMapping>(device, width, height);
    posteffect_manager_->AddEffect<FXAA>(device, width, height);
}

// ============================================================================
// Scene Constants
// ============================================================================

void OceanSceneRenderer::UpdateSceneConstants(const RenderContext& rc)
{
    auto* cb = scene_cb_->GetData();

    const float width = Graphics::Instance().GetScreenWidth();
    const float height = Graphics::Instance().GetScreenHeight();

    // 射影行列からnear/farを復元する
    const float m33 = rc.projection._33;
    const float m43 = rc.projection._43;
    const float near_z = -m43 / m33;
    const float far_z = (m33 * near_z) / (m33 - 1.0f);

    // カメラ位置とクリップ距離
    cb->camera_position = {rc.camera_position.x, rc.camera_position.y, rc.camera_position.z, 0.0f};
    cb->camera_param = {near_z, far_z, 0.0f, 0.0f};

    // ビュー・射影行列と、それぞれの逆行列を計算する
    const DirectX::XMMATRIX view = DirectX::XMLoadFloat4x4(&rc.view);
    const DirectX::XMMATRIX projection = DirectX::XMLoadFloat4x4(&rc.projection);
    const DirectX::XMMATRIX view_projection = view * projection;

    cb->view = rc.view;
    cb->projection = rc.projection;

    DirectX::XMStoreFloat4x4(&cb->view_projection, view_projection);
    DirectX::XMStoreFloat4x4(&cb->inv_view, DirectX::XMMatrixInverse(nullptr, view));
    DirectX::XMStoreFloat4x4(&cb->inv_projection, DirectX::XMMatrixInverse(nullptr, projection));
    DirectX::XMStoreFloat4x4(&cb->inv_view_projection, DirectX::XMMatrixInverse(nullptr, view_projection));

    // 画面サイズと線形深度の復元に使用するパラメータ
    cb->screen_size = {width, height};
    cb->z_buffer_parameteres = {1.0f / far_z - 1.0f / near_z, 1.0f / near_z, 0.0f, 1.0f};

    // 時間情報
    cb->delta_time = rc.delta_time;
    cb->total_time = rc.total_time;

    // GPUへ転送し、シェーダーから参照できるよう定数バッファをバインドする
    scene_cb_->UpdateBuffer(rc.immediate_context, SCENE_CB_SLOT);
}

// ============================================================================
// Render
// ============================================================================

void OceanSceneRenderer::Render(RenderContext& rc, OceanSystem* ocean_system, const RenderList& scene)
{
    auto& profiler = Profiler();
    profiler.BeginFrame();

    // シャドウマップのSRVは固定なので、フレーム先頭で rc に登録しておく。
    rc.resources.shadow_map = cascaded_shadowmaps_->DepthMap().Get();

    // 描画前にシーン共通定数を更新・バインドする。
    UpdateSceneConstants(rc);

    // 海面の描画準備を行う
    if (ocean_system)
    {
        GPU_EVENT(profiler, "OceanPrepare");
        ocean_system->PrepareRender(rc);
    }

    // 前フレームや他の描画処理で残ったSRVバインドを解除する
    D3D11Helper::ReleaseVSSrvs(rc.immediate_context);
    D3D11Helper::ReleasePSSrvs(rc.immediate_context);

    // Shadow
    {
        GPU_EVENT(profiler, "Shadow");
        // カメラ移動に追従できるよう毎フレーム更新する
        RenderShadowPass(rc, scene);
    }

    // Geometry
    {
        GPU_EVENT(profiler, "Geometry");
        RenderGeometryPass(rc, ocean_system, scene);
    }

    // Deferred
    {
        GPU_EVENT(profiler, "Deferred");
        RenderAmbientOcclusionPass(rc);
        RenderLightingPass(rc);
        RenderSSRPass(rc);
    }

    // Depth Composite
    {
        GPU_EVENT(profiler, "DepthComposite");
        RenderDepthCompositePass(rc);
    }

    // Volumetric Cloud
    {
        GPU_EVENT(profiler, "VolumetricCloud");

        // 雲のレイマーチングで合成後のシーン深度を参照する
        ScopedSceneDepth depth_scope(rc, depth_composite_buffer_->GetDepthBuffer()->GetShaderResourceView());
        RenderCloudPass(rc);
    }

    // Final
    {
        GPU_EVENT(profiler, "Final");
        RenderFinalPass(rc, ocean_system, scene);
    }

    // Post Process
    {
        GPU_EVENT(profiler, "PostProcess");
        PostProcessPass(rc);
    }

    // Present
    {
        GPU_EVENT(profiler, "Present");
        RenderPresentPass(rc);
    }

    profiler.EndFrame();
}

void OceanSceneRenderer::RenderShadowPass(RenderContext& rc, const RenderList& scene)
{
    auto* dc = rc.immediate_context;

    // シャドウマップを有効化し、カスケード行列と定数バッファを更新
    cascaded_shadowmaps_->Active(rc, 0.0f);

    // シーン内の描画対象をシャドウマップへ描画する
    for (IRenderable* renderable : scene.GetRenderables())
    {
        if (!renderable)
            continue;

        ApplyRenderState(Blend::NONE, Depth::TEST_WRITE, Raster::SOLID_CULL_NONE);
        renderable->RenderShadow(rc);
    }

    // 元のレンダーターゲットとビューポートに戻す
    cascaded_shadowmaps_->Deactive(dc);
}

// ============================================================================
// Geometry / GBuffer
// ============================================================================

void OceanSceneRenderer::RenderGeometryPass(RenderContext& rc, OceanSystem* ocean_system, const RenderList& scene)
{
    // 海面と通常オブジェクトをそれぞれのGBufferへ描画する
    if (ocean_system)
        RenderOceanGBufferPass(rc, ocean_system);

    RenderSceneGBufferPass(rc, scene);
}

void OceanSceneRenderer::RenderOceanGBufferPass(RenderContext& rc, OceanSystem* ocean_system)
{
    auto* dc = rc.immediate_context;

    ApplyRenderState(Blend::NONE, Depth::TEST_WRITE, Raster::SOLID_CULL_NONE);

    // 海面専用GBufferをクリアして描画先に設定する
    ocean_geometry_buffer_->Clear(dc);
    ocean_geometry_buffer_->BeginGeometryPass(dc);
    ocean_system->RenderGBuffer(rc);
    ocean_geometry_buffer_->EndGeometryPass(dc);

    // 後続の描画パスから参照できるよう、海面情報を登録する
    auto& resources = rc.resources;
    resources.ocean_normal = ocean_geometry_buffer_->GetRenderTargetSRV(OceanGeometryBuffer::GB_NORMAL_LOD);
    resources.ocean_fft = ocean_geometry_buffer_->GetRenderTargetSRV(OceanGeometryBuffer::GB_SURFACE);
    resources.ocean_depth = ocean_geometry_buffer_->GetRenderTargetSRV(OceanGeometryBuffer::GB_DEPTH);
}

void OceanSceneRenderer::RenderSceneGBufferPass(RenderContext& rc, const RenderList& scene)
{
    auto* dc = rc.immediate_context;

    ApplyRenderState(Blend::NONE, Depth::TEST_WRITE, Raster::SOLID_CULL_BACK);

    // 通常オブジェクト用GBufferをクリアして描画先に設定する
    geometry_buffer_->Clear(dc);
    geometry_buffer_->BeginGeometryPass(dc);

    for (IRenderable* renderable : scene.GetRenderables())
    {
        if (!renderable)
            continue;

        // 前の renderable が変更したステートを持ち越さない。
        ApplyRenderState(Blend::NONE, Depth::TEST_WRITE, Raster::SOLID_CULL_BACK);
        renderable->RenderGBuffer(rc);
    }

    geometry_buffer_->EndGeometryPass(dc);

    // 後続のDeferred処理で使用する法線と深度を登録する
    auto& resources = rc.resources;
    resources.scene_normal = geometry_buffer_->GetRenderTargetSRV(GeometryBuffer::GB_NORMAL);
    resources.scene_depth = geometry_buffer_->GetRenderTargetSRV(GeometryBuffer::GB_DEPTH);
}

// ============================================================================
// Deferred
// ============================================================================

void OceanSceneRenderer::RenderAmbientOcclusionPass(RenderContext& rc)
{
    GPU_EVENT(Profiler(), "GTAO");
    posteffect_manager_->Execute<GTAO>(rc);

    // 後続のライティングで使用する環境遮蔽結果を登録する
    rc.resources.gtao = posteffect_manager_->GetColorBuffer<GTAO>()->GetShaderResourceView();
}

void OceanSceneRenderer::RenderLightingPass(RenderContext& rc)
{
    auto* dc = rc.immediate_context;

    lighting_buffer_->Clear(dc, 0, 0, 0, 0);

    // GBuffer の深度をライティングバッファへコピーする。
    dc->CopyResource(lighting_buffer_->GetDepthBuffer()->GetTexture(),
                     geometry_buffer_->GetDepthBuffer()->GetTexture());

    lighting_buffer_->Activate(dc);

    ApplyRenderState(Blend::NONE, Depth::DISABLED, Raster::SOLID_CULL_NONE);

    // IBLリソースをバインドし、GBufferを使用したDeferred Lightingを実行する
    environment_map_->BindIBLResources(dc);
    geometry_buffer_->LightingPass(rc);

    lighting_buffer_->Deactivate(dc);

    // ライティング結果にコースティクスを加算する
    RenderCausticsPass(rc);
}

void OceanSceneRenderer::RenderCausticsPass(RenderContext& rc)
{
    auto& profiler = Profiler();
    auto* dc = rc.immediate_context;
    auto* rs = GetRS();

    // コースティクスを生成する
    {
        GPU_EVENT(profiler, "OceanCausticsGenerate");
        posteffect_manager_->Execute<OceanCaustics>(rc);
    }

    // ステンシルで海面下の対象を選択し、コースティクスを加算合成する
    ApplyRenderState(Blend::ADD, Depth::DISABLED, Raster::SOLID_CULL_NONE);
    rs->SetDepthStencilState(Depth::STENCIL_TEST, kStencilRefCaustics);

    {
        GPU_EVENT(profiler, "OceanCausticsComposite");
        lighting_buffer_->Activate(dc);
        fullscreen_quad_->Blit(dc, posteffect_manager_->GetColorBuffer<OceanCaustics>()->GetShaderResourceViewAddress(),
                               0, 1);
        lighting_buffer_->Deactivate(dc);
    }

    // 後続の描画で使用する深度・カラーリソースを更新する
    rs->SetDepthStencilState(Depth::DISABLED);
    rc.resources.scene_color = lighting_buffer_->GetColorBuffer()->GetShaderResourceView();
    rc.resources.scene_depth = geometry_buffer_->GetRenderTargetSRV(GeometryBuffer::GB_DEPTH);
}

void OceanSceneRenderer::RenderSSRPass(RenderContext& rc)
{
    GPU_EVENT(Profiler(), "OceanSSR");
    posteffect_manager_->Execute<OceanSSR>(rc);

    // SSRの入力・出力として使用するシーンカラーと深度を登録する
    rc.resources.scene_color = lighting_buffer_->GetColorBuffer()->GetShaderResourceView();
    rc.resources.scene_depth = lighting_buffer_->GetDepthBuffer()->GetShaderResourceView();
    rc.resources.ssr = posteffect_manager_->GetColorBuffer<OceanSSR>()->GetShaderResourceView();
}

// ============================================================================
// Depth Composite
// ============================================================================

void OceanSceneRenderer::RenderDepthCompositePass(RenderContext& rc)
{
    auto* dc = rc.immediate_context;

    ApplyRenderState(Blend::NONE, Depth::TEST_WRITE, Raster::SOLID_CULL_NONE);

    // 通常シーンと海面の深度を合成するため、深度バッファを初期化する
    depth_composite_buffer_->Clear(dc, 1, 1, 1, 1);
    depth_composite_buffer_->Activate(dc);

    // 通常シーンと海面の深度を比較し、手前側の深度を合成する
    ID3D11ShaderResourceView* srvs[] = {lighting_buffer_->GetDepthBuffer()->GetShaderResourceView(),
                                        ocean_geometry_buffer_->GetDepthBuffer()->GetShaderResourceView()};

    fullscreen_quad_->Blit(dc, srvs, 0, 2, "depth_composite_ps");
    depth_composite_buffer_->Deactivate(dc);
}

// ============================================================================
// Cloud
// ============================================================================

void OceanSceneRenderer::RenderCloudPass(RenderContext& rc)
{
    // 雲のレイマーチングに適したカリング設定で描画する
    ApplyRenderState(Blend::NONE, Depth::DISABLED, Raster::SOLID_CULL_FRONT);
    posteffect_manager_->Execute<VolumetricCloudscapes>(rc);
}

// ============================================================================
// Final Composite
// ============================================================================

void OceanSceneRenderer::RenderFinalPass(RenderContext& rc, OceanSystem* ocean_system, const RenderList& scene)
{
    auto& profiler = Profiler();
    auto* dc = rc.immediate_context;
    auto* rs = GetRS();

    final_buffer_->Clear(dc, 0, 0, 0, 0);

    // ステンシルを利用するため、シーン GBuffer の深度を使用する。
    final_buffer_->Activate(dc, geometry_buffer_->GetDepthBuffer()->GetDepthStencilView());

    // シーン
    ApplyRenderState(Blend::NONE, Depth::TEST, Raster::SOLID_CULL_NONE);
    fullscreen_quad_->Blit(dc, lighting_buffer_->GetColorBuffer()->GetShaderResourceViewAddress(), 0, 1);

    // 海面
    if (!ocean_system || !ocean_system->IsWireframeEnabled())
    {
        // ステンシル値で海面領域を識別し、海面のライティング結果を合成する
        ApplyRenderState(Blend::NONE, Depth::DISABLED, Raster::SOLID_CULL_NONE);
        rs->SetDepthStencilState(Depth::STENCIL_TEST_EQUAL, kStencilRefOcean);
        ocean_geometry_buffer_->LightingPass(rc);
        rs->SetDepthStencilState(Depth::DISABLED, 0);
    }

    // 雲
    ApplyRenderState(Blend::ALPHA, Depth::DISABLED, Raster::SOLID_CULL_NONE);
    fullscreen_quad_->Blit(
        dc, posteffect_manager_->GetColorBuffer<VolumetricCloudscapes>()->GetShaderResourceViewAddress(), 0, 1);

    // 透明オブジェクト
    {
        GPU_EVENT(profiler, "Transparent");
        ApplyRenderState(Blend::ALPHA, Depth::TEST, Raster::SOLID_CULL_BACK);

        for (IRenderable* renderable : scene.GetRenderables())
        {
            if (renderable)
                renderable->RenderTransparent(rc);
        }
    }

    // 海面ワイヤーフレーム
    if (ocean_system)
    {
        GPU_EVENT(profiler, "OceanWireframe");
        ApplyRenderState(Blend::NONE, Depth::TEST, Raster::WIRE_CULL_NONE);
        ocean_system->RenderWireframe(rc);
    }

    // 雨
    {
        GPU_EVENT(profiler, "Rain");
        ApplyRenderState(Blend::ALPHA, Depth::DISABLED, Raster::SOLID_CULL_NONE);
        environment_system_->Render(rc);
    }

    // デバッグ描画
    {
        GPU_EVENT(profiler, "DebugDraw");
        ApplyRenderState(Blend::ALPHA, Depth::TEST, Raster::SOLID_CULL_NONE);

        for (IRenderable* renderable : scene.GetRenderables())
        {
            if (renderable)
                renderable->RenderDebug(rc, shape_renderer_.get());
        }
    }

    final_buffer_->Deactivate(dc);

    // 後続のポストプロセスへ最終合成結果を渡す
    rc.resources.scene_color = final_buffer_->GetColorBuffer()->GetShaderResourceView();
}

// ============================================================================
// Post Process / Present
// ============================================================================

void OceanSceneRenderer::PostProcessPass(RenderContext& rc)
{
    auto& profiler = Profiler();

    // ポストエフェクトのチェーンを最終合成結果から開始する
    posteffect_manager_->BeginChain(rc.resources.scene_color);

    // フォグなどの深度依存エフェクトで使用する合成後の深度を登録する
    rc.resources.scene_depth = depth_composite_buffer_->GetDepthBuffer()->GetShaderResourceView();

    // 深度を利用するフォグ・被写界深度から順に適用する
    {
        GPU_EVENT(profiler, "ExponentialHeightFog");
        posteffect_manager_->Execute<ExponentialHeightFog>(rc);
    }

    {
        GPU_EVENT(profiler, "DepthOfField");
        posteffect_manager_->Execute<DepthOfField>(rc);
    }

    // 最後にブルーム、トーンマッピング、アンチエイリアスを適用する
    {
        GPU_EVENT(profiler, "Bloom");
        posteffect_manager_->Execute<Bloom>(rc);
    }

    {
        GPU_EVENT(profiler, "ToneMapping");
        posteffect_manager_->Execute<ToneMapping>(rc);
    }

    {
        GPU_EVENT(profiler, "FXAA");
        posteffect_manager_->Execute<FXAA>(rc);
    }
}

void OceanSceneRenderer::RenderPresentPass(const RenderContext& rc)
{
    // ポストエフェクトチェーンの最終結果をバックバッファへ出力する
    ID3D11ShaderResourceView* srv = posteffect_manager_->GetCurrentChainSRV();
    posteffect_manager_->GetFullscreenQuad()->Blit(rc.immediate_context, &srv, 0, 1);
}

// ============================================================================
// GUI
// ============================================================================

void OceanSceneRenderer::DrawInspector()
{
    if (ImGui::BeginTabBar("RendererTabs"))
    {
        if (ImGui::BeginTabItem("Post Effects"))
        {
            // ポストエフェクトごとのパラメータを編集する
            posteffect_manager_->DrawGUI();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Shadow"))
        {
            // カスケードシャドウの設定を編集する
            cascaded_shadowmaps_->DrawGUI();
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
}

void OceanSceneRenderer::DrawDemoGUI()
{
    if (ImGui::BeginTabItem("ポストエフェクト"))
    {
        ImGui::BeginChild("PostEffectScroll", ImVec2(0, 0));

        posteffect_manager_->DrawGUI();

        ImGui::EndChild();
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("シャドウ"))
    {
        ImGui::BeginChild("ShadowScroll", ImVec2(0, 0));

        cascaded_shadowmaps_->DrawGUI();

        ImGui::EndChild();
        ImGui::EndTabItem();
    }
}
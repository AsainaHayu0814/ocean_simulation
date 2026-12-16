#include "ocean_system.h"

#include <imgui.h>
#include <random>

#include "engine/core/graphics.h"

#include "engine/renderer/render_context.h"
#include "engine/system/utility/misc.h"
#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/imgui_helper.h"
#include "engine/system/gpu_timer/gpu_timer.h"

#include "demo/ocean/wave/wave_generator.h"
#include "demo/ocean/wave/wave_settings.h"
#include "demo/ocean/ripple/ripple_system.h"
#include "demo/ocean/clipmap/ocean_clipmap.h"
#include "demo/ocean/render/ocean_renderer.h"
#include "demo/ocean/query/water_query_system.h"

#include "demo/environment_system/environment_system.h"

OceanSystem::~OceanSystem()
{
    environment_system_ = nullptr;
}

// 各サブシステムを生成する。wave_settings_ に依存するものがあるため、生成順は変えないこと。
OceanSystem::OceanSystem(ID3D11Device* device, ID3D11DeviceContext* immediate_context,
                         EnvironmentSystem* environment_system)
    : environment_system_(environment_system)
{
    wave_settings_ = std::make_unique<WaveSettings>(device, immediate_context);
    wave_settings_gui_ = std::make_unique<WaveSettingsGUI>(*wave_settings_);
    wave_generator_ = std::make_unique<WaveGenerator>(device, immediate_context, wave_settings_.get());
    water_query_system_ = std::make_unique<WaterQuerySystem>(device);
    ripple_system_ = std::make_unique<RippleSystem>(device, immediate_context);
    ocean_clipmap_ = std::make_unique<OceanClipmap>();
    ocean_renderer_ = std::make_unique<OceanRenderer>(device);
}

void OceanSystem::Update(float elapsed_time)
{
    // 風などの環境値を波設定へ反映する
    wave_settings_->Update(environment_system_);
    // メッシュ設定の変更検知と、波スペクトルの再構築が必要かのチェック
    ocean_clipmap_->RefreshMeshes();
    wave_generator_->CheckRebuild(wave_settings_.get());

    ripple_system_->Update(elapsed_time, environment_system_);
}

void OceanSystem::PrepareRender(RenderContext& rc)
{
    auto& profiler = Graphics::Instance().GetGpuProfiler();
    auto* immediate_context = rc.immediate_context;

    // 海面用SRVスロットを解除する（前フレームの残りがUAV/RTVと衝突するのを防ぐ）
    D3D11Helper::ReleaseVSSrvs(immediate_context, 10, 3);
    D3D11Helper::ReleasePSSrvs(immediate_context, 10, 10);
    // 波設定の定数バッファをGPUへ送る（FFTなど以降のパスがこの値を参照する）
    wave_settings_->UpdateConstants(immediate_context);
    // 波のFFTを実行して変位・法線(微分)・乱流テクスチャを更新する
    {
        GPU_EVENT(profiler, "FFT");
        wave_generator_->SimulateWaves(immediate_context, wave_settings_.get());
    }
    // 水面高さクエリ。変位テクスチャを使うためFFTの後に実行する
    {
        GPU_EVENT(profiler, "Query");
        water_query_system_->Execute(immediate_context, wave_generator_->GetDisplacementSRVs());
    }

    // クリップマップをカメラに追従させ、波紋の中心もスナップ位置に合わせる（移動時のちらつき防止）
    {
        ocean_clipmap_->PrepareRender(rc);
        const auto& snapped = ocean_clipmap_->GetSnappedPosition();

        ripple_system_->SetRippleCenter(immediate_context, {snapped.x, snapped.z});
    }

    // 波紋シミュレーション（中心位置の確定後に実行）
    {
        GPU_EVENT(profiler, "Ripple");
        ripple_system_->SimulateRipples(immediate_context);
    }

    // 描画側が使う海面テクスチャをRenderContextへ登録する
    rc.resources.ocean.displacement_srvs = wave_generator_->GetDisplacementSRVs();
    rc.resources.ocean.derivative_srvs = wave_generator_->GetDerivativeSRVs();
    rc.resources.ocean.turbulence_srvs = wave_generator_->GetTurbulenceSRVs();
    rc.resources.ocean.ripple_derivative_srv = ripple_system_->GetDerivativeSRV();
}

void OceanSystem::Render(const RenderContext& rc)
{
    auto& profiler = Graphics::Instance().GetGpuProfiler();
    {
        GPU_EVENT(profiler, "Render");
        ocean_renderer_->Render(rc, *ocean_clipmap_);
    }
}

void OceanSystem::RenderGBuffer(const RenderContext& rc)
{
    auto& profiler = Graphics::Instance().GetGpuProfiler();
    {
        GPU_EVENT(profiler, "Render");
        ocean_renderer_->RenderGBuffer(rc, *ocean_clipmap_);
    }
}

void OceanSystem::RenderWireframe(const RenderContext& rc)
{
    // デバッグ用。未初期化時は何もしない
    if (!ocean_renderer_ || !ocean_clipmap_)
        return;

    ocean_renderer_->RenderWireframe(rc, *ocean_clipmap_);
}

void OceanSystem::DrawInspector()
{
    if (ImGui::CollapsingHeader("OceanSystem", ImGuiTreeNodeFlags_DefaultOpen))
    {
        wave_settings_gui_->DrawGUI();
        ocean_clipmap_->DrawGUI();
        ocean_renderer_->DrawGUI();
        wave_generator_->DrawGUI();
        ripple_system_->DrawGUI();
    }
}

// インスペクタを開かなくても使えるデモ用の簡易GUI（内容はDrawInspectorと同じ）
void OceanSystem::DrawDemoGUI()
{
    wave_settings_gui_->DrawGUI();
    ocean_clipmap_->DrawGUI();
    ocean_renderer_->DrawGUI();
    wave_generator_->DrawGUI();
    ripple_system_->DrawGUI();
}

// 以下は各サブシステムへの委譲のみ
float OceanSystem::GetWaterHeight(const DirectX::XMFLOAT3& position)
{
    return wave_generator_->GetWaterHeight(position, wave_settings_.get());
}

DirectX::XMFLOAT3 OceanSystem::GetWaterDisplacement(const DirectX::XMFLOAT3& position)
{
    return wave_generator_->GetWaterDisplacement(position, wave_settings_.get());
}

WaterQueryHandle* OceanSystem::CreateQuery()
{
    return water_query_system_->CreateQuery();
}

void OceanSystem::RemoveQuery(WaterQueryHandle* query)
{
    water_query_system_->RemoveQuery(query);
}
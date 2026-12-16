#include "ripple_system.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "engine/core/graphics.h"
#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/system/utility/imgui_helper.h"

#include "demo/environment_system/environment_system.h"

namespace
{
    constexpr UINT kRippleSize = 2048;
    constexpr UINT kMaxRippleSources = 128;
    constexpr UINT kThreadGroupSize = 8;
} // namespace

RippleSystem::RippleSystem(ID3D11Device* device, ID3D11DeviceContext* immediate_context)
{
    using namespace D3D11Helper;
    ripple_cb_ = std::make_unique<ConstantBuffer<RippleConstants>>(device);
    ripple_source_resources_ = CreateStructuredBuffer<RippleSource>(device, kMaxRippleSources, true, false);
    ripple_height_prev_resources_ =
        CreateTexture2D(device, kRippleSize, kRippleSize, DXGI_FORMAT_R16_FLOAT, false, "ripple.height_prev");
    ripple_height_curr_resources_ =
        CreateTexture2D(device, kRippleSize, kRippleSize, DXGI_FORMAT_R16_FLOAT, false, "ripple.height_curr");
    ripple_height_next_resources_ =
        CreateTexture2D(device, kRippleSize, kRippleSize, DXGI_FORMAT_R16_FLOAT, false, "ripple.height_next");
    ripple_derivatives_resources_ =
        CreateTexture2D(device, kRippleSize, kRippleSize, DXGI_FORMAT_R16G16_FLOAT, false, "ripple.derivatives");
    ripple_scroll_temp_resources_ =
        CreateTexture2D(device, kRippleSize, kRippleSize, DXGI_FORMAT_R16_FLOAT, false, "ripple.scroll_temp");
    // 高さテクスチャを0で初期化(静止した水面から開始)
    D3D11Helper::ClearUavsFloat(immediate_context, ripple_height_prev_resources_.uav.Get(), {0, 0, 0, 0});
    D3D11Helper::ClearUavsFloat(immediate_context, ripple_height_curr_resources_.uav.Get(), {0, 0, 0, 0});
    D3D11Helper::ClearUavsFloat(immediate_context, ripple_height_next_resources_.uav.Get(), {0, 0, 0, 0});
    upload_sources_.resize(kMaxRippleSources);
    auto* data = ripple_cb_->GetData();
    data->ripple_area = 256;
    data->wave_speed = 0.01f;
    data->ripple_damping = 0.98f;
    data->radius = 0.4f;
    data->strength = 0.3f;
}

RippleSystem::~RippleSystem() {}

void RippleSystem::Update(float elapsed_time, EnvironmentSystem* environment_system)
{
    static std::mt19937 rng(std::random_device{}());
    // 雨が降っていない間は発生させない
    // 雨粒と同じ判定(閾値以下なら降っていない)
    if (!environment_system->IsRaining())
    {
        ripple_accumulator_ = 0.0f;
        return;
    }

    auto* data = ripple_cb_->GetData();
    // 雨粒の発生数 × 波紋への反映割合
    const float rate = environment_system->GetRainDropsPerSecond() * ripple_spawn_ratio_;
    ripple_accumulator_ += rate * elapsed_time;
    const int spawn_count = std::min<int>(static_cast<int>(ripple_accumulator_), static_cast<int>(kMaxRippleSources));
    // 上限で捨てた分が溜まり続けないよう、端数(最大1個)だけ持ち越す
    ripple_accumulator_ = std::min<float>(ripple_accumulator_ - static_cast<float>(spawn_count), 1.0f);
    const float rain_radius = environment_system->GetRainRadius();
    std::uniform_real_distribution<float> angle_dist(0.0f, DirectX::XM_2PI);
    std::uniform_real_distribution<float> distance_dist(0.0f, 1.0f);
    for (int i = 0; i < spawn_count; ++i)
    {
        const float angle = angle_dist(rng);
        const float distance = rain_radius * std::sqrt(distance_dist(rng));
        DirectX::XMFLOAT2 position = {data->ripple_center.x + std::cos(angle) * distance,
                                      data->ripple_center.y + std::sin(angle) * distance};
        AddRipple(position, data->radius, data->strength);
    }
}

void RippleSystem::AddRipple(DirectX::XMFLOAT2 world_position, float radius, float strength)
{
    if (pending_sources_.size() >= kMaxRippleSources)
        return;
    RippleSource source{};
    source.world_position = world_position;
    source.radius = radius;
    source.strength = strength;
    pending_sources_.push_back(source);
}

void RippleSystem::SpawnRipples(ID3D11DeviceContext* immediate_context)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    auto* data = ripple_cb_->GetData();
    if (pending_sources_.empty())
    {
        data->ripple_source_count = 0;
        return;
    }

    data->ripple_source_count = static_cast<uint32_t>(pending_sources_.size());
    ripple_cb_->UpdateBuffer(immediate_context, RIPPLE_CB_SLOT);
    // アップロード用バッファにコピー
    std::copy(pending_sources_.begin(), pending_sources_.end(), upload_sources_.begin());

    immediate_context->UpdateSubresource(ripple_source_resources_.buffer.Get(),
        0, nullptr, upload_sources_.data(), 0, 0);

    // 発生源を高さテクスチャ(curr)へ書き込む
    sm.Bind("ripple_spawn_cs");
    immediate_context->CSSetShaderResources(0, 1, ripple_source_resources_.srv.GetAddressOf());
    immediate_context->CSSetUnorderedAccessViews(0, 1, ripple_height_curr_resources_.uav.GetAddressOf(), nullptr);
    immediate_context->Dispatch(kRippleSize / kThreadGroupSize, kRippleSize / kThreadGroupSize, 1);
    D3D11Helper::ReleaseCSSrvs(immediate_context, 0, 1);
    D3D11Helper::ReleaseUavs(immediate_context, 0, 1);
    pending_sources_.clear();
}

void RippleSystem::UpdateRipples(ID3D11DeviceContext* immediate_context)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    ripple_cb_->UpdateBuffer(immediate_context, RIPPLE_CB_SLOT);
    // 波動方程式で prev/curr から next を計算し、3枚をローテーションする
    sm.Bind("ripple_update_cs");
    ID3D11ShaderResourceView* srvs[] = {ripple_height_prev_resources_.srv.Get(),
                                        ripple_height_curr_resources_.srv.Get()};
    immediate_context->CSSetShaderResources(0, _countof(srvs), srvs);
    immediate_context->CSSetUnorderedAccessViews(0, 1, ripple_height_next_resources_.uav.GetAddressOf(), nullptr);
    immediate_context->Dispatch(kRippleSize / kThreadGroupSize, kRippleSize / kThreadGroupSize, 1);
    D3D11Helper::ReleaseCSSrvs(immediate_context, 0, 2);
    D3D11Helper::ReleaseUavs(immediate_context, 0, 1);
    std::swap(ripple_height_prev_resources_, ripple_height_curr_resources_);
    std::swap(ripple_height_curr_resources_, ripple_height_next_resources_);
}

void RippleSystem::GenerateDerivatives(ID3D11DeviceContext* immediate_context)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    // 高さの勾配(法線)を計算する。海面シェーダーが波紋の見た目に使う
    sm.Bind("ripple_derivative_cs");
    immediate_context->CSSetShaderResources(0, 1, ripple_height_curr_resources_.srv.GetAddressOf());
    immediate_context->CSSetUnorderedAccessViews(0, 1, ripple_derivatives_resources_.uav.GetAddressOf(), nullptr);
    immediate_context->Dispatch(kRippleSize / kThreadGroupSize, kRippleSize / kThreadGroupSize, 1);
    D3D11Helper::ReleaseCSSrvs(immediate_context, 0, 1);
    D3D11Helper::ReleaseUavs(immediate_context, 0, 1);
}

void RippleSystem::SimulateRipples(ID3D11DeviceContext* immediate_context)
{
    SpawnRipples(immediate_context);
    UpdateRipples(immediate_context);
    // 微分は2フレームに1回だけ更新して負荷を抑える
    static uint32_t frame = 0;
    if ((frame++ & 1) == 0)
    {
        GenerateDerivatives(immediate_context);
    }
}

void RippleSystem::SetRippleCenter(ID3D11DeviceContext* immediate_context, DirectX::XMFLOAT2 ripple_center)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    auto* data = ripple_cb_->GetData();
    if (first_center_update_)
    {
        previous_center_ = ripple_center;
        data->ripple_center = ripple_center;
        data->offset_x = 0;
        data->offset_y = 0;
        ripple_cb_->UpdateBuffer(immediate_context, RIPPLE_CB_SLOT);
        first_center_update_ = false;
        return;
    }

    // カメラ追従で中心が動いたら、移動量をtexel単位に丸めてテクスチャ内容をずらす。波紋が流されず、ワールド上の位置に留まる
    float dx = ripple_center.x - previous_center_.x;
    float dz = ripple_center.y - previous_center_.y;
    float meters_per_texel = data->ripple_area / static_cast<float>(kRippleSize);
    int offset_x = static_cast<int>(roundf(dx / meters_per_texel));
    int offset_y = static_cast<int>(roundf(dz / meters_per_texel));
    if (offset_x != 0 || offset_y != 0)
    {
        data->offset_x = offset_x;
        data->offset_y = offset_y;
        ripple_cb_->UpdateBuffer(immediate_context, RIPPLE_CB_SLOT);
        sm.Bind("ripple_scroll_cs");
        ScrollTexture(immediate_context, ripple_height_prev_resources_);
        ScrollTexture(immediate_context, ripple_height_curr_resources_);
    }

    data->ripple_center = ripple_center;
    data->offset_x = 0;
    data->offset_y = 0;
    ripple_cb_->UpdateBuffer(immediate_context, RIPPLE_CB_SLOT);
    previous_center_ = ripple_center;
}

void RippleSystem::ScrollTexture(ID3D11DeviceContext* immediate_context, D3D11Helper::Texture2DResource& texture)
{
    // 一時テクスチャへずらしてコピーし、結果と入れ替える
    immediate_context->CSSetShaderResources(0, 1, texture.srv.GetAddressOf());
    immediate_context->CSSetUnorderedAccessViews(0, 1, ripple_scroll_temp_resources_.uav.GetAddressOf(), nullptr);
    immediate_context->Dispatch(kRippleSize / kThreadGroupSize, kRippleSize / kThreadGroupSize, 1);
    D3D11Helper::ReleaseCSSrvs(immediate_context, 0, 1);
    D3D11Helper::ReleaseUavs(immediate_context, 0, 1);
    std::swap(texture, ripple_scroll_temp_resources_);
}

void RippleSystem::DrawGUI()
{
    using namespace ImGuiHelper;
    RippleConstants* data = ripple_cb_->GetData();
    if (ImGui::CollapsingHeader(L("Ripple", "波紋"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat(L("Ripple Area", "波紋範囲"), &data->ripple_area, 1.0f, 16.0f, 2048.0f);
        ImGui::DragFloat(L("Wave Speed", "伝播速度"), &data->wave_speed, 0.01f, 0.01f, 2.0f);
        ImGui::DragFloat(L("Damping", "減衰率"), &data->ripple_damping, 0.001f, 0.90f, 1.0f);
        ImGui::DragFloat(L("Spawn Ratio", "発生割合"), &ripple_spawn_ratio_, 0.001f, 0.0f, 1.0f, "%.3f");
        ImGui::DragFloat(L("Radius", "半径"), &data->radius, 0.1f, 0.1f, 10.0f);
        ImGui::DragFloat(L("Strength", "強さ"), &data->strength, 0.01f, 0.0f, 10.0f);
        if (ImGui::TreeNodeEx(L("Textures", "テクスチャ"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGuiHelper::ShowTexture(L("Derivatives Texture", "法線テクスチャ"),
                                     ripple_derivatives_resources_.srv.Get(), {256, 256});
            ImGui::SameLine();
            ImGuiHelper::ShowTexture(L("Previous Texture", "前フレーム"), ripple_height_prev_resources_.srv.Get(),
                                     {256, 256});
            ImGuiHelper::ShowTexture(L("Current Texture", "現在"), ripple_height_curr_resources_.srv.Get(), {256, 256});
            ImGui::SameLine();
            ImGuiHelper::ShowTexture(L("Next Texture", "次フレーム"), ripple_height_next_resources_.srv.Get(),
                                     {256, 256});
            ImGui::TreePop();
        }
    }
}
#include "wave_generator.h"

#include <memory>
#include <imgui.h>
#include <random>

#include "engine/core/graphics.h"

#include "engine/system/utility/imgui_helper.h"

namespace
{
    using namespace ImGuiHelper;

    constexpr float kMinWaveNumber = 0.0001f;
    constexpr float kMaxWaveNumber = 9999.0f;

    constexpr int kHeightSolveIterations = 3;
}

WaveGenerator::WaveGenerator(ID3D11Device* device, ID3D11DeviceContext* immediate_context, WaveSettings* settings)
{
    fft_options_ = {32, 64, 128, 256, 512, 1024};
    current_fft_ = 3;

    CreateNoiseTexture(device, settings);

    for (int i = 0; i < kCascadeCount; ++i)
        cascades_[i] = std::make_unique<WaveCascade>(
            device, immediate_context, noise_texture_.Get(), settings);

    Initialize(settings);

    CreateReadbackTexture(device, settings->GetData()->fft_size);
}

WaveGenerator::~WaveGenerator()
{
}

void WaveGenerator::Initialize(WaveSettings* settings)
{
    // 各カスケードが担当する波数帯域を設定
    // JONSWAPスペクトルを近距離・中距離・遠距離へ分割する
    const float cascade1_boundary = 2 * DirectX::XM_PI / settings->GetData()->length_scale[1] * 6.f;
    const float cascade2_boundary = 2 * DirectX::XM_PI / settings->GetData()->length_scale[2] * 6.f;

    cascades_[0]->CalculateInitialSpectrum(settings, 0, kMinWaveNumber, cascade1_boundary);
    cascades_[1]->CalculateInitialSpectrum(settings, 1, cascade1_boundary, cascade2_boundary);
    cascades_[2]->CalculateInitialSpectrum(settings, 2, cascade2_boundary, kMaxWaveNumber);
}

void WaveGenerator::UpdateCascades(
    ID3D11DeviceContext* immediate_context,
    WaveSettings* settings)
{
    auto& profiler = Graphics::Instance().GetGpuProfiler();

    // 各カスケードのFFT結果を現在時刻へ更新
    {
        GPU_EVENT(profiler, "Cascade0");
        cascades_[0]->CalculateWavesAtTime(immediate_context, &settings->GetCB());
    }

    {
        GPU_EVENT(profiler, "Cascade1");
        cascades_[1]->CalculateWavesAtTime(immediate_context, &settings->GetCB());
    }

    {
        GPU_EVENT(profiler, "Cascade2");
        cascades_[2]->CalculateWavesAtTime(immediate_context, &settings->GetCB());
    }
}

void WaveGenerator::SimulateWaves(ID3D11DeviceContext* immediate_context, WaveSettings* settings)
{
    UpdateCascades(immediate_context, settings);
}

void WaveGenerator::DrawGUI()
{
    static const char* names[] =
        {
            "Cascade 0 (Near)",
            "Cascade 1 (Middle)",
            "Cascade 2 (Far)"};

    if (ImGui::CollapsingHeader(L("Wave Cascades", "波カスケード"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        for (size_t i = 0; i < kCascadeCount; ++i)
        {
            ImGui::PushID(static_cast<int>(i));

            if (ImGui::TreeNodeEx(names[i], ImGuiTreeNodeFlags_DefaultOpen))
            {
                cascades_[i]->DrawGUI(static_cast<int>(i));
                ImGui::TreePop();
            }
            ImGui::PopID();
        }

        ImGui::Spacing();

        if (ImGui::TreeNodeEx(
                L("Noise Texture", "ノイズテクスチャ"),
                ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Image(noise_texture_.Get(), ImVec2(128, 128));
            ImGui::TreePop();
        }
    }
}

std::array<ID3D11ShaderResourceView*, WaveGenerator::kCascadeCount> WaveGenerator::GetDisplacementSRVs() const
{
    return CollectSRVs([](const WaveCascade& c)
                       { return c.GetDisplacementTextureSet().srv.Get(); });
}

std::array<ID3D11ShaderResourceView*, WaveGenerator::kCascadeCount> WaveGenerator::GetDerivativeSRVs() const
{
    return CollectSRVs([](const WaveCascade& c)
                       { return c.GetDerivativesTextureSet().srv.Get(); });
}

std::array<ID3D11ShaderResourceView*, WaveGenerator::kCascadeCount> WaveGenerator::GetTurbulenceSRVs() const
{
    return CollectSRVs([](const WaveCascade& c)
                       { return c.GetTurbulenceTextureSet().srv.Get(); });
}

void WaveGenerator::RefreshWaveData(ID3D11DeviceContext* immediate_context, WaveSettings* settings)
{
    // スペクトル情報から波の初期状態を再生成
    Initialize(settings);
    // 全カスケードの変位マップを再計算
    UpdateCascades(immediate_context, settings);
}

void WaveGenerator::CheckRebuild(WaveSettings* settings)
{
    if (settings->IsFullRebuildDirty())
    {
        RebuildAll(settings);

        settings->ClearFullRebuildDirty();
        settings->ClearSpectrumDirty();
    }
    else if (settings->IsSpectrumDirty())
    {
        RebuildSpectrum(settings);

        settings->ClearSpectrumDirty();
    }
}

void WaveGenerator::RebuildAll(WaveSettings* settings)
{

    auto& graphics = Graphics::Instance();
    auto* device = graphics.GetDevice();
    auto* immediate_context = graphics.GetDeviceContext();

    settings->UpdateConstants(immediate_context);

    CreateReadbackTexture(device, settings->GetData()->fft_size);

    for (auto& cascade : cascades_)
    {
        cascade->RecreateFFT(device, immediate_context, settings);
        cascade->CreateGPUResources(device, noise_texture_.Get(), settings);
    }

    RefreshWaveData(immediate_context, settings);
}

void WaveGenerator::RebuildSpectrum(WaveSettings* settings)
{
    auto* immediate_context = Graphics::Instance().GetDeviceContext();

    for (auto& cascade : cascades_)
    {
        cascade->UpdateSpectrumBuffer(immediate_context, settings);
    }

    RefreshWaveData(immediate_context, settings);

    float clear[4] = {1, 1, 1, 1};

    for (auto& cascade : cascades_)
    {
        immediate_context->ClearUnorderedAccessViewFloat(
            cascade->GetTurbulenceTextureSet().uav.Get(),
            clear);
    }
}

void WaveGenerator::ReadbackWaterData(ID3D11DeviceContext* immediate_context, WaveSettings* settings)
{
    const auto* settings_data = settings->GetData();
    const UINT fft_size = settings_data->fft_size;

    // Cascade0 の変位テクスチャをCPU読み取り用テクスチャへコピー
    auto* source_texture = cascades_[0]->GetDisplacementTextureSet().texture.Get();

    immediate_context->CopySubresourceRegion(readback_texture_.Get(), 0, 0, 0, 0, source_texture, 0, nullptr);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = immediate_context->Map(readback_texture_.Get(), 0, D3D11_MAP_READ, 0, &mapped);

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    if (FAILED(hr))
    {
        return;
    }

    const size_t element_count =
        static_cast<size_t>(fft_size) * fft_size;

    if (displacement_data_.size() != element_count)
    {
        displacement_data_.resize(element_count);
    }

    const size_t row_size = sizeof(DirectX::XMFLOAT4) * fft_size;

    auto* displacement_buffer = displacement_data_.data();

    // GPU上の変位データをCPU側へキャッシュ
    // 水面サンプリングに使用する
    for (UINT y = 0; y < fft_size; ++y)
    {
        const auto* mapped_row =
            reinterpret_cast<const DirectX::XMFLOAT4*>(
                static_cast<const uint8_t*>(mapped.pData) + mapped.RowPitch * y);

        memcpy(displacement_buffer + y * fft_size, mapped_row, row_size);
    }

    immediate_context->Unmap(readback_texture_.Get(), 0);
}

DirectX::XMFLOAT3 WaveGenerator::GetWaterDisplacement(const DirectX::XMFLOAT3& position, WaveSettings* settings)
{
    if (displacement_data_.empty())
    {
        OutputDebugStringA("displacement_data_ empty\n");
        return {};
    }

    // FFT変位マップをCPU側で双線形補間して取得
    // UVは周期境界として扱う
    const auto* data = settings->GetData();

    const UINT N = data->fft_size;
    const float length_scale = data->length_scale[0];

    float u = position.x / length_scale;
    float v = position.z / length_scale;

    u -= floorf(u);
    v -= floorf(v);

    float fx = u * (N - 1);
    float fy = v * (N - 1);

    int x0 = (int)fx;
    int y0 = (int)fy;

    int x1 = (x0 + 1) % N;
    int y1 = (y0 + 1) % N;

    float tx = fx - x0;
    float ty = fy - y0;

    const auto& p00 = displacement_data_[y0 * N + x0];
    const auto& p10 = displacement_data_[y0 * N + x1];
    const auto& p01 = displacement_data_[y1 * N + x0];
    const auto& p11 = displacement_data_[y1 * N + x1];

    DirectX::XMFLOAT3 displacement;

    displacement.x = std::lerp(
        std::lerp(p00.x, p10.x, tx),
        std::lerp(p01.x, p11.x, tx),
        ty);

    displacement.y = std::lerp(
        std::lerp(p00.y, p10.y, tx),
        std::lerp(p01.y, p11.y, tx),
        ty);

    displacement.z = std::lerp(
        std::lerp(p00.z, p10.z, tx),
        std::lerp(p01.z, p11.z, tx),
        ty);

    return displacement;
}

float WaveGenerator::GetWaterHeight(const DirectX::XMFLOAT3& position, WaveSettings* settings)
{
    DirectX::XMFLOAT3 sample_pos = position;

    // 水平方向の変位を打ち消すため反復的に補正
    for (int i = 0; i < kHeightSolveIterations; ++i)
    {
        auto displacement = GetWaterDisplacement(sample_pos, settings);

        sample_pos.x = position.x - displacement.x;
        sample_pos.z = position.z - displacement.z;
    }

    // 最終位置の高さを返す
    return GetWaterDisplacement(sample_pos, settings).y;
}

void WaveGenerator::CreateReadbackTexture(ID3D11Device* device, uint32_t size)
{
    // GPUからCPUへ変位データを取り出すための
    // Staging Texture を生成
    D3D11_TEXTURE2D_DESC desc = {};

    desc.Width = size;
    desc.Height = size;
    desc.MipLevels = 1;
    desc.ArraySize = 1;

    desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    HRESULT hr = device->CreateTexture2D(&desc, nullptr, readback_texture_.ReleaseAndGetAddressOf());

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
}

void WaveGenerator::CreateNoiseTexture(ID3D11Device* device, WaveSettings* settings)
{
    const uint32_t N = settings->GetData()->fft_size;
    auto noise_data = GenerateGaussianTexture(N, N);

    D3D11_TEXTURE2D_DESC tex_desc = {};
    tex_desc.Width = N;
    tex_desc.Height = N;
    tex_desc.MipLevels = 1;
    tex_desc.ArraySize = 1;
    tex_desc.Format = DXGI_FORMAT_R32G32_FLOAT;
    tex_desc.SampleDesc.Count = 1;
    tex_desc.Usage = D3D11_USAGE_DEFAULT;
    tex_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA init_data = {};
    init_data.pSysMem = noise_data.data();
    init_data.SysMemPitch = sizeof(DirectX::XMFLOAT2) * N;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;

    HRESULT hr = device->CreateTexture2D(&tex_desc, &init_data, texture.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.Format = tex_desc.Format;
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Texture2D.MipLevels = 1;

    hr = device->CreateShaderResourceView(texture.Get(), &srv_desc, noise_texture_.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
}

// JONSWAPスペクトル生成に使用する
// 複素ガウスノイズテクスチャを生成
std::vector<DirectX::XMFLOAT2> WaveGenerator::GenerateGaussianTexture(uint32_t width, uint32_t height)
{
    static std::mt19937 rng(32); // seed固定
    static std::normal_distribution<float> normal(0.0f, 1.0f);

    constexpr float kInvSqrt2 = 0.70710678118f;

    std::vector<DirectX::XMFLOAT2> data(width * height);

    for (auto& v : data)
    {
        v.x = normal(rng) * kInvSqrt2;
        v.y = normal(rng) * kInvSqrt2;
    }

    return data;
}

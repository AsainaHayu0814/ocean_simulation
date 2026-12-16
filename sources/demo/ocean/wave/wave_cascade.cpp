#include "wave_cascade.h"

#include <random>
#include <imgui.h>

#include "engine/core/graphics.h"

#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"

#include "engine/system/utility/d3d11_helper.h"
#include "engine/system/utility/imgui_helper.h"

// FFTサイズに応じた海面シミュレーションリソースを生成
WaveCascade::WaveCascade(
    ID3D11Device* device,
    ID3D11DeviceContext* immediate_context,
    ID3D11ShaderResourceView* noise,
    WaveSettings* settings)
{
    UpdateFFTSize(settings->GetData()->fft_size);

    fft_ = std::make_unique<FastFourierTransform>(device, immediate_context, N_);

    CreateGPUResources(device, noise, settings);
}

WaveCascade::~WaveCascade()
{
}

// FFT解像度変更時にFFTインスタンスを再生成
void WaveCascade::RecreateFFT(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    WaveSettings* settings)
{
    UpdateFFTSize(settings->GetData()->fft_size);

    fft_ = std::make_unique<FastFourierTransform>(device, context, N_);
}

// カスケードが使用するGPUリソースを生成
void WaveCascade::CreateGPUResources(ID3D11Device* device, ID3D11ShaderResourceView* noise, WaveSettings* settings)
{
    gaussian_texture_ = noise;

    CreateSpectrumResources();

    auto spectrums = settings->BuildSpectrum();
    params_buffer_ = CreateSpectrumParameter(device, spectrums);

    CreateResultResources();
    CreateIFFTResources();
}

// 初期スペクトル生成に使用するテクスチャ群を生成
void WaveCascade::CreateSpectrumResources()
{
    init_spectrum_ = fft_->CreateTextureSet(N_);
    spectrum_buffer_ = fft_->CreateTextureSet(N_, DXGI_FORMAT_R32G32B32A32_FLOAT);
    precomputed_data_ = fft_->CreateTextureSet(N_, DXGI_FORMAT_R32G32B32A32_FLOAT);
    debug_buffer_ = fft_->CreateTextureSet(N_, DXGI_FORMAT_R32G32B32A32_FLOAT);
}

// 最終的な変位・法線・フォーム出力テクスチャを生成
void WaveCascade::CreateResultResources()
{
    displacement_ = fft_->CreateTextureSet(N_, DXGI_FORMAT_R32G32B32A32_FLOAT);
    derivatives_ = fft_->CreateTextureSet(N_, DXGI_FORMAT_R32G32B32A32_FLOAT, true);
    turbulence_ = fft_->CreateTextureSet(N_, DXGI_FORMAT_R32G32B32A32_FLOAT, true);
}

// 周波数領域データを格納する
// IFFT用中間テクスチャを生成
void WaveCascade::CreateIFFTResources()
{
    dx_dz_ = fft_->CreateTextureSet(N_);
    dy_dxz_ = fft_->CreateTextureSet(N_);
    dyx_dyz_ = fft_->CreateTextureSet(N_);
    dxx_dzz_ = fft_->CreateTextureSet(N_);
}

// 指定されたパラメータでテクスチャセットを生成
FastFourierTransform::TextureSet WaveCascade::CreateTextureSet(ID3D11Device* device, UINT width, UINT height, DXGI_FORMAT format, D3D11_SUBRESOURCE_DATA* data)
{
    HRESULT hr;

    FastFourierTransform::TextureSet result{};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;

    // --- Texture ---
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;

    hr = device->CreateTexture2D(&desc, data, texture.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // --- UAV ---
    D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc{};
    uav_desc.Format = format;
    uav_desc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
    uav_desc.Texture2D.MipSlice = 0;

    hr = device->CreateUnorderedAccessView(texture.Get(), &uav_desc, &result.uav);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // --- SRV ---
    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
    srv_desc.Format = format;
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Texture2D.MostDetailedMip = 0;
    srv_desc.Texture2D.MipLevels = 1;

    hr = device->CreateShaderResourceView(texture.Get(), &srv_desc, &result.srv);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    return result;
}

// 指定されたスペクトルパラメータでバッファを生成
WaveCascade::BufferSet WaveCascade::CreateSpectrumParameter(
    ID3D11Device* device,
    const std::vector<SpectrumParameters>& spectrums)
{
    HRESULT hr = S_OK;
    BufferSet result;

    D3D11_SUBRESOURCE_DATA initData{};
    initData.pSysMem = spectrums.data();

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(sizeof(SpectrumParameters) * spectrums.size());
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = 0;
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = sizeof(SpectrumParameters);
    hr = device->CreateBuffer(&desc, &initData, result.buffer.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
    srv_desc.Format = DXGI_FORMAT_UNKNOWN;
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    srv_desc.Buffer.FirstElement = 0;
    srv_desc.Buffer.NumElements =
        static_cast<UINT>(spectrums.size());

    hr = device->CreateShaderResourceView(result.buffer.Get(), &srv_desc, result.srv.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    result.element_count = static_cast<UINT>(spectrums.size());

    return result;
}

// FFTサイズおよび段数(log2N)を更新
void WaveCascade::UpdateFFTSize(UINT fft_size)
{
    N_ = fft_size;

    _ASSERT((N_ & (N_ - 1)) == 0);

    log2N_ = static_cast<UINT>(std::log2(N_));
}

// CPU側スペクトル設定をGPUバッファへ反映
void WaveCascade::UpdateSpectrumBuffer(
    ID3D11DeviceContext* immediate_context,
    WaveSettings* settings)
{
    auto spectrums = settings->BuildSpectrum();

    immediate_context->UpdateSubresource(
        params_buffer_.buffer.Get(),
        0, nullptr, spectrums.data(), 0, 0);
}

// スペクトルを再構築
void WaveCascade::RebuildSpectrum(
    ID3D11DeviceContext* immediate_context,
    WaveSettings* settings)
{
    UpdateSpectrumBuffer(immediate_context, settings);
    CalculateInitialSpectrum(settings, settings->GetData()->cascade_index,
                             settings->GetData()->cutoff_low, settings->GetData()->cutoff_high);
}

void WaveCascade::DrawGUI(int cascade_index)
{
    using namespace ImGuiHelper;

    ImGui::PushID(cascade_index);

    constexpr ImVec2 preview_size(128.0f, 128.0f);

    // Spectrum
    ImGui::SeparatorText(L("Spectrum", "スペクトル"));

    ShowTexture(L("Init Spectrum", "初期スペクトル"),
                init_spectrum_.srv.Get(), preview_size);
    ImGui::SameLine();

    ShowTexture(L("Spectrum Buffer", "スペクトルバッファ"),
                spectrum_buffer_.srv.Get(), preview_size);
    ImGui::SameLine();

    ShowTexture(L("Precomputed Data", "事前計算データ"),
                precomputed_data_.srv.Get(), preview_size);

    ShowTexture(L("Debug Buffer", "デバッグバッファ"),
                debug_buffer_.srv.Get(), preview_size);

    ImGui::Spacing();

    // Result
    ImGui::SeparatorText(L("Result", "結果"));

    ShowTexture(L("Displacement", "変位"),
                displacement_.srv.Get(), preview_size);
    ImGui::SameLine();

    ShowTexture(L("Normal", "法線"),
                derivatives_.srv.Get(), preview_size);
    ImGui::SameLine();

    ShowTexture(L("Foam", "泡"),
                turbulence_.srv.Get(), preview_size);

    ImGui::PopID();
}

// JONSWAPスペクトルから初期周波数領域データを生成
// 各カスケードは担当する波数帯域のみ保持する
void WaveCascade::CalculateInitialSpectrum(WaveSettings* settings, int cascade_index, float cutoff_low, float cutoff_high)
{
    auto immediate_context = Graphics::Instance().GetDeviceContext();
    const UINT dispatch_size = GetDispatchSize();

    if (settings->IsSpectrumDirty())
    {
        UpdateSpectrumBuffer(immediate_context, settings);
    }

    // カスケードごとの波数フィルタ設定
    {
        auto* data = settings->GetData();

        data->cascade_index = cascade_index;
        data->cutoff_low = cutoff_low;
        data->cutoff_high = cutoff_high;
        settings->UpdateConstants(immediate_context);
    }
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

    // H0(k) を生成
    sm.Bind("initial_spectrum_cs");

    ID3D11ShaderResourceView* srvs[] = {
        gaussian_texture_.Get(),
        params_buffer_.srv.Get(),
    };
    immediate_context->CSSetShaderResources(0, static_cast<UINT>(std::size(srvs)), srvs);

    ID3D11UnorderedAccessView* uavs[] = {
        init_spectrum_.uav.Get(),
        spectrum_buffer_.uav.Get(),
        precomputed_data_.uav.Get(),
        debug_buffer_.uav.Get(),
    };
    immediate_context->CSSetUnorderedAccessViews(0, static_cast<UINT>(std::size(uavs)), uavs, nullptr);
    immediate_context->Dispatch(dispatch_size, dispatch_size, 1);

    // H0(-k) を生成して共役対称性を構築
    sm.Bind("conjugated_spectrum_cs");
    immediate_context->Dispatch(dispatch_size, dispatch_size, 1);

    D3D11Helper::ReleaseCSSrvs(immediate_context);
    D3D11Helper::ReleaseUavs(immediate_context);

    sm.UnBind(ShaderManager::Type::CS);
}

void WaveCascade::CalculateWavesAtTime(ID3D11DeviceContext* immediate_context, ConstantBuffer<WaveSettingsCB>* settings_cb)
{
    auto& profiler = Graphics::Instance().GetGpuProfiler();

    {
        GPU_EVENT(profiler, "Spectrum");
        DispatchTimeDependentSpectrum(immediate_context);
    }

    {
        GPU_EVENT(profiler, "IFFT");
        ExecuteIFFT(immediate_context, settings_cb);
    }

    {
        GPU_EVENT(profiler, "Merge");
        DispatchTextureMerger(immediate_context);
    }
}

// 現在時刻の周波数スペクトルを生成
void WaveCascade::DispatchTimeDependentSpectrum(ID3D11DeviceContext* immediate_context)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    const UINT dispatch_size = GetDispatchSize();

    // Dx,Dy,Dzおよび各種微分項を周波数領域で生成
    sm.Bind("time_dependent_spectrum_cs");

    ID3D11ShaderResourceView* srvs[] = {
        spectrum_buffer_.srv.Get(),
        precomputed_data_.srv.Get(),
    };
    immediate_context->CSSetShaderResources(0, 2, srvs);

    ID3D11UnorderedAccessView* uavs[] = {
        dx_dz_.uav.Get(),
        dy_dxz_.uav.Get(),
        dyx_dyz_.uav.Get(),
        dxx_dzz_.uav.Get(),
    };
    immediate_context->CSSetUnorderedAccessViews(0, _countof(uavs), uavs, nullptr);

    immediate_context->Dispatch(dispatch_size, dispatch_size, 1);

    D3D11Helper::ReleaseCSSrvs(immediate_context);
    D3D11Helper::ReleaseUavs(immediate_context);

    sm.UnBind(ShaderManager::Type::CS);
}

// Dx,Dy,Dzおよび微分項を
// 周波数領域から空間領域へ変換
void WaveCascade::ExecuteIFFT(
    ID3D11DeviceContext* immediate_context,
    ConstantBuffer<WaveSettingsCB>* settings_cb)
{
    fft_->IFFT2D(immediate_context, settings_cb, dx_dz_);
    fft_->IFFT2D(immediate_context, settings_cb, dy_dxz_);
    fft_->IFFT2D(immediate_context, settings_cb, dyx_dyz_);
    fft_->IFFT2D(immediate_context, settings_cb, dxx_dzz_);
}

// IFFT結果を統合して
// 変位・法線・フォームテクスチャを生成
void WaveCascade::DispatchTextureMerger(ID3D11DeviceContext* immediate_context)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();
    const UINT dispatch_size = GetDispatchSize();

    sm.Bind("texture_merger_cs");

    ID3D11ShaderResourceView* srvs[] = {
        dx_dz_.srv.Get(),
        dy_dxz_.srv.Get(),
        dyx_dyz_.srv.Get(),
        dxx_dzz_.srv.Get(),
    };
    immediate_context->CSSetShaderResources(0, 4, srvs);

    ID3D11UnorderedAccessView* uavs[] = {
        displacement_.uav.Get(),
        derivatives_.uav.Get(),
        turbulence_.uav.Get(),
    };
    immediate_context->CSSetUnorderedAccessViews(0, 3, uavs, nullptr);

    immediate_context->Dispatch(dispatch_size, dispatch_size, 1);

    D3D11Helper::ReleaseCSSrvs(immediate_context);
    D3D11Helper::ReleaseUavs(immediate_context);

    sm.UnBind(ShaderManager::Type::CS);
}

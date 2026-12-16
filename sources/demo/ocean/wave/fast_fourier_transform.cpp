#include "fast_fourier_transform.h"

#include <random>

#include "engine/core/graphics.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/system/utility/d3d11_helper.h"

FastFourierTransform::FastFourierTransform(ID3D11Device* device, ID3D11DeviceContext* immediate_context, int size)
{
    device_ = device;

    // FFTの入力サイズと、処理段数（log2(N)）を保持する。
    // FFTは各段階でデータを2分割して処理するため、サイズNに対してlog2(N)段階の計算が必要になる。
    N_ = size;
    log2N_ = static_cast<UINT>(std::log2(size));

    // FFT各段階で使用するバタフライ演算の係数をGPUテクスチャに事前計算する。
    // 毎回のFFT実行時に係数を計算する必要をなくし、後続のCompute Shaderから参照できるようにする。
    CreateButterflyTexture(immediate_context, N_, log2N_);

    // FFTの中間結果を保持するためのPing-Pongバッファを生成する。
    // 入力テクスチャと交互に読み書きすることで、各段階の計算結果を次の段階へ渡す。
    buffer_ = CreateTextureSet(size);
}

FastFourierTransform::~FastFourierTransform() {}

void FastFourierTransform::IFFT2D(ID3D11DeviceContext* immediate_context, ConstantBuffer<WaveSettingsCB>* settings_cb,
                                  const TextureSet& input, bool output_to_input)
{
    auto* data = settings_cb->GetData();

    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

    // 8x8スレッドグループでテクスチャ全体を処理する。
    // FFTの入力サイズが8の倍数であることを前提としている。
    const UINT groups_x = N_ / 8;
    const UINT groups_y = N_ / 8;

    // 各FFT段階の出力先を切り替えるためのフラグ。
    // true / falseを交互に切り替え、inputとbuffer_を読み書き先として使い分ける。
    bool ping_pong = false;

    // ------------------------------------------------------------
    // Horizontal FFT
    // ------------------------------------------------------------

    // 水平方向のIFFTを実行するCompute Shaderを設定する。
    sm.Bind("fft_horizontal_cs");

    // バタフライ演算係数を参照するためのテクスチャをバインドする。
    immediate_context->CSSetShaderResources(0, 1, precompute_buffer_.srv.GetAddressOf());

    // 入力テクスチャと中間バッファをUAVとしてバインドする。
    // 各FFT段階で読み込み元と書き込み先を交互に切り替える。
    ID3D11UnorderedAccessView* horizontal_uavs[] = {
        input.uav.Get(),  // buffer0
        buffer_.uav.Get() // buffer1
    };

    immediate_context->CSSetUnorderedAccessViews(0, 2, horizontal_uavs, nullptr);

    // FFTを段階的に実行する。
    // fft_stageによって現在のバタフライ演算段階を指定し、
    // ping_pongによって読み込み元と書き込み先を切り替える。
    for (UINT i = 0; i < log2N_; ++i)
    {
        ping_pong = !ping_pong;

        data->fft_stage = i;
        data->ping_pong = ping_pong;

        // 現在のFFT段階とバッファ切り替え情報をGPUへ送る。
        settings_cb->UpdateBuffer(immediate_context, OCEAN_WAVE_CB_SLOT);

        // テクスチャ全体に対して水平方向のFFTを実行する。
        immediate_context->Dispatch(groups_x, groups_y, 1);
    }

    // 水平方向の処理で使用したSRV・UAVを解除する。
    // 後続処理で同じリソースを別の用途でバインドできるようにする。
    D3D11Helper::ReleaseCSSrvs(immediate_context);
    D3D11Helper::ReleaseUavs(immediate_context);

    // ------------------------------------------------------------
    // Vertical FFT
    // ------------------------------------------------------------

    // 水平方向のFFT結果に対して、垂直方向のIFFTを実行する。
    // 2次元IFFTは水平方向と垂直方向の1次元IFFTに分解して処理できる。
    sm.Bind("fft_vertical_cs");

    // 垂直方向のバタフライ演算係数を参照するため、係数テクスチャを再バインドする。
    immediate_context->CSSetShaderResources(0, 1, precompute_buffer_.srv.GetAddressOf());

    // 水平方向と同じ2つのテクスチャを中間バッファとして使用する。
    ID3D11UnorderedAccessView* vertical_uavs[] = {input.uav.Get(), buffer_.uav.Get()};

    immediate_context->CSSetUnorderedAccessViews(0, 2, vertical_uavs, nullptr);

    // 水平方向と同様に、log2(N)段階のFFTを実行する。
    // 水平方向の処理が完了した時点のping_pong状態を引き継ぎ、
    // 入力テクスチャと中間バッファを交互に使用する。
    for (UINT i = 0; i < log2N_; ++i)
    {
        ping_pong = !ping_pong;

        data->fft_stage = i;
        data->ping_pong = ping_pong;

        settings_cb->UpdateBuffer(immediate_context, OCEAN_WAVE_CB_SLOT);

        immediate_context->Dispatch(groups_x, groups_y, 1);
    }

    // 垂直方向の処理で使用したSRV・UAVを解除する。
    D3D11Helper::ReleaseCSSrvs(immediate_context);
    D3D11Helper::ReleaseUavs(immediate_context);

    // ------------------------------------------------------------
    // Output
    // ------------------------------------------------------------

    // 最終結果がどちらのテクスチャに格納されているかは、ping_pongの状態で決まる。
    // output_to_inputがtrueの場合はinputを出力先とし、
    // falseの場合はbuffer_を出力先とする。
    // 最終結果が指定された出力先に存在しない場合のみ、リソースをコピーする。
    if (ping_pong && output_to_input)
    {
        immediate_context->CopyResource(input.texture.Get(), buffer_.texture.Get());
    }
    else if (!ping_pong && !output_to_input)
    {
        immediate_context->CopyResource(buffer_.texture.Get(), input.texture.Get());
    }

    // このFFT処理で使用したCompute Shaderを解除する。
    sm.UnBind(ShaderManager::Type::CS);
}

FastFourierTransform::TextureSet FastFourierTransform::CreateTextureSet(UINT width, UINT height, DXGI_FORMAT format,
                                                                        bool use_mips, D3D11_SUBRESOURCE_DATA* data)
{
    HRESULT hr;
    TextureSet result{};

    // ------------------------------------------------------------
    // Texture
    // ------------------------------------------------------------

    // FFTの入力・中間結果を格納する2Dテクスチャを生成する。
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = use_mips ? 0 : 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;

    // Shader Resourceとして読み込み、Unordered AccessとしてCompute Shaderから書き込めるようにする。
    // ミップマップを使用する場合は、後からGenerateMipsで生成できるようRender Targetも有効にする。
    desc.BindFlags =
        D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS | (use_mips ? D3D11_BIND_RENDER_TARGET : 0);
    desc.CPUAccessFlags = 0;
    desc.MiscFlags = use_mips ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;

    hr = device_->CreateTexture2D(&desc, data, result.texture.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // ------------------------------------------------------------
    // UAV
    // ------------------------------------------------------------

    // Compute Shaderからテクスチャへ書き込むためのUAVを生成する。
    D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc{};
    uav_desc.Format = format;
    uav_desc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
    uav_desc.Texture2D.MipSlice = 0;

    hr = device_->CreateUnorderedAccessView(result.texture.Get(), &uav_desc, &result.uav);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // ------------------------------------------------------------
    // SRV
    // ------------------------------------------------------------

    // Shaderからテクスチャを読み込むためのSRVを生成する。
    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
    srv_desc.Format = format;
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Texture2D.MostDetailedMip = 0;
    srv_desc.Texture2D.MipLevels = use_mips ? -1 : 1;

    hr = device_->CreateShaderResourceView(result.texture.Get(), &srv_desc, &result.srv);
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // Graphics Debuggerなどでリソースの用途を識別しやすくするため、デバッグ名を設定する。
    D3D11Helper::SetDebugName(result.texture.Get(), "FFT.TEX");
    D3D11Helper::SetDebugName(result.srv.Get(), "FFT.SRV");
    D3D11Helper::SetDebugName(result.uav.Get(), "FFT.UAV");

    return result;
}

FastFourierTransform::TextureSet FastFourierTransform::CreateTextureSet(UINT size, DXGI_FORMAT format, bool use_mips,
                                                                        D3D11_SUBRESOURCE_DATA* data)
{
    // 正方形テクスチャを生成する場合の簡易インターフェース。
    return CreateTextureSet(size, size, format, use_mips, data);
}

void FastFourierTransform::CreateButterflyTexture(ID3D11DeviceContext* immediate_context, int N, UINT log2N)
{
    // FFT各段階で使用するバタフライ演算係数を格納するテクスチャを生成する。
    // 横方向にFFTの段階数、縦方向に入力データのインデックスを保持する。
    precompute_buffer_ = CreateTextureSet(log2N, N, DXGI_FORMAT_R32G32B32A32_FLOAT, false);

    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

    // バタフライ演算に必要なTwiddle Factorなどの係数を事前計算するCompute Shaderを設定する。
    sm.Bind("precompute_twiddle_factor_cs");

    // 計算結果を格納するテクスチャをUAVとしてバインドする。
    immediate_context->CSSetUnorderedAccessViews(0, 1, precompute_buffer_.uav.GetAddressOf(), nullptr);

    // FFTの各段階と、各段階で処理するインデックスに対応するスレッドを起動する。
    immediate_context->Dispatch(log2N, (N / 2 / 8), 1);

    // 事前計算が完了したため、UAVを解除する。
    D3D11Helper::ReleaseUavs(immediate_context);

    sm.UnBind(ShaderManager::Type::CS);
}
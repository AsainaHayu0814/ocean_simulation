#ifndef WAVE_CASCADE_H_
#define WAVE_CASCADE_H_

#include <d3d11.h>
#include <memory>
#include <vector>
#include <DirectXMath.h>

#include "wave_settings.h"
#include "fast_fourier_transform.h"

#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/buffer/depth_buffer.h"
#include "engine/math/transform.h"

class WaveCascade
{
public:
    WaveCascade() = default;
    ~WaveCascade();

    WaveCascade(
        ID3D11Device* device,
        ID3D11DeviceContext* immediate_context,
        ID3D11ShaderResourceView* noise,
        WaveSettings* settings);

    void RecreateFFT(ID3D11Device* device, ID3D11DeviceContext* context, WaveSettings* settings);

    void CreateGPUResources(
        ID3D11Device* device,
        ID3D11ShaderResourceView* noise,
        WaveSettings* settings);

    void CreateSpectrumResources();
    void CreateResultResources();
    void CreateIFFTResources();

    struct BufferSet
    {
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;

        UINT element_count = 0;
    };

    WaveCascade::BufferSet CreateSpectrumParameter(ID3D11Device* device, const std::vector<SpectrumParameters>& spectrums);

    void UpdateFFTSize(UINT fft_size);
    void UpdateSpectrumBuffer(ID3D11DeviceContext* immediate_context, WaveSettings* settings);

    void RebuildSpectrum(ID3D11DeviceContext* immediate_context, WaveSettings* settings);

    void CalculateInitialSpectrum(WaveSettings* settings, int cascade_index, float cutoff_low, float cutoff_high);
    void CalculateWavesAtTime(ID3D11DeviceContext* immediate_context, ConstantBuffer<WaveSettingsCB>* settings_cb);

    void DispatchTimeDependentSpectrum(ID3D11DeviceContext* immediate_context);
    void ExecuteIFFT(ID3D11DeviceContext* immediate_context, ConstantBuffer<WaveSettingsCB>* settings_cb);
    void DispatchTextureMerger(ID3D11DeviceContext* immediate_context);

    void DrawGUI(int cascade_index);

public:
    const FastFourierTransform::TextureSet& GetDisplacementTextureSet() const
    {
        return displacement_;
    }

    const FastFourierTransform::TextureSet& GetDerivativesTextureSet() const
    {
        return derivatives_;
    }

    const FastFourierTransform::TextureSet& GetTurbulenceTextureSet() const
    {
        return turbulence_;
    }

private:
    static constexpr UINT THREAD_GROUP_SIZE = 8;
    UINT GetDispatchSize() const
    {
        _ASSERT(N_ % THREAD_GROUP_SIZE == 0);

        return N_ / THREAD_GROUP_SIZE;
    }

    FastFourierTransform::TextureSet CreateTextureSet(ID3D11Device* device,
                                                      UINT width,
                                                      UINT height,
                                                      DXGI_FORMAT format,
                                                      D3D11_SUBRESOURCE_DATA* data = nullptr);

private:
    UINT N_;
    UINT log2N_;

    std::unique_ptr<FastFourierTransform> fft_;

    FastFourierTransform::TextureSet dx_dz_;   // Dx Dz
    FastFourierTransform::TextureSet dy_dxz_;  // Dy Dxz
    FastFourierTransform::TextureSet dyx_dyz_; // Dyx Dyz
    FastFourierTransform::TextureSet dxx_dzz_; // Dxx Dzz

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> gaussian_texture_;

    FastFourierTransform::TextureSet init_spectrum_;
    FastFourierTransform::TextureSet spectrum_buffer_;
    FastFourierTransform::TextureSet precomputed_data_;
    FastFourierTransform::TextureSet debug_buffer_;

    FastFourierTransform::TextureSet displacement_;
    FastFourierTransform::TextureSet derivatives_;
    FastFourierTransform::TextureSet turbulence_;

    BufferSet params_buffer_;
};

#endif // WAVE_CASCADE_H_

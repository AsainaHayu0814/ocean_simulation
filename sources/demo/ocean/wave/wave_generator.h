#ifndef WAVE_GENERATOR_H_
#define WAVE_GENERATOR_H_

#include <array>
#include <memory>
#include <vector>

#include "wave_cascade.h"
#include "wave_settings.h"
#include "demo/ocean/query/water_query_handle.h"

#include "engine/resource/buffer/depth_buffer.h"
#include "engine/math/transform.h"
#include "engine/system/utility/d3d11_helper.h"

class WaveGenerator
{
private:
    static constexpr int kCascadeCount = 3;
    static constexpr UINT kMaxQuery = 256;

public:
    WaveGenerator() = default;
    WaveGenerator(ID3D11Device* device, ID3D11DeviceContext* immediate_context, WaveSettings* settings);

    ~WaveGenerator();

public:
    void SimulateWaves(ID3D11DeviceContext* immediate_context, WaveSettings* settings);
    void CheckRebuild(WaveSettings* settings);

    void DrawGUI();

public:
    WaveCascade* GetCascade(int index)
    {
        return cascades_[index].get();
    }

    template <class F>
    std::array<ID3D11ShaderResourceView*, kCascadeCount>
    CollectSRVs(F&& func) const
    {
        std::array<ID3D11ShaderResourceView*, kCascadeCount> result{};

        for (size_t i = 0; i < kCascadeCount; ++i)
        {
            result[i] = func(*cascades_[i]);
        }

        return result;
    }

    std::array<ID3D11ShaderResourceView*, kCascadeCount> GetDisplacementSRVs() const;
    std::array<ID3D11ShaderResourceView*, kCascadeCount> GetDerivativeSRVs() const;
    std::array<ID3D11ShaderResourceView*, kCascadeCount> GetTurbulenceSRVs() const;

public:
    DirectX::XMFLOAT3 GetWaterDisplacement(const DirectX::XMFLOAT3& position, WaveSettings* settings);
    float GetWaterHeight(const DirectX::XMFLOAT3& position, WaveSettings* settings);

private:
    void Initialize(WaveSettings* settings);
    void UpdateCascades(ID3D11DeviceContext* immediate_context, WaveSettings* settings);

    void RefreshWaveData(ID3D11DeviceContext* immediate_context, WaveSettings* settings);
    void RebuildAll(WaveSettings* settings);
    void RebuildSpectrum(WaveSettings* settings);

    void CreateReadbackTexture(ID3D11Device* device, uint32_t size);
    void ReadbackWaterData(ID3D11DeviceContext* immediate_context, WaveSettings* settings);
    void CreateNoiseTexture(ID3D11Device* device, WaveSettings* settings);

    std::vector<DirectX::XMFLOAT2> GenerateGaussianTexture(uint32_t width, uint32_t height);

private:
    std::unique_ptr<WaveCascade> cascades_[kCascadeCount];

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> noise_texture_;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> readback_texture_;
    std::vector<DirectX::XMFLOAT4> displacement_data_;

    std::vector<int> fft_options_;
    int current_fft_ = 0;
};

#endif // WAVE_GENERATOR_H_

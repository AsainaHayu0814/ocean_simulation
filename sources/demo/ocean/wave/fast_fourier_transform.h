#ifndef FAST_FOURIER_TRANSFORM_H_
#define FAST_FOURIER_TRANSFORM_H_

#include <d3d11.h>
#include <memory>
#include <vector>
#include <DirectXMath.h>

#include "wave_settings.h"
#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/buffer/depth_buffer.h"
#include "engine/math/transform.h"

// 2次元逆高速フーリエ変換（IFFT）をGPU上で実行するクラス。
// 水平方向と垂直方向に分けてFFTを実行し、周波数領域のデータを空間領域の波形データへ変換する。
class FastFourierTransform
{
  public:
    FastFourierTransform() = default;
    ~FastFourierTransform();

    // FFTの処理サイズに応じたバッファと、バタフライ演算係数を初期化する。
    // size: FFTの入力テクスチャの幅・高さ（N x N）
    FastFourierTransform(ID3D11Device* device, ID3D11DeviceContext* immediate_context, int size);

    // FFT処理で使用するテクスチャと、そのアクセス用Viewをまとめた構造体。
    // texture: 実際のテクスチャリソース
    // uav: Compute Shaderからの書き込みに使用するView
    // srv: Shaderからの読み込みに使用するView
    struct TextureSet
    {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    };

    // 指定した幅・高さ・フォーマットでテクスチャとSRV/UAVを生成する。
    // FFTの入力データや中間結果、事前計算した係数の格納先として使用する。
    // use_mips: ミップマップを生成・参照できる設定にするかどうか
    // data: 初期データ（不要な場合はnullptr）
    TextureSet CreateTextureSet(UINT width, UINT height, DXGI_FORMAT format = DXGI_FORMAT_R32G32_FLOAT,
                                bool use_mips = false, D3D11_SUBRESOURCE_DATA* data = nullptr);

    // 幅と高さが同じ正方形テクスチャを生成するためのオーバーロード。
    TextureSet CreateTextureSet(UINT size, DXGI_FORMAT format = DXGI_FORMAT_R32G32_FLOAT, 
        bool use_mips = false, D3D11_SUBRESOURCE_DATA* data = nullptr);

    // FFT各段階で使用するバタフライ演算係数（Twiddle Factorなど）を事前計算する。
    // 生成した係数テクスチャは、水平・垂直方向のFFT処理から共通して参照する。
    void CreateButterflyTexture(ID3D11DeviceContext* immediate_context, int N, UINT log2N);

    // 2次元逆FFTをGPU上で実行する。
    // 水平方向と垂直方向にそれぞれ1次元IFFTを適用し、最終的な空間領域の波形データを生成する。
    // input: 逆FFTの入力データを格納したテクスチャ
    // output_to_input: trueならinput、falseなら内部バッファを最終出力先にする
    void IFFT2D(ID3D11DeviceContext* immediate_context, ConstantBuffer<WaveSettingsCB>* settings_cb,
                const TextureSet& input, bool output_to_input = false);

  private:
    // Direct3D 11のデバイス。FFTで使用するテクスチャやViewの生成に使用する。
    Microsoft::WRL::ComPtr<ID3D11Device> device_;

    // FFTの入力サイズと処理段数。
    // N_: 1辺のテクセル数
    // log2N_: FFTの各方向におけるバタフライ演算の段数
    int N_;
    int log2N_;

    // 初期スペクトルを格納するテクスチャ。
    // 周波数領域の波形データを保持するために使用する。
    TextureSet init_spectrum_;

    // バタフライ演算係数を格納するテクスチャ。
    // FFT各段階で必要な係数を事前計算して保持する。
    TextureSet precompute_buffer_;

    // FFTの中間結果を格納する作業用テクスチャ。
    // 入力テクスチャと交互に読み書きするPing-Pongバッファとして使用する。
    TextureSet buffer_;
};

#endif // FAST_FOURIER_TRANSFORM_H_
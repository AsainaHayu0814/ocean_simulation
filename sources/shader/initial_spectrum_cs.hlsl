#include "spectrum_functions.hlsli"

#include "ocean_common.hlsli"
#include "utility.hlsli"

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    // 波数 : 波の細かさと方向を決定する 
    // k = (kx, kz) = (nx * delta_k, nz * delta_k)
    
    // delta_k：波数の間隔
    // カスケードごとに異なる長さスケールを使用して、波数の間隔を計算
    float delta_k = 2 * PI / length_scale[cascade_index];

    // FFTの中心を原点とする座標系に変換
    // nx : x方向の波数
    // nz : z方向の波数
    int nx = id.x - fft_size / 2;
    int nz = id.y - fft_size / 2;

    // 波数ベクトル    
    // k = (kx, kz) = (nx * delta_k, nz * delta_k)
    // k_len : 波数ベクトルの大きさ
    float2 k = float2(nx, nz) * delta_k;
    float k_len = length(k);

    // カスケード帯域判定 ---------------------------------------------
    // 現在の波数がカスケードの帯域内にある場合のみ、初期スペクトルを生成する
    // そうすることで、カスケードごとに異なる波数帯域のスペクトルを生成できる
    // もしすべての波数で初期スペクトルを生成すると、
    // カスケード間でスペクトルが重複してしまい、 波の見た目が不自然になる
    // ---------------------------------------------------------------
    if (k_len <= cutoff_high && k_len > cutoff_low)
    {
        // 波向き
        float k_angle = atan2(k.y, k.x);

        // 角周波数
        float omega = Frequency(k_len, GRAVITY, sea_depth);

        // 波数データ保存
        wave_data[id.xy] = float4(k.x, k.y, 1 / k_len, omega);

        // 周波数微分
        float d_omegadk = FrequencyDerivative(k_len, GRAVITY, sea_depth);

        // スペクトルの計算 ----------------------------------------------
        // JONSWAP           : 波の特徴を数値化する関数
        // DirectionSpectrum : 波の方向分布を数値化する関数
        // ShortWavesFade    : 高周波数の波を減衰させる関数
        // --------------------------------------------------------------
        
        // ローカル波スペクトル        
        float spectrum =
            JONSWAP(omega, GRAVITY, sea_depth, spectrums[0]) *
            DirectionSpectrum(k_angle, omega, spectrums[0]) *
            ShortWavesFade(k_len, spectrums[0]);

        // うねりスペクトル加算
        // 遠くから伝わってくるうねり波
        if (spectrums[1].scale > 0)
        {
            spectrum +=
                JONSWAP(omega, GRAVITY, sea_depth, spectrums[1]) *
                DirectionSpectrum(k_angle, omega, spectrums[1]) *
                ShortWavesFade(k_len, spectrums[1]);
        }

        // 初期フーリエ係数生成 ----------------------------------------------
        // h0(k) = sqrt(S(k) * dω/dk) * (ξ1 + iξ2)
        // ξ1, ξ2    : 標準正規分布に従う乱数
        // S(k)      : 波のスペクトル
        // dω/dk     : 波の角周波数の波数微分
        // delta_k^2 : 二次元の波数の間隔
        // --------------------------------------------------------------------
        float fft_compensation = fft_size * fft_size;

        h0k_tex[id.xy] = noise_tex[id.xy].xy * sqrt(2.0 * spectrum
            * abs(d_omegadk) / k_len * delta_k * delta_k) * fft_compensation;
    }
    else
    {
        // 帯域外
        h0k_tex[id.xy] = 0;
        wave_data[id.xy] = float4(k.x, k.y, 1, 0);
    }
}

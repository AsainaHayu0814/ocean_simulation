#ifndef __SPECTRUM_FUNCTIONS_HLSLI__
#define __SPECTRUM_FUNCTIONS_HLSLI__

Texture2D<float2> noise_tex : register(t0);

RWTexture2D<float2> h0k_tex : register(u0);
RWTexture2D<float4> h0_tex : register(u1);

// wave_vector.x, wave_vector.z, 1.0f / k_len, omega
RWTexture2D<float4> wave_data : register(u2);
RWTexture2D<float4> debug_buffer : register(u3);

struct SpectrumParameters
{
    float scale;
    float angle;
    float spread_blend;
    float swell;
    float alpha;
    float peak_omega;
    float gamma;
    float short_waves_fade;
};

StructuredBuffer<SpectrumParameters> spectrums : register(t1);

// 波数 k から波の角周波数 ω を計算する
// k: 波数ベクトルの大きさ（波の細かさ）
// g: 重力加速度
// depth: 水深
float Frequency(float k, float g, float depth)
{
    // 分散関係式 ω = √(gk tanh(kh)) を計算
    // k * depth は波数と水深の積で、水深による波の伝播特性を表す
    // tanhの入力を20以下に制限し、値が大きい場合に1へ収束する性質を利用する
    return sqrt(g * k * tanh(min(k * depth, 20)));
}

// 波の角周波数 ω が波数 k の変化によってどれくらい変化するかを計算する
// dω/dk は群速度に相当し、波のエネルギーが伝わる速度を表す
// k: 波数ベクトルの大きさ
// g: 重力加速度
// depth: 水深
float FrequencyDerivative(float k, float g, float depth)
{
    // tanh(kh)を計算
    // 水深による波の伝播特性を表す
    // 入力を20以下に制限し、値が大きい場合に1へ収束する性質を利用する
    float th = tanh(min(k * depth, 20));

    // cosh(kh)を計算
    // 後の微分計算で使用する
    float ch = cosh(k * depth);

    // 分散関係式 ω = √(gk tanh(kh)) を波数 k で微分した結果
    // g/2ω * (hk / cosh^2(kh) + tanh(kh))
    // Frequency()で計算した角周波数で割ることで、微分式の分母を求める
    // cosh^2(kh)で割ることで、水深による周波数変化の影響を補正する
    return g * (depth * k / ch / ch + th) / Frequency(k, g, depth) / 2;
}

// 波の進行方向への集中度を表すパラメータsに基づいて、正規化係数を計算する
float NormalisationFactor(float s)
{
    // sの値に応じて、正規化係数を計算するための多項式を使用
    float s2 = s * s; // sの二乗
    float s3 = s2 * s; // sの三乗
    float s4 = s3 * s; // sの四乗
    
    // 方向分布のすべての角度を積分する代わりに、
    // 多項式を使用して正規化係数を計算することで、計算コストを削減
    if (s < 5) // sが5未満の場合、正規化係数を計算するための多項式を使用
    {
        return
        -0.000564 * s4 // sの四乗の係数
        + 0.00776 * s3 // sの三乗の係数
        - 0.044 * s2 // sの二乗の係数
        + 0.192 * s // sの一次の係数
        + 0.163; // 定数項
    }
    else // sが5以上の場合、正規化係数を計算するための別の多項式を使用
    {
        return
        -4.80e-08 * s4 // sの四乗の係数
        + 1.07e-05 * s3 // sの三乗の係数
        - 9.53e-04 * s2 // sの二乗の係数
        + 5.90e-02 * s // sの一次の係数
        + 3.93e-01; // 定数項
    }
}

// 方向分布の集中度を表すパラメータβを計算する
float DonelanBannerBeta(float x)
{
    // xが0.95未満の場合、βは2.61 * |x|^1.3で計算される
    if (x < 0.95)
        return 2.61 * pow(abs(x), 1.3);
    
    // xが0.95以上1.6未満の場合、βは2.28 * |x|^-1.3で計算される
    if (x < 1.6)
        return 2.28 * pow(abs(x), -1.3);
    
    // xが1.6以上の場合、βは-0.4 + 0.8393 * exp(-0.567 * log(x^2))で計算される
    float p = -0.4 + 0.8393 * exp(-0.567 * log(x * x));
    
    // pow(10, p)を返すことで、βの値を10のp乗に変換する
    return pow(10, p);
}

// Donelan & Bannerの方向スペクトルを計算するための関数
// theta: 波の進行方向の角度
// omega: 波の角周波数
// peak_omega: ピーク周波数
float DonelanBanner(float theta, float omega, float peak_omega)
{
    // 方向分布の集中度を決める値を計算
    // omega / peak_omega : ピーク周波数に対する現在の波の周波数の比率        
    float beta = DonelanBannerBeta(omega / peak_omega);
    
    // cosh関数を使用して、波の進行方向が0度のときに最大値を持つようにする
    // sech = 1 / cosh(beta * theta) : 波の進行方向が0度から離れるにつれて、方向スペクトルの値が減衰する
    float sech = 1 / cosh(beta * theta);
    
    // 方向スペクトルの値を計算
    return beta / 2 / tanh(beta * 3.1416) * sech * sech;
}

// 波の進行方向への集中度を計算するための関数
// theta: 波の進行方向の角度
// s: 波の進行方向への集中度を表すパラメータ
float Cosine2s(float theta, float s)
{
    // 半分の角度(0.5 * theta)にすることで、波の逆方向を区別し、波の進行方向が0度のときに最大値を持つようにする
    // 2s乗することで、波の進行方向への集中度を調整する   
    return NormalisationFactor(s) * pow(abs(cos(0.5 * theta)), 2 * s);
}

float SpreadPower(float omega, float peak_omega)
{
    // 現在の波の周波数がピークの周波数より大きいかを判定
    if (omega > peak_omega)
    {
        // 現在の波の周波数のほうが大きいとき、方向分布の集中が小さくなる。
        return 9.77 * pow(abs(omega / peak_omega), -2.5);
    }
    else
    {
        // 現在の波の周波数のほうが小さいとき、方向分布の集中が大きくなる。
        return 6.97 * pow(abs(omega / peak_omega), 5);
    }
}

// 波がどの方向に進むかを決めるための方向スペクトルを計算
// theta: 波の進行方向の角度
// omega: 波の角周波数
// pars: スペクトルのパラメータを格納した構造体
float DirectionSpectrum(float theta, float omega, SpectrumParameters pars)
{
#if 1 // 基本の方向分布と風向き・うねりを考慮した方向分布を線形補間して使用する場合
    // 波が進む方向への集中度を計算
    // SpreadPower関数は、波の角周波数とピーク周波数に基づいて、波の進行方向への集中度を計算する。
    // tanh関数を使用して、波の角周波数がピーク周波数よりも大きい場合に、集中度を減衰させる。
    float s = SpreadPower(omega, pars.peak_omega)
        // うねりによる集中度の追加を最大16倍に、周波数とピーク周波数の比率を最大20まで制限
        + 16 * tanh(min(omega / pars.peak_omega, 20))
        * pars.swell * pars.swell; // swellの影響を加えることで、うねりの強さに応じて集中度を調整する。
    
    // 二種類の方向スペクトル(基本の方向分布、風向き・うねりを考慮した方向分布)を線形補間して、最終的な方向スペクトルを計算
    // 基本の方向分布： 2 / 3.1415 * cos(theta) * cos(theta)
    // 風向き・うねりを考慮した方向分布： Cosine2s(theta - pars.angle, s)
    return lerp(2 / 3.1415 * cos(theta) * cos(theta), Cosine2s(theta - pars.angle, s), pars.spread_blend);
    
#else // Donelan & Bannerの方向スペクトルを使用する場合
    return DonelanBanner(theta - pars.angle, omega, pars.peak_omega);
#endif
}

// TMA補正を計算
// omega: 波の角周波数
// g: 重力加速度
// depth: 水深
float TMACorrection(float omega, float g, float depth)
{
    // x = ω√(depth / g)
    // (xは水深と重力加速度に基づく無次元パラメータで、波の伝播特性を表す)
    // 本来、ωの単位はラジアン毎秒(rad/s)だが、
    // ここではradを無次元化として扱うため1/sとなり、単位を持たなくなる
    float omega_h = omega * sqrt(depth / g);
    // ω√(depth / g)が1以下の場合の補正
    if (omega_h <= 1)
    {
        // 1/2*(x^2)の式を返すことで、ωが小さい場合の補正値を小さくする               
        return 0.5 * omega_h * omega_h;
    }
    // ω√(depth / g)が1より大きく2未満の場合の補正
    if (omega_h < 2)
    {
        // 1 - 1/2*(2-x)^2の式を返すことで、ωが大きい場合の補正値を大きくする
        return 1.0 - 0.5 * (2.0 - omega_h) * (2.0 - omega_h);
    }
    // ω√(depth / g)が2以上の場合の補正しない
    return 1;
}

float JONSWAP(float omega, float g, float depth, SpectrumParameters pars)
{
    float sigma;
    if (omega <= pars.peak_omega)
    {
        // ピーク周波数よりも低い周波数の波のスペクトル値を増幅させるために、σを0.07に設定
        sigma = 0.07;
    }
    else
    {
        // ピーク周波数よりも高い周波数の波のスペクトル値を減衰させるために、σを0.09に設定 
        sigma = 0.09;
    }

    // r = exp(-(ω - ωp)^2 / (2σ^2 * ωp^2))
    // 周波数の差が大きくなると差の二乗が大きくなり、指数部分がより大きなマイナスになる
    float frequency_diff = omega - pars.peak_omega; // 現在の周波数とピーク周波数の差(ω - ωp)
    float r = exp(-(frequency_diff * frequency_diff)
        / (2.0 * sigma * sigma * pars.peak_omega * pars.peak_omega));

    // 角周波数ωの逆数を計算
    float one_over_omega = 1 / omega;
    // ピーク周波数ωpと現在の周波数ωの比を計算
    float peak_omega_over_omega = pars.peak_omega / omega;
    return pars.scale * TMACorrection(omega, g, depth) * pars.alpha * g * g
        // 周波数が大きくなるほどスペクトルの値が小さくなるように、ωの5乗の逆数を掛ける
        * pow(one_over_omega, 5)
        // ピーク周波数よりも高い周波数の波のスペクトル値を減衰させるために、exp(-1.25 * (ωp / ω)^4)を掛ける
        * exp(-1.25 * pow(peak_omega_over_omega, 4))
        // ピーク周波数に近い波のスペクトル値を増幅させるために、γ^rを掛ける
        * pow(abs(pars.gamma), r);
}

float ShortWavesFade(float k_length, SpectrumParameters pars)
{
    return exp(-pars.short_waves_fade * pars.short_waves_fade * k_length * k_length);
}

#endif // __SPECTRUM_FUNCTIONS_HLSLI__

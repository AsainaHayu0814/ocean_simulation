#ifndef __PERLIN_WORLEY_NOISE_HLSLI__
#define __PERLIN_WORLEY_NOISE_HLSLI__

/**
ボリューム雲の形状を表現するための、タイル状に繰り返し可能な3次元Perlin-Worleyノイズの実装。
Guerrilla GamesのAndrew Schneider氏による「Real-Time Volumetric Cloudscapes」の章を参考にしている。
最初の列は、低周波のWorley FBMを使ってPerlinノイズの値を再マッピングして生成したPerlin-Worleyノイズを示している。
続く3つの列は、周波数を段階的に高くしたWorley FBMを示しており、雲の形状を表現するために使用する。
最後の列には、これらのノイズを使って生成した雲の形状を示している。
*/

// 疑似乱数の生成に使用する定数
#define UI0 1597334673U
#define UI1 3812015801U
#define UI2 uint2(UI0, UI1)
#define UI3 uint3(UI0, UI1, 2798796415U)
#define UIF (1.0 / float(0xffffffffU))

// 3次元座標から疑似乱数ベクトルを生成する
// p : 疑似乱数の生成に使用する3次元座標
float3 Hash33(float3 p)
{
    uint3 q = uint3(int3(p)) * UI3;
    q = (q.x ^ q.y ^ q.z) * UI3;
    return -1.0 + 2.0 * float3(q) * UIF;
}

// 値をある範囲から別の範囲へ線形に変換する
// x : 変換する値
// a, b : 変換元の範囲
// c, d : 変換先の範囲
float Remap(float x, float a, float b, float c, float d)
{
    return (((x - a) / (b - a)) * (d - c)) + c;
}

// 周囲の格子点に設定された勾配ベクトルを補間して滑らかなノイズを生成する
// タイル状に繰り返せるように座標を周期的に扱う
// x : ノイズを取得する3次元座標
// freq : ノイズの繰り返し周期
float GradientNoise(float3 x, float freq)
{
    // 座標を格子の位置と格子内の相対位置に分割する
    float3 p = floor(x);
    float3 w = frac(x);

    // 5次補間関数で格子点間の補間を滑らかにする
    float3 u = w * w * w * (w * (w * 6.0 - 15.0) + 10.0);

    // 周囲8つの格子点に対応する疑似ランダムな勾配ベクトルを取得する
    float3 ga = Hash33(fmod(p + float3(0.0, 0.0, 0.0), freq));
    float3 gb = Hash33(fmod(p + float3(1.0, 0.0, 0.0), freq));
    float3 gc = Hash33(fmod(p + float3(0.0, 1.0, 0.0), freq));
    float3 gd = Hash33(fmod(p + float3(1.0, 1.0, 0.0), freq));
    float3 ge = Hash33(fmod(p + float3(0.0, 0.0, 1.0), freq));
    float3 gf = Hash33(fmod(p + float3(1.0, 0.0, 1.0), freq));
    float3 gg = Hash33(fmod(p + float3(0.0, 1.0, 1.0), freq));
    float3 gh = Hash33(fmod(p + float3(1.0, 1.0, 1.0), freq));

    // 各格子点の勾配ベクトルとサンプル位置までの距離ベクトルの内積を求める
    float va = dot(ga, w - float3(0.0, 0.0, 0.0));
    float vb = dot(gb, w - float3(1.0, 0.0, 0.0));
    float vc = dot(gc, w - float3(0.0, 1.0, 0.0));
    float vd = dot(gd, w - float3(1.0, 1.0, 0.0));
    float ve = dot(ge, w - float3(0.0, 0.0, 1.0));
    float vf = dot(gf, w - float3(1.0, 0.0, 1.0));
    float vg = dot(gg, w - float3(0.0, 1.0, 1.0));
    float vh = dot(gh, w - float3(1.0, 1.0, 1.0));

    // 8つの格子点で求めた値を補間し、滑らかなノイズを生成する
    return va +
           u.x * (vb - va) +
           u.y * (vc - va) +
           u.z * (ve - va) +
           u.x * u.y * (va - vb - vc + vd) +
           u.y * u.z * (va - vc - ve + vg) +
           u.z * u.x * (va - vb - ve + vf) +
           u.x * u.y * u.z * (-va + vb + vc - vd + ve - vf - vg + vh);
}

// 空間をセルに分割し、各セルに配置された特徴点までの距離からノイズを生成する
// タイル状に繰り返せるように座標を周期的に扱う
// uv : ノイズを取得する3次元座標
// freq : セルの繰り返し周期
float WorleyNoise(float3 uv, float freq)
{
    // サンプル位置をセル番号とセル内の相対位置に分割する
    float3 id = floor(uv);
    float3 p = frac(uv);

    float min_dist = 10000.0;

    // 周囲27個のセルを調べ、最も近い特徴点までの距離を求める
    for (float x = -1.; x <= 1.; ++x)
    {
        for (float y = -1.; y <= 1.; ++y)
        {
            for (float z = -1.; z <= 1.; ++z)
            {
                float3 offset = float3(x, y, z);

                // ハッシュ関数から各セル内の特徴点の位置を決定する
                float3 h = Hash33(fmod(id + offset, freq)) * 0.5 + 0.5;
                h += offset;

                // サンプル位置と特徴点の距離の二乗を求める
                float3 d = p - h;
                min_dist = min(min_dist, dot(d, d));
            }
        }
    }

    // 距離を反転し、特徴点に近いほど値が大きくなるノイズを返す
    return 1.0 - min_dist;
}

// 周波数と振幅を段階的に変化させたPerlinノイズを重ね合わせる
// p : ノイズを取得する3次元座標
// freq : 最初の段階の周波数
// octaves : 重ね合わせるノイズの段階数
float PerlinFBM(float3 p, float freq, int octaves)
{
    float g = exp2(-0.85);
    float amp = 1.0;
    float noise = 0.0;

    // 周波数を倍にしながら、振幅を減衰させてノイズを重ねる
    for (int i = 0; i < octaves; ++i)
    {
        noise += amp * GradientNoise(p * freq, freq);
        freq *= 2.0;
        amp *= g;
    }

    return noise;
}

// 周波数の異なる3段階のWorleyノイズを重ね合わせ、複雑なノイズを生成する
// p : ノイズを取得する3次元座標
// freq : 最初の段階の周波数
float WorleyFBM(float3 p, float freq)
{
    // 低周波から高周波のノイズを、振幅を変えながら合成する
    return WorleyNoise(p * freq, freq) * 0.625 +
        WorleyNoise(p * freq * 2.0, freq * 2.0) * 0.25 +
        WorleyNoise(p * freq * 4.0, freq * 4.0) * 0.125;
}

#endif // __PERLIN_WORLEY_NOISE_HLSLI__
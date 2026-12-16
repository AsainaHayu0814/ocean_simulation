#include "scene_common.hlsli"
#include "ocean_common.hlsli"

// IFFTによって得られた各データを格納したテクスチャ
Texture2D<float2> dx_dz_tex : register(t0);   // X・Z方向の水平変位
Texture2D<float2> dy_dxz_tex : register(t1);  // 海面の高さ + Z方向変位のX微分
Texture2D<float2> dyx_dyz_tex : register(t2); // 海面の高さのX・Z方向の微分
Texture2D<float2> dxx_dzz_tex : register(t3); // X方向変位のX微分 + Z方向変位のZ微分

// 計算結果の出力先
RWTexture2D<float3> displacement : register(u0); // 海面の変位（X・Y・Z）
RWTexture2D<float4> derivatives : register(u1);  // 海面の各種微分値
RWTexture2D<float4> turbulence : register(u2);   // 乱流の情報

[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID)
{
    // IFFT後の各データを取得
    float2 dx_dz = dx_dz_tex[id];
    float2 dy_dxz = dy_dxz_tex[id];
    float2 dyx_dyz = dyx_dyz_tex[id];
    float2 dxx_dzz = dxx_dzz_tex[id];

    // IFFT後の正規化
    // 2次元FFTの計算結果を、テクスチャサイズに応じて補正する
    const float scale = 1.0f / (fft_size * fft_size);

    dx_dz *= scale;
    dy_dxz *= scale;
    dyx_dyz *= scale;
    dxx_dzz *= scale;

    // Checkerboard補正 ------------------------------
    // 座標の偶奇に応じて符号を反転させ、FFT結果の配置を補正する
    // (-1)^(x+y) に相当する
    // FFTの結果は、周波数成分が交互に配置されるため、
    // そのままでは海面の変位が正しく表現されない
    // ------------------------------------------------
    float sign = (1.0 - 2.0 * ((id.x + id.y) % 2));

    dx_dz *= sign;
    dy_dxz *= sign;
    dyx_dyz *= sign;
    dxx_dzz *= sign;

    // 海面の変位を出力 ------------------------------
    // X・Z方向の水平変位にlambdaを掛けて、波の尖り具合を調整する
    // Y方向は海面の高さ
    // lambda : 波の尖り具合を調整するパラメータ
    // ------------------------------------------------
    displacement[id] = float3(
        lambda * dx_dz.x,
        dy_dxz.x,
        lambda * dx_dz.y
    );

    // 微分値をまとめて出力 ------------------------------
    // dyx_dyz : 海面の高さのX・Z方向の微分
    // dxx_dzz : 水平変位のX・Z方向の微分
    // ------------------------------------------------
    derivatives[id] = float4(dyx_dyz, dxx_dzz * lambda);

    // 海面の変形を表すヤコビアンを計算 ------------------------------
    // 水平変位によって、海面の面積がどの程度変化するかを表す
    //
    // (1 + lambda * dx_dx) * (1 + lambda * dz_dz) - lambda^2 * dz_dx^2
    //
    // dx_dx : X方向変位のX微分
    // dz_dz : Z方向変位のZ微分
    // dz_dx : Z方向変位のX微分
    //
    // この海面モデルでは dx_dz と dz_dx が等しくなるため、
    // 交差項には dz_dx の二乗を使用している
    // ---------------------------------------------------------------
    float jacobian =
        (1 + lambda * dxx_dzz.x) * (1 + lambda * dxx_dzz.y)
        - lambda * lambda * dy_dxz.y * dy_dxz.y;

    // ヤコビアンがNaNの場合は、乱流の値を0にして処理を終了
    if (isnan(jacobian))
    {
        turbulence[id] = 0;
        return;
    }

    // ヤコビアンをもとに乱流の値を更新 ------------------------------
    // ヤコビアンが小さいほど海面の変形が大きくなるため、
    // その逆数を利用して乱流の値を増加させる
    // maxによって極端に小さい値での除算を防ぐ
    // ---------------------------------------------------------------
    turbulence[id] = turbulence[id].r
        + delta_time * 0.5f / max(jacobian, 0.5f);

    // 現在のヤコビアンと比較し、小さい方を乱流の値として保持
    turbulence[id] = min(jacobian, turbulence[id].r);
}

#include "utility.hlsli"
#include "ocean_functions.hlsli"

// 入力スペクトル（h0 + h0*）
// zw = h0(-k) の共役用
Texture2D<float4> h0_tex : register(t0);

// 波数情報
// x = kx
// y = kz
// z = 1 / |k|
// w = ω (角周波数)
Texture2D<float4> wave_data : register(t1);

// 出力 UAV
RWTexture2D<float2> dx_dz : register(u0);
RWTexture2D<float2> dy_dxz : register(u1);
RWTexture2D<float2> dyx_dyz : register(u2);
RWTexture2D<float2> dxx_dzz : register(u3);

RWTexture2D<float4> debug : register(u4);

// 複素数乗算 (a+bi)(c+di)
float2 ComplexMult(float2 a, float2 b)
{
    return float2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}

[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID)
{
    // 波数データ取得
    float4 wave = wave_data[id.xy];

    // 現在時刻での位相を計算 ---------------------------------
    // θ = ω * t
    // θ : 現在時刻での位相
    // ω : 角周波数(ラジアン/秒)
    // t : 現在時刻
    // 1秒でどのくらい位相が進むかを計算するために、角周波数と時間を掛ける
    // ------------------------------------------------------
    float phase = wave.w * total_time;

    // 波を時間発展させるための回転係数 ------------------------
    // e^(iθ) = cos(θ) + i sin(θ)
    // exponent : 複素数平面上での90度回転を表す係数   
    // θ : 現在時刻での位相    
    // ------------------------------------------------------
    float2 exponent = float2(cos(phase), sin(phase));

    // 初期スペクトルから現在時刻の波スペクトルを生成 -----------
    // h0(k) * e^(iθ) + h0(-k)^* * e^(-iθ)
    // h : 現在時刻での波スペクトル
    // h0.xy : 初期スペクトル h0(k)
    // h0.zw : 初期スペクトル h0(-k) の共役
    // e^(iθ) : 現在時刻での位相回転
    // e^(-iθ) : 現在時刻での位相回転の共役
    //
    // 正負の波数成分を組み合わせ、
    // IFFT後に実数の波の高さが得られるようにする
    // ------------------------------------------------------
    float2 h = ComplexMult(h0_tex[id.xy].xy, exponent)
             + ComplexMult(h0_tex[id.xy].zw, float2(exponent.x, -exponent.y));

    // 複素数 h を90度回転させた値
    // 複素数にiをかけると実部と虚部が入れ替わり、符号が反転する
    // 波数空間で微分や水平変位を計算するときに使用する
    float2 ih = float2(-h.y, h.x);

    // 水平・垂直変位スペクトル --------------------------------
    // h : 波の高さスペクトル(上下方向の変位)
    // ih : 波の水平変位スペクトル(左右方向の変位の計算に使用)
    // kx/|k|, kz/|k| は波の進行方向の単位ベクトルのx,z成分
    // dx = ih * kx * (1 / |k|) = ih *(kx / |k|)
    // dy = h
    // dz = ih * kz * (1 / |k|) = ih *(kz / |k|)
    // 
    // ihと波数ベクトルの方向を掛けることで、波の進行方向に沿った水平変位を計算できる     
    // -------------------------------------------------------
    float2 dx = ih * wave.x * wave.z; // X方向の水平変位
    float2 dy = h;                    // 海面高さ
    float2 dz = ih * wave.y * wave.z; // Z方向の水平変位

    // 海面の傾きや曲率計算用データ -----------------------------
    // 場所が変わったときに、それぞれの変位がどのように変化するかを計算
    //
    // dx_dx : ∂(dx)/∂x = -h * kx * kx * (1 / |k|)
    // dy_dx : ∂(dy)/∂x = ih * kx
    // dz_dx : ∂(dz)/∂x = -h * kx * kz * (1 / |k|)
    //
    // dy_dz : ∂(dy)/∂z = ih * kz
    // dz_dz : ∂(dz)/∂z = -h * kz * kz * (1 / |k|)
    // 
    // 水平・垂直変位スペクトルを微分すると、
    // ∂(dx)/∂x = ih * kx * kx * (1 / |k|) * ikx
    // i * i = -1 なので、最終的に
    // -h * kx * kx * (1 / |k|) のように、波の進行方向に沿った変化率を計算できる
    //
    // → 以前求めた変位に微分する方向に応じた波数ベクトルの成分を掛けることで、
    //   変位の変化率を求めることができ、場所によって異なった変化を計算できる
    // -------------------------------------------------------
    float2 dx_dx = -h * wave.x * wave.x * wave.z; // X方向の変位をX方向に微分
    float2 dy_dx = ih * wave.x;                   // Y方向の変位をX方向に微分
    float2 dz_dx = -h * wave.x * wave.y * wave.z; // Z方向の変位をX方向に微分

    float2 dy_dz = ih * wave.y;                   // Y方向の変位をZ方向に微分
    float2 dz_dz = -h * wave.y * wave.y * wave.z; // Z方向の変位をZ方向に微分
    
    // 複素数を利用して2種類のデータを1つに合成 -----------------------
    // A + iB = (A.x - B.y) + (A.y + B.x)i
    // 2つの複素数 A、B を A + iB の形で合成する
    //
    // dx_dz   : dx + i * dz      
    // dy_dxz  : dy + i * dz_dx   
    // dyx_dyz : dy_dx + i * dy_dz
    // dxx_dzz : dx_dx + i * dz_dz
    //
    // IFFT後に実数部と虚数部からそれぞれのデータを取り出す
    // ---------------------------------------------------------------
    dx_dz[id.xy] = float2(dx.x - dz.y, dx.y + dz.x);               // 水平変位(X,Z)
    dy_dxz[id.xy] = float2(dy.x - dz_dx.y, dy.y + dz_dx.x);        // 高さ + 混合微分
    dyx_dyz[id.xy] = float2(dy_dx.x - dy_dz.y, dy_dx.y + dy_dz.x); // 海面の勾配
    dxx_dzz[id.xy] = float2(dx_dx.x - dz_dz.y, dx_dx.y + dz_dz.x); // 曲率計算用
}

#ifndef TONEMAPPING_HLSLI
#define TONEMAPPING_HLSLI

//================================
// 種類定義
//================================
#define TONEMAP_LINEAR      0
#define TONEMAP_REINHARD    1
#define TONEMAP_ACES        2
#define TONEMAP_UNCHARTED2  3
#define TONEMAP_FILMIC      4
#define TONEMAP_LUMA        5
#define TONEMAP_EXPOSURE    6
#define TONEMAP_AGX         7

//--------------------------------
// Linear
//--------------------------------
float3 ToneMap_Linear(float3 c)
{
    return saturate(c);
}

//--------------------------------
// Reinhard
//--------------------------------
float3 ToneMap_Reinhard(float3 c)
{
    return c / (1.0 + c);
}

//--------------------------------
// ACES
//--------------------------------
float3 ToneMap_ACES(float3 x)
{
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

//--------------------------------
// Uncharted2
//--------------------------------
float3 ToneMap_Uncharted2_Internal(float3 x)
{
    float A = 0.15;
    float B = 0.50;
    float C = 0.10;
    float D = 0.20;
    float E = 0.02;
    float F = 0.30;

    return ((x * (A * x + C * B) + D * E) /
           (x * (A * x + B) + D * F)) - E / F;
}

//--------------------------------
// Filmic
//--------------------------------
float3 ToneMap_Filmic(float3 x)
{
    x = max(0.0, x - 0.004);

    return (x * (6.2 * x + 0.5))
         / (x * (6.2 * x + 1.7) + 0.06);
}

//--------------------------------
// Luma
//--------------------------------
float3 ToneMap_Luma(float3 color)
{
    float luma =
        dot(color, float3(0.2126, 0.7152, 0.0722));

    float mapped =
        luma / (1.0 + luma);

    return color * (mapped / max(luma, 0.0001));
}

//--------------------------------
// AgX
//--------------------------------
float3 ToneMap_AgX(float3 x)
{
    x = max(x, 0.0);

    float3 result =
        (x * (x + 0.0245786))
        / (x * (0.983729 * x + 0.4329510) + 0.238081);

    return saturate(result);
}

//--------------------------------
// Uchimura
//--------------------------------
float3 ToneMap_Uchimura(float3 x)
{
    float P = 1.0;
    float a = 1.0;
    float m = 0.22;
    float l = 0.4;
    float c = 1.33;
    float b = 0.0;

    float3 l0 = ((P - m) * l) / a;
    float3 S0 = m + l0;
    float3 S1 = m + a * l0;
    float3 C2 = (a * P) / (P - S1);
    float3 CP = -C2 / P;

    float3 w0 = 1.0 - smoothstep(0.0, m, x);
    float3 w2 = step(m + l0, x);
    float3 w1 = 1.0 - w0 - w2;

    float3 T = m * pow(x / m, c) + b;
    float3 S = P - (P - S1) * exp(CP * (x - S0));
    float3 L = m + a * (x - m);

    return T * w0 + L * w1 + S * w2;
}

float3 ToneMap_Uncharted2(float3 x)
{
    float W = 11.2;

    float3 curr = ToneMap_Uncharted2_Internal(x);

    float3 whiteScale = 1.0 / ToneMap_Uncharted2_Internal(W);

    return saturate(curr * whiteScale);
}

//================================
// 切り替え関数
//================================
float3 ApplyToneMap(float3 color, int type)
{
    switch (type)
    {
        case TONEMAP_REINHARD:
            return ToneMap_Reinhard(color);

        case TONEMAP_ACES:
            return ToneMap_ACES(color);

        case TONEMAP_UNCHARTED2:
            return ToneMap_Uncharted2(color);

        case TONEMAP_FILMIC:
            return ToneMap_Filmic(color);

        case TONEMAP_LUMA:
            return ToneMap_Luma(color);

        case TONEMAP_AGX:
            return ToneMap_AgX(color);

        case TONEMAP_LINEAR:
        default:
            return ToneMap_Linear(color);
    }
}

#endif

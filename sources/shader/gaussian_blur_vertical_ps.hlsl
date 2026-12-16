#include "gaussian_blur.hlsli"

float4 main(VS_OUT pin) : SV_TARGET
{
    return GaussianBlur(pin.texcoord, float2(0.0, 1.0));
}

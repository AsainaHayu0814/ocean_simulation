#include "gaussian_blur.hlsli"

float4 main(VS_OUT pin) : SV_TARGET
{
    return GaussianBlur(pin.texcoord, float2(1.0, 0.0));
}

#include "fullscreen_quad.hlsli"
#include "utility.hlsli"

Texture2D<float4> cloud_color : register(t0);
Texture2D<float> scene_depth : register(t1);

static const float kSkyDepth = 0.99999f;

float4 LoadCloud(int2 p, int2 maxp)
{
    return cloud_color.Load(int3(clamp(p, int2(0, 0), maxp), 0));
}

bool IsSky(int2 p, int2 maxp)
{
    return scene_depth.Load(int3(clamp(p, int2(0, 0), maxp), 0)) >= kSkyDepth;
}

float4 main(VS_OUT pin) : SV_TARGET
{
    uint cw, ch, dw, dh;
    cloud_color.GetDimensions(cw, ch);
    scene_depth.GetDimensions(dw, dh);

    int2 cmax = int2(cw - 1, ch - 1);
    int2 dmax = int2(dw - 1, dh - 1);

    int2 pix = int2(pin.texcoord * float2(dw, dh));
    bool self_sky = IsSky(pix, dmax);

    float4 cloud = SampleWeightedBilinear(cloud_color, int2(cw, ch), pin.texcoord);
    float coverage = ComputeSkyCoverage(scene_depth, pix, dmax, 0.99999f);

    if (coverage < 0.01f || cloud.a < 0.01f)
        discard;

    return float4(cloud.rgb, coverage);
}

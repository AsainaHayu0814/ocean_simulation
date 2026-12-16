#ifndef __BLOOM_HLSLI__
#define __BLOOM_HLSLI__

cbuffer BLOOM_CONSTANT_BUFFER : register(b5)
{
    float bloom_extraction_threshold;
    float bloom_intensity;
    float2 pad__;
};

#endif // __BLOOM_HLSLI__

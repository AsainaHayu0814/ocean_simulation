
#ifndef __PRIMITIVE_COMMON_HLSLI__
#define __PRIMITIVE_COMMON_HLSLI__

cbuffer PRIMITIVE_CONSTANT_BUFFER : register(b1)
{
    row_major float4x4 world;
    int material;
    int wind_type;
    int has_tangent;
    int skin;
    int pad1__;
};

struct JointMatrix
{
    row_major float4x4 joint_matrix;
};

// C++側のJOINT_PALETTE_SRV_SLOTを1にする
StructuredBuffer<JointMatrix> joint_matrices : register(t1);

#endif // __PRIMITIVE_COMMON_HLSLI__

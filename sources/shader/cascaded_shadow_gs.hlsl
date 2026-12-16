#include "shadow_common.hlsli"
#include "cascaded_shadow.hlsli"

[maxvertexcount(3)]
void main(
    triangle VS_OUT_CSM input[3],
    inout TriangleStream<GS_OUT_CSM> output)
{
    uint cascade = input[0].instance_id;

    GS_OUT_CSM element;

    element.position = mul(input[0].position, cascaded_matrices[cascade]);
    element.texcoord = input[0].texcoord;
    element.render_target_array_index = cascade;
    output.Append(element);

    element.position = mul(input[1].position, cascaded_matrices[cascade]);
    element.texcoord = input[1].texcoord;
    element.render_target_array_index = cascade;
    output.Append(element);

    element.position = mul(input[2].position, cascaded_matrices[cascade]);
    element.texcoord = input[2].texcoord;
    element.render_target_array_index = cascade;
    output.Append(element);

    output.RestartStrip();
}

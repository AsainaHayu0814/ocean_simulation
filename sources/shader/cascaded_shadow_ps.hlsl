#include "cascaded_shadow.hlsli"
#include "utility.hlsli"

Texture2D diffuse_map : register(t0);

void main(GS_OUT_CSM pin)
{
    // No texture bound (null SRV reports 0 size): treat as opaque, do not clip.
    uint tex_w, tex_h;
    diffuse_map.GetDimensions(tex_w, tex_h);
    if (tex_w == 0 || tex_h == 0)
        return;

    float alpha = diffuse_map.Sample(sampler_states[ANISOTROPIC], pin.texcoord).a;

    clip(alpha - 0.5f);
}

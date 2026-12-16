#ifndef SCENE_CONSTANTS_H_
#define SCENE_CONSTANTS_H_

#include <DirectXMath.h>

struct SceneConstants
{
    DirectX::XMFLOAT4 camera_position = {};
    DirectX::XMFLOAT4 camera_param = {};

    DirectX::XMFLOAT4X4 view = {};
    DirectX::XMFLOAT4X4 projection = {};
    DirectX::XMFLOAT4X4 view_projection = {};

    DirectX::XMFLOAT4X4 inv_view = {};
    DirectX::XMFLOAT4X4 inv_projection = {};
    DirectX::XMFLOAT4X4 inv_view_projection = {};

    DirectX::XMFLOAT4 z_buffer_parameteres = {};
    DirectX::XMFLOAT2 screen_size = {};

    float delta_time = 0.0f;
    float total_time = 0.0f;
};

static_assert(sizeof(SceneConstants) % 16 == 0,
              "SceneConstants must be 16-byte aligned in size");

#endif

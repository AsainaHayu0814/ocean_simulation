#ifndef SCENE_H_
#define SCENE_H_

#include <DirectXMath.h>

#include "engine/editor/scene_editor.h"

class Scene
{
public:
    Scene() = default;
    virtual ~Scene() = default;

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    virtual void Initialize() = 0;
    virtual void Finalize() = 0;
    virtual void Update(float elapsed_time) = 0;
    virtual void Render() = 0;
    virtual void DrawGUI() = 0;

    bool IsGUIVisible() const { return show_gui_; }
    void ToggleGUI() { show_gui_ = !show_gui_; }

protected:
    SceneEditor scene_editor_;

    DirectX::XMFLOAT4 light_direction_ = {0, -1, 0, 1};
    float directional_light_intensity_ = 8.0f;
    float ibl_diffuse_intensity_ = 0.3f;
    float ibl_specular_intensity_ = 0.2f;
    float z_buffer_parameteres_ = 1.0f;

    bool show_gui_ = true;
};

#endif

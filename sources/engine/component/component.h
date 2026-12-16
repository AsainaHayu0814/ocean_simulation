#ifndef COMPONENT_H_
#define COMPONENT_H_

#include <typeinfo>

#include "engine/editor/ieditor_inspectable.h"

class GameObject;

class Component : public IEditorInspectable
{
public:
    virtual ~Component() = default;

    virtual void Initialize() {}
    virtual void Update(float elapsed_time) {}
    virtual void Finalize() {}

    GameObject* GetGameObject() const
    {
        return game_object_;
    }

    const char* GetInspectorName() const override
    {
        // MSVCでは "class CameraComponent" の形で返る
        const char* name = typeid(*this).name();
        if (strncmp(name, "class ", 6) == 0)
            name += 6;
        return name;
    }

    bool IsEnabled() const { return enabled_; }
    void SetEnabled(bool enabled) { enabled_ = enabled; }

    bool* GetEnabledFlag() override { return &enabled_; }

    void DrawInspector() override
    {
    }

    void DrawDemoGUI() override
    {
    }

protected:
    friend class GameObject;

    void SetGameObject(GameObject* game_object)
    {
        game_object_ = game_object;
    }

private:
    GameObject* game_object_ = nullptr;
    bool enabled_ = true;
};

#endif // !COMPONENT_H_

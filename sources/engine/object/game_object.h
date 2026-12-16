#ifndef GAME_OBJECT_H_
#define GAME_OBJECT_H_

#include <memory>
#include <vector>
#include <utility>
#include <type_traits>
#include <string>

#include "engine/math/transform.h"
#include "engine/component/component.h"
#include "engine/editor/ieditor_inspectable.h"

class GameObject : public IEditorInspectable
{
public:
    GameObject() = default;
    ~GameObject();

    GameObject(const GameObject&) = delete;
    GameObject& operator=(const GameObject&) = delete;

    // 名前
    void SetName(const std::string& name)
    {
        name_ = name;
    }

    const std::string& GetName() const
    {
        return name_;
    }

    // Inspector
    const char* GetInspectorName() const override
    {
        return name_.c_str();
    }

    void DrawInspector() override;

    Transform& GetTransform()
    {
        return transform_;
    }

    const Transform& GetTransform() const
    {
        return transform_;
    }

    void Initialize();
    void Update(float elapsed_time);
    void Finalize();

    bool IsActive() const { return active_; }
    void SetActive(bool active) { active_ = active; }

    template <class T, class... Args>
    T* AddComponent(Args&&... args)
    {
        static_assert(std::is_base_of_v<Component, T>,
                      "T must derive from Component.");

        auto component =
            std::make_unique<T>(std::forward<Args>(args)...);

        T* instance = component.get();
        instance->SetGameObject(this);
        components_.push_back(std::move(component));

        if (initialized_)
        {
            instance->Initialize();
        }

        return instance;
    }

    template <class T>
    T* GetComponent()
    {
        static_assert(std::is_base_of_v<Component, T>,
                      "T must derive from Component.");

        for (const auto& component : components_)
        {
            if (auto* result = dynamic_cast<T*>(component.get()))
            {
                return result;
            }
        }

        return nullptr;
    }

    template <class T>
    const T* GetComponent() const
    {
        static_assert(std::is_base_of_v<Component, T>,
                      "T must derive from Component.");

        for (const auto& component : components_)
        {
            if (auto* result = dynamic_cast<const T*>(component.get()))
            {
                return result;
            }
        }

        return nullptr;
    }

    const std::vector<std::unique_ptr<Component>>& GetComponents() const
    {
        return components_;
    }

    GameObject* GetParent() const
    {
        return parent_;
    }

    void SetParent(GameObject* parent);

    const std::vector<GameObject*>& GetChildren() const
    {
        return children_;
    }

private:
    std::string name_ = "GameObject";

    bool active_ = true;
    Transform transform_;
    std::vector<std::unique_ptr<Component>> components_;
    bool initialized_ = false;

    GameObject* parent_ = nullptr;
    std::vector<GameObject*> children_;
};

#endif // GAME_OBJECT_H_

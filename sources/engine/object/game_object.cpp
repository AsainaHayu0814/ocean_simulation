#include "game_object.h"
#include "engine/component/component.h"
#include "engine/editor/editor_gui.h"

#include <imgui.h>
#include <cstdio>
#include <algorithm>

GameObject::~GameObject()
{
    initialized_ = false;
}

void GameObject::Initialize()
{
    for (auto& comp : components_)
    {
        comp->Initialize();
    }
    initialized_ = true;
}

void GameObject::Finalize()
{
    for (auto& comp : components_)
    {
        comp->Finalize();
    }
}

void GameObject::SetParent(GameObject* new_parent)
{
    if (new_parent == parent_ || new_parent == this)
        return;

    // 自分の子孫を親にすると循環するので禁止
    for (GameObject* p = new_parent; p != nullptr; p = p->parent_)
        if (p == this)
            return;

    if (parent_)
    {
        auto& siblings = parent_->children_;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), this),
                       siblings.end());
    }

    parent_ = new_parent;
    if (parent_)
        parent_->children_.push_back(this);
}

void GameObject::Update(float elapsed_time)
{
    if (!active_)
        return;

    for (auto& comp : components_)
    {
        if (!comp->IsEnabled())
            continue;

        comp->Update(elapsed_time);
    }
}

void GameObject::DrawInspector()
{
    // [x] Name   (Unity's top row)
    char name[256];
    std::snprintf(name, sizeof(name), "%s", name_.c_str());

    ImGui::Spacing();

    ImGui::Checkbox("##Active", &active_);

    ImGui::SameLine();

    ImGui::SetNextItemWidth(-1);

    if (ImGui::InputText("##Name", name, sizeof(name)))
    {
        name_ = name;
    }

    ImGui::Spacing();

    // Transform (Transform::DrawInspector draws the fields only;
    // the header and its "..." / Reset menu are drawn here)
    if (EditorGui::BeginComponent(
            EditorGui::T("Transform", "トランスフォーム"),
            &transform_, &transform_))
    {
        transform_.DrawInspector();
    }
    EditorGui::EndComponent();

    // Components
    for (auto& component : components_)
    {
        if (!component)
            continue;

        if (EditorGui::BeginComponent(
                EditorGui::DisplayName(component->GetInspectorName()),
                component.get(),
                component.get()))
        {
            component->DrawInspector();
        }

        EditorGui::EndComponent();
    }
}

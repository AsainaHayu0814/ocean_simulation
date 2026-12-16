#include "scene_manager.h"

#include "engine/system/input/input.h"
#include "engine/system/input/keyboard.h"

void SceneManager::Update(float elapsed_time)
{
    if (next_scene != nullptr)
    {
        Clear();

        current_scene = std::move(next_scene);
        next_scene = nullptr;

        current_scene->Initialize();
    }

    if (current_scene != nullptr)
    {
        current_scene->Update(elapsed_time);
    }
}

void SceneManager::Render()
{
    if (current_scene != nullptr)
    {
        current_scene->Render();
    }
}

void SceneManager::DrawGUI()
{
    static bool show_gui = true;

    auto& keyboard = Input::Instance().GetKeyboard();

    if (keyboard.GetKeyDown(VK_F1))
    {
        show_gui = !show_gui;
    }

    if (show_gui && current_scene != nullptr)
    {
        current_scene->DrawGUI();
    }
}

void SceneManager::Clear()
{
    if (current_scene != nullptr)
    {
        current_scene->Finalize();
        current_scene = nullptr;
    }
}

void SceneManager::ChangeScene(std::unique_ptr<Scene> scene)
{
    next_scene = std::move(scene);
}

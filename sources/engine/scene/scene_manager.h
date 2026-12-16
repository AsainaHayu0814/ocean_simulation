#ifndef SCENE_MANAGER_H_
#define SCENE_MANAGER_H_

#include "scene.h"

#include <memory>

class SceneManager
{
public:
    SceneManager(){};
    ~SceneManager(){};

public:
    static SceneManager& GetInstance()
    {
        static SceneManager instance;
        return instance;
    }

    void Update(float elapsed_time);
    void Render();
    void DrawGUI();

    void Clear();
    void ChangeScene(std::unique_ptr<Scene> scene);

private:
    std::unique_ptr<Scene> current_scene = nullptr;
    std::unique_ptr<Scene> next_scene = nullptr;
};

#endif SCENE_MANAGER_H_

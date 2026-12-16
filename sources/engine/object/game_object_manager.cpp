#include "game_object_manager.h"
#include "game_object.h"

GameObjectManager::~GameObjectManager()
{
    Finalize();
}

void GameObjectManager::Initialize()
{
    if (initialized_)
        return;

    for (auto& object : objects_)
        object->Initialize();

    initialized_ = true;
}

void GameObjectManager::Update(float elapsed_time)
{
    if (!initialized_)
        return;

    for (auto& object : objects_)
        object->Update(elapsed_time);
}

void GameObjectManager::Finalize()
{
    if (!initialized_ && objects_.empty())
        return;

    if (initialized_)
    {
        for (auto& object : objects_)
            object->Finalize();
    }

    objects_.clear();
    initialized_ = false;
}

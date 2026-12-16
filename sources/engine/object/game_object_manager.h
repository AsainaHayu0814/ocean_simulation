#ifndef GAME_OBJECT_MANAGER_H_
#define GAME_OBJECT_MANAGER_H_

#include <memory>
#include <vector>
#include <utility>

class GameObject;

class GameObjectManager
{
public:
    GameObjectManager() = default;
    ~GameObjectManager();

    GameObjectManager(const GameObjectManager&) = delete;
    GameObjectManager& operator=(const GameObjectManager&) = delete;

    // GameObject の生成・登録
    template <class... Args>
    GameObject* CreateObject(Args&&... args)
    {
        auto object = std::make_unique<GameObject>(std::forward<Args>(args)...);

        GameObject* instance = object.get();
        objects_.push_back(std::move(object));

        if (initialized_)
            instance->Initialize();

        return instance;
    }

    // 全オブジェクトのライフサイクル管理
    void Initialize();
    void Update(float elapsed_time);
    void Finalize();

public:
    const std::vector<std::unique_ptr<GameObject>>& GetObjects() const
    {
        return objects_;
    }

private:
    std::vector<std::unique_ptr<GameObject>> objects_;
    bool initialized_ = false;
};

#endif

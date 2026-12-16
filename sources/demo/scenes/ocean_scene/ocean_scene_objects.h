#ifndef OCEAN_SCENE_OBJECTS_H_
#define OCEAN_SCENE_OBJECTS_H_

#include <d3d11.h>
#include <memory>

class GameObject;
class GameObjectManager;
class OceanSystem;
class RenderList;

class OceanSceneObjects
{
public:
    void Create(
        ID3D11Device* device,
        GameObjectManager& manager,
        OceanSystem* ocean_system);

    RenderList* GetRenderList() const
    {
        return render_list_.get();
    }

    // Camera の GameObject を取得する
    GameObject* GetCamera() const
    {
        return camera_;
    }

private:
    void CreateCamera(GameObjectManager& manager);
    void CreateIsland(ID3D11Device* device, GameObjectManager& manager);
    void CreateBoat(
        ID3D11Device* device,
        GameObjectManager& manager,
        OceanSystem* ocean_system);   

private:
    std::unique_ptr<RenderList> render_list_;

    // GameObjectManager が所有するため、非所有ポインタで保持する
    GameObject* camera_ = nullptr;
};

#endif

#ifndef OCEAN_SCENE_H_
#define OCEAN_SCENE_H_

#include "engine/scene/scene.h"

#include <d3d11.h>
#include <memory>

struct RenderContext;

class GameObjectManager;
class GameObject;
class RenderList;
class OceanSceneRenderer;
class OceanSceneObjects;
class OceanSceneGUI;
class OceanSystem;
class EnvironmentSystem;

class OceanScene : public Scene
{
public:
    OceanScene();
    ~OceanScene() override;

    OceanScene(const OceanScene&) = delete;
    OceanScene& operator=(const OceanScene&) = delete;

    void Initialize() override;
    void Finalize() override;
    void Update(float elapsed_time) override;
    void Render() override;
    void DrawGUI() override;

private:
    void CreateSceneSystems(
        ID3D11Device* device,
        ID3D11DeviceContext* immediate_context);

    RenderContext BuildRenderContext();

private:
    // GameObject の所有権を管理
    std::unique_ptr<GameObjectManager> game_object_manager_;

    // GameObjectManager が所有するオブジェクトへの参照
    GameObject* camera_ = nullptr;

    // 環境システム
    std::unique_ptr<EnvironmentSystem> environment_system_;

    // 海面シミュレーション
    std::unique_ptr<OceanSystem> ocean_system_;

    // 描画パス・描画リソース
    std::unique_ptr<OceanSceneRenderer> scene_renderer_;

    // シーンオブジェクト生成
    std::unique_ptr<OceanSceneObjects> scene_objects_;

    // 描画対象リストへの参照
    RenderList* render_list_ = nullptr;

    // シーン時間
    float delta_time_ = 0.0f;
    float total_time_ = 0.0f;
};

#endif // OCEAN_SCENE_H_

#include "ocean_scene_objects.h"

#include "engine/object/game_object_manager.h"
#include "engine/object/game_object.h"

#include "engine/component/camera_component/camera_component.h"
#include "engine/component/camera_component/free_camera_component.h"
#include "engine/component/camera_component/camera_mode_component.h"

#include "demo/component/boat_component/boat_component.h"
#include "demo/component/box_water_query_component/box_water_query_component.h"

#include "engine/renderer/render_list.h"
#include "engine/renderer/static_model_renderer/static_model_renderer.h"
#include "engine/renderer/skinned_model_renderer/skinned_model_renderer.h"
#include "demo/renderer/boat_renderer/boat_renderer.h"

#include "demo/ocean/ocean_system.h"

void OceanSceneObjects::Create(ID3D11Device* device, GameObjectManager& manager, OceanSystem* ocean_system)
{
    render_list_ = std::make_unique<RenderList>();

    // シーンで使用するGameObjectを生成する
    CreateCamera(manager);
    CreateIsland(device, manager);
    CreateBoat(device, manager, ocean_system);
}

void OceanSceneObjects::CreateCamera(GameObjectManager& manager)
{
    camera_ = manager.CreateObject();

    if (!camera_)
        return;

    using namespace DirectX;

    camera_->SetName("Camera");
    camera_->GetTransform().SetPosition({35.0f, 25.0f, 50.0f});
    camera_->GetTransform().SetRotation(
        {XMConvertToRadians(10.0f), XMConvertToRadians(230.0f), XMConvertToRadians(0.0f), 1.0f});

    // カメラ本体と操作機能を別々のコンポーネントとして追加する
    auto* camera_component = camera_->AddComponent<CameraComponent>();

    auto* free_camera = camera_->AddComponent<FreeCameraComponent>();
    free_camera->SetCameraComponent(camera_component);

    // カメラモードを管理し、初期状態を自由カメラに設定する
    auto* camera_mode = camera_->AddComponent<CameraModeComponent>();
    camera_mode->SetFreeCameraComponent(free_camera);
    camera_mode->SetMode(CameraModeComponent::Mode::FREE);
}

void OceanSceneObjects::CreateIsland(ID3D11Device* device, GameObjectManager& manager)
{

    auto* island = manager.CreateObject();
    island->SetName("Island");

    // 島のモデル描画を担当するコンポーネントを追加する
    auto* renderer = island->AddComponent<StaticModelRenderer>(
        device, "./resources/models/danbo_island_color/scene.gltf", "island_model");

    // シーン全体の描画対象をRenderListに登録する
    render_list_->Add(renderer);

    auto& transform = island->GetTransform();
    transform.SetScaleFactor(1.0f);
    transform.SetPosition({0.0f, 12.0f, 0.0f});
    transform.SetRotation({0.0f, 1.3f, 0.0f, 1.0f});
}

void OceanSceneObjects::CreateBoat(ID3D11Device* device, GameObjectManager& manager, OceanSystem* ocean_system)
{
    auto* boat = manager.CreateObject();
    boat->SetName("Boat");
    boat->GetTransform().SetPosition({-27.0f, 1.7f, 18.0f});
    boat->GetTransform().SetScaleFactor(2.5f);

    // ボートの描画を担当するコンポーネントを追加する
    auto* renderer = boat->AddComponent<BoatRenderer>(device);
    render_list_->Add(renderer);

    // ボート周辺の水面情報を取得するためのクエリを設定する
    auto* water_query = boat->AddComponent<BoxWaterQueryComponent>(ocean_system);
    water_query->SetSize({13.0f, 4.0f, 4.0f});
    water_query->SetCenter({0.0f, 0.0f});    

    // 水面クエリの結果を使ってボートの浮遊挙動を制御する
    auto* boat_component = boat->AddComponent<BoatComponent>(water_query, renderer);
    boat_component->SetBasePosition({-27.0f, 1.5f, 18.0f});
}
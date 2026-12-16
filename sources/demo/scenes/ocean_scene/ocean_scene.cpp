#include "ocean_scene.h"
#include "ocean_scene_objects.h"
#include "ocean_scene_renderer.h"

#include <vector>

#include "engine/core/graphics.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/editor/ieditor_inspectable.h"
#include "engine/object/game_object.h"
#include "engine/object/game_object_manager.h"
#include "engine/renderer/render_list.h"

#include "engine/component/camera_component/camera_component.h"
#include "engine/component/camera_component/free_camera_component.h"
#include "engine/component/camera_component/camera_mode_component.h"

#include "demo/ocean/ocean_system.h"
#include "demo/environment_system/environment_system.h"

using namespace DirectX;

OceanScene::OceanScene() {}

OceanScene::~OceanScene()
{
    Finalize();
}

void OceanScene::Initialize()
{
    // 再初期化に備えて既存のリソースを解放する
    Finalize();

    ID3D11Device* device = Graphics::Instance().GetDevice();
    ID3D11DeviceContext* immediate_context = Graphics::Instance().GetDeviceContext();

    // 環境・海洋・描画を担当するシステムを構築する
    CreateSceneSystems(device, immediate_context);

    // GameObjectとComponentの管理を開始する
    game_object_manager_ = std::make_unique<GameObjectManager>();

    // カメラや島、ボートなどのシーンオブジェクトを生成する
    scene_objects_ = std::make_unique<OceanSceneObjects>();
    scene_objects_->Create(device, *game_object_manager_, ocean_system_.get());

    camera_ = scene_objects_->GetCamera();
    render_list_ = scene_objects_->GetRenderList();

    game_object_manager_->Initialize();

    delta_time_ = 0.0f;
    total_time_ = 0.0f;
}

void OceanScene::Finalize()
{
    scene_editor_.Clear();

    camera_ = nullptr;
    render_list_ = nullptr;

    // GameObjectとComponentを先に破棄する
    if (game_object_manager_)
    {
        game_object_manager_->Finalize();
        game_object_manager_.reset();
    }

    // GameObjectManagerの破棄後に、シーン関連のリソースを解放する
    scene_objects_.reset();
    ocean_system_.reset();
    scene_renderer_.reset();
    environment_system_.reset();

    delta_time_ = 0.0f;
    total_time_ = 0.0f;
}

void OceanScene::CreateSceneSystems(ID3D11Device* device, ID3D11DeviceContext* immediate_context)
{
    // 環境情報を共有し、海洋システムと描画システムを構築する
    environment_system_ = std::make_unique<EnvironmentSystem>();
    ocean_system_ = std::make_unique<OceanSystem>(device, immediate_context, environment_system_.get());

    const float width = static_cast<float>(Graphics::Instance().GetScreenWidth());
    const float height = static_cast<float>(Graphics::Instance().GetScreenHeight());

    scene_renderer_ = std::make_unique<OceanSceneRenderer>(device, width, height, environment_system_.get());
}

RenderContext OceanScene::BuildRenderContext()
{
    RenderContext rc{};

    // Graphics
    rc.device = Graphics::Instance().GetDevice();
    rc.immediate_context = Graphics::Instance().GetDeviceContext();

    // Camera
    // カメラの行列から描画に必要なビュー・射影情報を構築する
    if (camera_)
    {
        auto* camera_component = camera_->GetComponent<CameraComponent>();

        if (camera_component)
        {
            using namespace DirectX;

            const XMFLOAT3& eye = camera_component->GetEye();
            const XMFLOAT4X4& view = camera_component->GetView();
            const XMFLOAT4X4& projection = camera_component->GetProjection();

            rc.camera_position = {eye.x, eye.y, eye.z};

            rc.view = view;
            rc.projection = projection;

            XMMATRIX V = XMLoadFloat4x4(&view);
            XMMATRIX P = XMLoadFloat4x4(&projection);

            XMMATRIX VP = V * P;

            XMStoreFloat4x4(&rc.view_projection, VP);

            XMStoreFloat4x4(&rc.inv_view, XMMatrixInverse(nullptr, V));
            XMStoreFloat4x4(&rc.inv_projection, XMMatrixInverse(nullptr, P));
            XMStoreFloat4x4(&rc.inv_view_projection, XMMatrixInverse(nullptr, VP));
        }
    }

    // EnvironmentSystemから昼夜に応じた光源方向を取得する
    if (environment_system_)
    {
        const auto& env = environment_system_->GetConstants();

        const bool is_day = env.sun_direction.y < 0.0f;
        const auto& direction = is_day ? env.sun_direction : env.moon_direction;

        rc.light_direction = {direction.x, direction.y, direction.z, 1.0f};
    }

    // Time
    rc.delta_time = delta_time_;
    rc.total_time = total_time_;

    return rc;
}

void OceanScene::Update(float elapsed_time)
{
    delta_time_ = elapsed_time;
    total_time_ += elapsed_time;

    // GameObjectに所属する各Componentを更新する
    if (game_object_manager_)
        game_object_manager_->Update(elapsed_time);

    // 環境システムで使用するカメラ位置を取得する
    XMFLOAT3 camera_position{};

    if (camera_)
    {
        auto* camera_component = camera_->GetComponent<CameraComponent>();

        if (camera_component)
            camera_position = camera_component->GetEye();
    }

    // カメラ位置を基準に環境と海洋の状態を更新する
    if (environment_system_)
        environment_system_->Update(elapsed_time, camera_position);

    if (ocean_system_)
        ocean_system_->Update(elapsed_time);
}

void OceanScene::Render()
{
    if (!scene_renderer_ || !ocean_system_ || !render_list_)
        return;

    // 現在のシーン状態から描画用コンテキストを構築して描画する
    RenderContext rc = BuildRenderContext();

    scene_renderer_->Render(rc, ocean_system_.get(), *render_list_);
}

void OceanScene::DrawGUI()
{
#ifdef _DEBUG
    // 開発者向けGUI
    std::vector<IEditorInspectable*> world_systems;
    if (ocean_system_)
        world_systems.push_back(ocean_system_.get());
    if (environment_system_)
        world_systems.push_back(environment_system_.get());

    std::vector<IEditorInspectable*> render_settings;
    if (scene_renderer_)
        render_settings.push_back(scene_renderer_.get());

    // シーンオブジェクトと各システムのInspectorを表示する
    scene_editor_.Draw(game_object_manager_.get(), world_systems, render_settings);
#else
    if (ImGui::Begin("デバッグ###Debug"))
    {
        //==============================================================
        // Performance Status（固定表示）
        //==============================================================
        const ImGuiIO& io = ImGui::GetIO();

        ImGui::Text("FPS: %.1f", io.Framerate);
        ImGui::SameLine();

        const float frame_time = io.Framerate > 0.0f ? 1000.0f / io.Framerate : 0.0f;

        ImGui::Text("Frame Time: %.2f ms", frame_time);

        ImGui::SeparatorText("操作方法");

        ImGui::Text("WASD: 移動");
        ImGui::Text("Q / E: 下降 / 上昇");
        ImGui::Text("Mouse Right Button: 回転");
        ImGui::Text("Shift: 速度アップ");
        ImGui::Text("F1: デバッグ表示切替");
        ImGui::Text("Esc: 終了");

        ImGui::Separator();

        //==============================================================
        // Settings Tabs
        //==============================================================
        if (ImGui::BeginTabBar("設定"))
        {
            if (ImGui::BeginTabItem("カメラ設定"))
            {
                ImGui::BeginChild("CameraSettingsScroll", ImVec2(0, 0));

                if (camera_)
                    camera_->GetComponent<FreeCameraComponent>()->DrawDemoGUI();

                ImGui::EndChild();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("海設定"))
            {
                ImGui::BeginChild("OceanSettingsScroll", ImVec2(0, 0));

                if (ocean_system_)
                    ocean_system_->DrawDemoGUI();

                ImGui::EndChild();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("環境設定"))
            {
                ImGui::BeginChild("EnvironmentSettingsScroll", ImVec2(0, 0));

                if (environment_system_)
                    environment_system_->DrawDemoGUI();

                ImGui::EndChild();
                ImGui::EndTabItem();
            }

            if (scene_renderer_)
                scene_renderer_->DrawDemoGUI();

            if (ImGui::BeginTabItem("GPUプロファイラ"))
            {
                ImGui::BeginChild("GPUProfilerScroll", ImVec2(0, 0));

                Graphics::Instance().GetGpuProfiler().DrawDemoGUI();

                ImGui::EndChild();
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }
    }
    ImGui::End();
#endif
}
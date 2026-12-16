#include "scene_editor.h"

#include <imgui.h>
#include <utility>

#include "editor_gui.h"
#include "engine/core/graphics.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/system/gpu_timer/gpu_timer.h"
#include "engine/object/game_object_manager.h"
#include "engine/object/game_object.h"

namespace
{
//----------------------------------------------------------
// MakeObjectNode
// GameObjectとその子オブジェクトを再帰的にHierarchyNodeに変換する
//
// object: ノードに変換するGameObject
// 戻り値: 変換したHierarchyNode
//----------------------------------------------------------
HierarchyNode MakeObjectNode(GameObject* object)
{
    HierarchyNode node;

    // GameObjectの名前とインスペクター対象を設定
    node.name = object->GetName();
    node.inspectable = object;

    // 子GameObjectを再帰的にノードへ変換して追加
    for (GameObject* child : object->GetChildren())
        if (child)
            node.children.emplace_back(MakeObjectNode(child));

    return node;
}
} // namespace

// Hierarchyの選択状態と登録されているルートノードをクリアする
void SceneEditor::Clear()
{
    // 選択中のオブジェクトを解除
    hierarchy_.SetSelected(nullptr);

    // Hierarchyのルートノードをクリア
    hierarchy_.SetRoots({});
}

// シーンエディターの各ウィンドウを描画する ------------------
//
// game_object_manager: GameObjectの管理クラス
// world_systems      : Hierarchyに表示するワールドシステム
// render_settings    : インスペクターに表示する描画設定
//---------------------------------------------------------
void SceneEditor::Draw(GameObjectManager* game_object_manager, const std::vector<IEditorInspectable*>& world_systems,
                       const std::vector<IEditorInspectable*>& render_settings)
{
    // GameObjectとワールドシステムからHierarchyを構築
    BuildHierarchy(game_object_manager, world_systems);

    // Hierarchyと選択中のオブジェクトのInspectorを描画
    hierarchy_.Draw();
    inspector_.Draw(hierarchy_.GetSelected());

    // 描画設定、GPUプロファイラー、シェーダーマネージャーを描画
    DrawRenderSettings(render_settings);
    DrawGPUProfiler();
    DrawShaderManager();
}

// Hierarchyのノードを構築する -----------------------------
//
// game_object_manager: GameObjectの管理クラス
// world_systems      : Hierarchyに追加するワールドシステム
//---------------------------------------------------------
void SceneEditor::BuildHierarchy(GameObjectManager* game_object_manager,
                                 const std::vector<IEditorInspectable*>& world_systems)
{
    // Hierarchyのルートノードを格納する配列
    std::vector<HierarchyNode> roots;

    // GameObjectの管理クラスが存在する場合
    if (game_object_manager)
    {
        // 登録されているGameObjectを順番に処理
        for (const auto& object : game_object_manager->GetObjects())
        {
            // 無効なオブジェクト、または親を持つオブジェクトはスキップ
            if (!object || object->GetParent() != nullptr)
                continue;

            // 親を持たないオブジェクトをルートノードとして追加
            // 子オブジェクトはMakeObjectNode内で再帰的に追加される
            roots.emplace_back(MakeObjectNode(object.get()));
        }
    }

    // ワールドシステムをHierarchyのルートノードに追加
    for (IEditorInspectable* system : world_systems)
    {
        // 無効なシステムはスキップ
        if (!system)
            continue;

        HierarchyNode node;

        // システム名とインスペクター対象を設定
        node.name = system->GetInspectorName();
        node.inspectable = system;

        // ルートノードに追加
        roots.emplace_back(std::move(node));
    }

    // 構築したノードをHierarchyに設定
    hierarchy_.SetRoots(std::move(roots));
}

// 描画関連の設定項目をまとめて表示する
//
// render_settings: インスペクターに表示する描画設定
void SceneEditor::DrawRenderSettings(const std::vector<IEditorInspectable*>& render_settings)
{
    // 表示する描画設定がない場合は処理しない
    if (render_settings.empty())
        return;

    // 描画設定ウィンドウを開始
    if (!ImGui::Begin(EditorGui::T("Render Settings###RenderSettings", "描画設定###RenderSettings")))
    {
        ImGui::End();
        return;
    }

    // インスペクター用の表示スタイルを適用
    {
        EditorGui::InspectorStyle style;

        // 登録されている描画設定を順番に処理
        for (IEditorInspectable* item : render_settings)
        {
            // 無効な項目はスキップ
            if (!item)
                continue;

            // コンポーネントの見出しを開始し、開かれている場合は設定を描画
            if (EditorGui::BeginComponent(EditorGui::DisplayName(item->GetInspectorName()), item, item))
            {
                item->DrawInspector();
            }

            // コンポーネントの見出しを終了
            EditorGui::EndComponent();
        }
    }

    // 描画設定ウィンドウを終了
    ImGui::End();
}

// GPUプロファイラーのGUIを表示する
void SceneEditor::DrawGPUProfiler()
{
    // GPUプロファイラーウィンドウを開始
    ImGui::Begin("GPU Profiler###GPUProfiler");

    // GPUプロファイラーのインスペクターを描画
    Graphics::Instance().GetGpuProfiler().DrawInspector();

    // GPUプロファイラーウィンドウを終了
    ImGui::End();
}

// シェーダーマネージャーのGUIを表示する

void SceneEditor::DrawShaderManager()
{
    // シェーダーマネージャーウィンドウを開始
    ImGui::Begin("Shader Manager###ShaderManager");

    // シェーダーマネージャーのインスペクターを描画
    Graphics::Instance().GetResourceManager().GetShaderManager().DrawInspector();

    // シェーダーマネージャーウィンドウを終了
    ImGui::End();
}
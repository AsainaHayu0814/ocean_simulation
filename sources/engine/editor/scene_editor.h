#ifndef SCENE_EDITOR_H_
#define SCENE_EDITOR_H_

#include <vector>
#include "scene_hierarchy.h"
#include "inspector_panel.h"

class GameObjectManager;
class IEditorInspectable;

// シーン共通のエディターGUIを管理するクラス
class SceneEditor
{
  public:
    // Hierarchyの選択状態と登録ノードをクリアする
    void Clear();

    // game_object_manager: GameObjectの管理クラス（nullptr可）
    // world_systems      : Hierarchyに最上位ノードとして表示するシステム（Ocean、Environmentなど）
    // render_settings    : Render Settingsウィンドウに表示する設定（Rendererなど）
    void Draw(GameObjectManager* game_object_manager, const std::vector<IEditorInspectable*>& world_systems,
              const std::vector<IEditorInspectable*>& render_settings);

  private:
    // GameObjectとワールドシステムからHierarchyを構築する
    void BuildHierarchy(GameObjectManager* game_object_manager, const std::vector<IEditorInspectable*>& world_systems);

    // 描画関連の設定項目を表示する
    void DrawRenderSettings(const std::vector<IEditorInspectable*>& render_settings);

    // GPUプロファイラーのGUIを表示する
    void DrawGPUProfiler();

    // シェーダーマネージャーのGUIを表示する
    void DrawShaderManager();

  private:
    SceneHierarchy hierarchy_; // シーン内のオブジェクトやシステムを表示するHierarchy
    InspectorPanel inspector_; // 選択中のオブジェクトやシステムの詳細を表示するInspector
};

#endif // !SCENE_EDITOR_H_
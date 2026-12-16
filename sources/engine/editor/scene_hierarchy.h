#ifndef SCENE_HIERARCHY_H_
#define SCENE_HIERARCHY_H_

#include <string>
#include <vector>

#include "ieditor_inspectable.h"

// Hierarchyに表示するノードの情報
struct HierarchyNode
{
    std::string name;                          // ノードに表示する名前
    IEditorInspectable* inspectable = nullptr; // Inspectorで表示する対象
    std::vector<HierarchyNode> children;       // 子ノードの一覧
};

// シーン内のオブジェクトやシステムを階層表示するクラス
class SceneHierarchy
{
  public:
    // Hierarchyに表示するルートノードを設定する
    void SetRoots(std::vector<HierarchyNode> roots);

    // Hierarchyウィンドウとノード一覧を描画する
    void Draw();

    // 現在選択されているオブジェクトを取得する
    IEditorInspectable* GetSelected() const;

    // 選択中のオブジェクトを設定する
    void SetSelected(IEditorInspectable* inspectable);

  private:
    // ノードとその子ノードを再帰的に描画する
    void DrawNode(const HierarchyNode& node, int depth);

    // ノードの種類
    enum class NodeKind
    {
        Folder,     // フォルダー
        GameObject, // GameObject
        System      // システムやコンポーネント
    };

    // ノードの種類を判定する
    static NodeKind GetKind(const HierarchyNode& node);

    // ノードの有効状態を取得する
    static bool IsNodeActive(const HierarchyNode& node);

    // ノード配列の中から指定した対象が存在するか再帰的に検索する
    static bool Contains(const std::vector<HierarchyNode>& nodes, const IEditorInspectable* target);

    // ノードが検索フィルターに一致するか確認する
    bool PassesFilter(const HierarchyNode& node) const;

  private:
    std::vector<HierarchyNode> roots_;       // Hierarchyのルートノード一覧
    IEditorInspectable* selected_ = nullptr; // 現在選択されているオブジェクト
    char filter_[128] = {};                  // Hierarchyの検索文字列
    int row_index_ = 0;                      // 交互の行背景を描画するための行番号
};

#endif // !SCENE_HIERARCHY_H_
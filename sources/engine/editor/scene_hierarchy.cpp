#include "scene_hierarchy.h"

#include <imgui.h>
#include "editor_gui.h"
#include "engine/object/game_object.h"
#include <cctype>
#include <string>

namespace
{
// Hierarchyに表示するノード名を取得する ---------------------
//
// node: 表示するノード
// 戻り値: 表示用の名前
//----------------------------------------------------------
const char* NodeLabel(const HierarchyNode& node)
{
    // ノード名が設定されていればその名前を使用し、なければInspector名を取得
    const char* raw = nullptr;
    if (!node.name.empty())
        raw = node.name.c_str();
    else if (node.inspectable)
        raw = node.inspectable->GetInspectorName();

    if (raw)
    {
        // GameObjectは名前をそのまま表示し、それ以外は表示名を整形
        if (dynamic_cast<GameObject*>(node.inspectable) != nullptr)
            return raw;
        return EditorGui::DisplayName(raw);
    }

    // 名前が取得できない場合は「名前なし」と表示
    return EditorGui::T("(unnamed)", "(名前なし)");
}

// 大文字・小文字を区別せず文字列を検索する -------------------
// text   : 検索対象の文字列
// pattern: 検索する文字列
// 戻り値 : patternがtextに含まれている場合はtrue
//----------------------------------------------------------
bool ContainsNoCase(const char* text, const char* pattern)
{
    // nullptrの場合は空文字列として扱う
    const std::string t = text ? text : "";
    const std::string p = pattern ? pattern : "";

    // 検索文字列が空の場合は一致とする
    if (p.empty())
        return true;

    // 文字列を小文字に変換するラムダ式
    auto lower = [](std::string s)
    {
        for (char& c : s)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };

    // 両方を小文字に変換して部分一致を検索
    return lower(t).find(lower(p)) != std::string::npos;
}
} // namespace

// Hierarchyに表示するルートノードを設定する -----------------
// roots: 新しく設定するルートノードの配列
//----------------------------------------------------------
void SceneHierarchy::SetRoots(std::vector<HierarchyNode> roots)
{
    // ルートノードを置き換える
    roots_ = std::move(roots);

    // 選択中のオブジェクトが新しいツリーに存在しない場合は選択を解除
    if (selected_ != nullptr && !Contains(roots_, selected_))
    {
        selected_ = nullptr;
    }
}

// ノード配列の中から指定した対象が存在するか再帰的に検索する ---
// nodes : 検索するノード配列
// target: 検索対象のインスペクターオブジェクト
// 戻り値: 対象が見つかった場合はtrue
//----------------------------------------------------------
bool SceneHierarchy::Contains(const std::vector<HierarchyNode>& nodes, const IEditorInspectable* target)
{
    // 各ノードとその子ノードを検索
    for (const HierarchyNode& node : nodes)
    {
        // 現在のノード、または子ノードに対象が存在するか確認
        if (node.inspectable == target || Contains(node.children, target))
            return true;
    }
    return false;
}


// ノードが検索フィルターに一致するか確認する -----------------
// node: 判定するノード
// 戻り値: ノード自身または子ノードが検索条件に一致する場合はtrue
//----------------------------------------------------------
bool SceneHierarchy::PassesFilter(const HierarchyNode& node) const
{
    // 検索文字列が空の場合はすべて表示
    if (filter_[0] == '\0')
        return true;

    // ノード名が検索文字列に一致する場合は表示
    if (ContainsNoCase(NodeLabel(node), filter_))
        return true;

    // 子ノードのいずれかが一致する場合も親ノードを表示
    for (const HierarchyNode& child : node.children)
    {
        if (PassesFilter(child))
            return true;
    }
    return false;
}

// Hierarchyウィンドウとノード一覧を描画する
void SceneHierarchy::Draw()
{
    // 言語が変わってもウィンドウIDを維持して表示
    if (!ImGui::Begin(EditorGui::T("Hierarchy###Hierarchy", "ヒエラルキー###Hierarchy")))
    {
        ImGui::End();
        return;
    }

    // 検索ボックスを表示
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##hierarchy_filter", EditorGui::T("Search...", "検索..."), filter_, sizeof(filter_));
    ImGui::Spacing();

    // ツリー部分にUnity風の行間や背景色を設定
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 3.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 18.0f);

    // ツリー領域の背景色と選択行の色を設定
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.09f, 0.10f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.17f, 0.36f, 0.53f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1.00f, 1.00f, 1.00f, 0.10f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.17f, 0.36f, 0.53f, 1.00f));

    // Hierarchyのツリー表示領域を開始
    if (ImGui::BeginChild("##hierarchy_tree", ImVec2(0, 0), false))
    {
        // 行番号をリセット
        row_index_ = 0;

        // すべてのルートノードを描画
        for (const HierarchyNode& node : roots_)
        {
            DrawNode(node, 0);
        }

        // 項目がない領域をクリックした場合は選択を解除
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
        {
            selected_ = nullptr;
        }
    }
    ImGui::EndChild();

    // 適用したスタイルを元に戻す
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(3);

    // Hierarchyウィンドウを終了
    ImGui::End();
}

// ノードの種類を判定する ------------------------------------
// node: 判定するノード
// 戻り値: Folder、GameObject、Systemのいずれか
//----------------------------------------------------------
SceneHierarchy::NodeKind SceneHierarchy::GetKind(const HierarchyNode& node)
{
    // インスペクター対象がない場合はフォルダーとして扱う
    if (node.inspectable == nullptr)
        return NodeKind::Folder;

    // GameObjectの場合
    if (dynamic_cast<GameObject*>(node.inspectable) != nullptr)
        return NodeKind::GameObject;

    // それ以外はシステムとして扱う
    return NodeKind::System;
}

// ノードの有効状態を取得する --------------------------------
// node: 判定するノード
// 戻り値: 有効な場合はtrue
//----------------------------------------------------------
bool SceneHierarchy::IsNodeActive(const HierarchyNode& node)
{
    // GameObjectの場合はActive状態を取得
    if (auto* object = dynamic_cast<GameObject*>(node.inspectable))
        return object->IsActive();

    // Componentの場合はEnabled状態を取得
    if (auto* component = dynamic_cast<Component*>(node.inspectable))
        return component->IsEnabled();

    // どちらにも該当しない場合は有効として扱う
    return true;
}

// ノードとその子ノードを再帰的に描画する ---------------------
// node : 描画するノード
// depth: Hierarchy内の階層の深さ
//----------------------------------------------------------
void SceneHierarchy::DrawNode(const HierarchyNode& node, int depth)
{
    // 検索条件に一致しないノードは描画しない
    if (!PassesFilter(node))
        return;

    // ノードの子要素、選択可否、検索状態、種類、有効状態を取得
    const bool has_children = !node.children.empty();
    const bool selectable = node.inspectable != nullptr;
    const bool filtering = filter_[0] != '\0';
    const NodeKind kind = GetKind(node);
    const bool active = IsNodeActive(node);

    // ツリーノードの基本表示設定
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding |
                               ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;

    // 子ノードがない場合はリーフノードとして扱う
    if (!has_children)
    {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    // 最上位のノードは初期状態で展開する
    else if (depth == 0)
    {
        flags |= ImGuiTreeNodeFlags_DefaultOpen;
    }

    // 現在のノードが選択中か確認
    const bool selected = selectable && selected_ == node.inspectable;
    if (selected)
    {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    // 検索中は子ノードを展開して一致した項目を表示
    if (filtering && has_children)
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }

    // 行ごとに交互の背景色を描画
    {
        const ImVec2 window_pos = ImGui::GetWindowPos();
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float row_h = ImGui::GetFrameHeight();

        // 奇数行に背景色を設定
        if ((row_index_ & 1) != 0)
        {
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(window_pos.x, cursor.y),
                                                      ImVec2(window_pos.x + ImGui::GetWindowWidth(), cursor.y + row_h),
                                                      IM_COL32(255, 255, 255, 9));
        }
        ++row_index_;
    }

    // ノードのアドレスではなく対象オブジェクトをIDとして設定
    // 毎フレームノードが再構築されても展開状態を維持する
    if (node.inspectable)
        ImGui::PushID(static_cast<const void*>(node.inspectable));
    else
        ImGui::PushID(NodeLabel(node));

    // ノード本体を描画（名前は後から色を指定して描画する）
    const bool opened = ImGui::TreeNodeEx("##node", flags);

    // ノード名を有効状態に応じた色で描画
    {
        const ImVec2 rect_min = ImGui::GetItemRectMin();
        const float x = rect_min.x + ImGui::GetTreeNodeToLabelSpacing();
        ImDrawList* draw = ImGui::GetWindowDrawList();

        // 通常は標準の文字色、無効なノードは無効状態用の文字色
        ImU32 text_color = ImGui::GetColorU32(ImGuiCol_Text);
        if (!active)
            text_color = ImGui::GetColorU32(ImGuiCol_TextDisabled);

        // ノード名を描画
        draw->AddText(ImVec2(x, rect_min.y + ImGui::GetStyle().FramePadding.y), text_color, NodeLabel(node));
    }

    // ノードがクリックされ、展開状態の切り替え操作でなければ選択する
    if (selectable && ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
    {
        selected_ = node.inspectable;
    }

    // ノードが展開されている場合は子ノードを再帰的に描画
    if (has_children && opened)
    {
        for (const HierarchyNode& child : node.children)
        {
            DrawNode(child, depth + 1);
        }

        ImGui::TreePop();
    }

    ImGui::PopID();
}

// 現在選択されているオブジェクトを取得する -------------------
// 戻り値: 選択中のインスペクター対象
//----------------------------------------------------------
IEditorInspectable* SceneHierarchy::GetSelected() const
{
    return selected_;
}

// 選択中のオブジェクトを設定する -------------------------------
// inspectable: 選択するインスペクター対象
//----------------------------------------------------------
void SceneHierarchy::SetSelected(IEditorInspectable* inspectable)
{
    selected_ = inspectable;
}
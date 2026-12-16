#include "inspector_panel.h"

#include "ieditor_inspectable.h"
#include "editor_gui.h"
#include "engine/object/game_object.h"

#include <imgui.h>

void InspectorPanel::Draw(IEditorInspectable* selected)
{
    // インスペクターウィンドウを開始
    if (!ImGui::Begin(EditorGui::T("Inspector###Inspector", "インスペクター###Inspector")))
    {
        // ウィンドウが閉じられている場合は終了
        ImGui::End();
        return;
    }

    // 選択対象がない場合は未選択と表示
    if (selected == nullptr)
    {
        ImGui::TextDisabled("%s", EditorGui::T("No selection", "未選択"));
        ImGui::End();
        return;
    }

    {
        EditorGui::InspectorStyle style;

        // 選択中のオブジェクトのインスペクター内容を描画
        // 有効状態、名前、Transform、すべてのコンポーネントを表示
        selected->DrawInspector();
    }

    // インスペクターウィンドウを終了
    ImGui::End();
}
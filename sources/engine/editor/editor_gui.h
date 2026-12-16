#ifndef EDITOR_GUI_H_
#define EDITOR_GUI_H_

// Unity-style widgets shared by the Inspector / Hierarchy.
// Header-only.
//
// Typical use inside DrawInspector():
//
//   EditorGui::Header("Settings");
//   EditorGui::Float("Speed", &speed_, 0.1f, 0.0f, 100.0f);
//   EditorGui::Vec3("Size", &size_);
//   EditorGui::Color("Tint", &color_.x);
//   EditorGui::Enum("Mode", &mode_, kModeNames);
//   EditorGui::ReadOnlyFloat("Pitch", pitch_, "%.1f deg");
//
// Every property row is "label (left column) | field (rest of the width)",
// the same layout as Unity's Inspector.

#include <imgui.h>
#include <DirectXMath.h>

#include <cctype>
#include <cstddef>
#include <cstdio>
#include <string>

#include "ieditor_inspectable.h"
#include "engine/system/utility/imgui_helper.h"

namespace EditorGui
{
    // Build-dependent language switch (Debug: English / Release: Japanese),
    // same rule as ImGuiHelper::L.
    constexpr const char* T(const char* en, const char* ja)
    {
        return ImGuiHelper::L(en, ja);
    }

    // ------------------------------------------------------------------
    // Style
    // ------------------------------------------------------------------

    // Scope that gives the Inspector its Unity look (dark input fields,
    // grey component headers, tighter rows). Declare it once at the top of
    // the Inspector window:
    //     EditorGui::InspectorStyle style;
    struct InspectorStyle
    {
        InspectorStyle()
        {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);

            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.09f, 0.09f, 0.10f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.14f, 0.14f, 0.16f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.18f, 0.18f, 0.20f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.24f, 0.24f, 0.26f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.30f, 0.30f, 0.33f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.27f, 0.27f, 0.30f, 1.00f));
        }

        ~InspectorStyle()
        {
            ImGui::PopStyleColor(6);
            ImGui::PopStyleVar(3);
        }

        InspectorStyle(const InspectorStyle&) = delete;
        InspectorStyle& operator=(const InspectorStyle&) = delete;
    };

    // ------------------------------------------------------------------
    // Names
    // ------------------------------------------------------------------

    // "BoxWaterQueryComponent" -> "Box Water Query" (Unity-like title).
    // Strings that already contain spaces or non-ASCII text are returned as is.
    // The returned pointer is valid until the next call.
    inline const char* DisplayName(const char* raw)
    {
        static thread_local std::string out;
        out = raw ? raw : "";

        // Drop a trailing "Component" ("CameraComponent", "Box Water Query Component")
        static const std::string kSuffix = "Component";
        if (out.size() > kSuffix.size() &&
            out.compare(out.size() - kSuffix.size(), kSuffix.size(), kSuffix) == 0)
        {
            out.erase(out.size() - kSuffix.size());
            while (!out.empty() && out.back() == ' ')
                out.pop_back();
        }

        for (unsigned char c : out)
        {
            if (c == ' ' || c >= 0x80)
                return out.c_str();
        }

        std::string spaced;
        for (size_t i = 0; i < out.size(); ++i)
        {
            const unsigned char c = static_cast<unsigned char>(out[i]);
            if (i > 0 && std::isupper(c))
            {
                const unsigned char prev = static_cast<unsigned char>(out[i - 1]);
                const bool next_lower =
                    i + 1 < out.size() &&
                    std::islower(static_cast<unsigned char>(out[i + 1]));

                if (std::islower(prev) || std::isdigit(prev) ||
                    (std::isupper(prev) && next_lower))
                {
                    spaced += ' ';
                }
            }
            spaced += static_cast<char>(c);
        }

        out = spaced;
        return out.c_str();
    }

    // ------------------------------------------------------------------
    // Layout
    // ------------------------------------------------------------------

    // Width of the label column (about 38% of the window, like Unity).
    inline float LabelColumnWidth()
    {
        float w = ImGui::GetWindowWidth() * 0.38f;
        if (w < 90.0f)
            w = 90.0f;
        if (w > 220.0f)
            w = 220.0f;
        return w;
    }

    // Draws "label" on the left (clipped, full text in a tooltip) and
    // positions the cursor for the field.
    inline void PropertyLabel(const char* label)
    {
        ImGui::AlignTextToFramePadding();

        const float width = LabelColumnWidth() - ImGui::GetStyle().ItemSpacing.x;
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float height =
            ImGui::GetTextLineHeight() + ImGui::GetStyle().FramePadding.y * 2.0f;

        ImGui::PushClipRect(pos, ImVec2(pos.x + width, pos.y + height), true);
        ImGui::TextUnformatted(label);
        ImGui::PopClipRect();

        if (ImGui::IsItemHovered() && ImGui::CalcTextSize(label).x > width)
            ImGui::SetTooltip("%s", label);

        ImGui::SameLine(LabelColumnWidth());
    }

    // Bold-ish section title inside a component (Unity's [Header]).
    inline void Header(const char* label)
    {
        ImGui::Spacing();
        ImGui::SeparatorText(label);
    }

    inline void Space(float height = 6.0f)
    {
        ImGui::Dummy(ImVec2(0.0f, height));
    }

    // Grey italic-ish hint line (e.g. "No editable properties").
    inline void HelpText(const char* text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }

    // ------------------------------------------------------------------
    // Simple properties
    // ------------------------------------------------------------------

    inline bool Checkbox(const char* label, bool* value)
    {
        ImGui::PushID(label);
        PropertyLabel(label);
        const bool changed = ImGui::Checkbox("##value", value);
        ImGui::PopID();
        return changed;
    }

    inline bool Float(
        const char* label, float* value, float speed = 0.1f,
        float min = 0.0f, float max = 0.0f, const char* format = "%.2f")
    {
        ImGui::PushID(label);
        PropertyLabel(label);
        ImGui::SetNextItemWidth(-1.0f);
        const bool changed =
            ImGui::DragFloat("##value", value, speed, min, max, format);
        ImGui::PopID();
        return changed;
    }

    inline bool Int(
        const char* label, int* value, float speed = 1.0f,
        int min = 0, int max = 0, const char* format = "%d")
    {
        ImGui::PushID(label);
        PropertyLabel(label);
        ImGui::SetNextItemWidth(-1.0f);
        const bool changed =
            ImGui::DragInt("##value", value, speed, min, max, format);
        ImGui::PopID();
        return changed;
    }

    inline bool Slider(
        const char* label, float* value, float min, float max,
        const char* format = "%.2f")
    {
        ImGui::PushID(label);
        PropertyLabel(label);
        ImGui::SetNextItemWidth(-1.0f);
        const bool changed =
            ImGui::SliderFloat("##value", value, min, max, format);
        ImGui::PopID();
        return changed;
    }

    inline bool SliderInt(
        const char* label, int* value, int min, int max,
        const char* format = "%d")
    {
        ImGui::PushID(label);
        PropertyLabel(label);
        ImGui::SetNextItemWidth(-1.0f);
        const bool changed =
            ImGui::SliderInt("##value", value, min, max, format);
        ImGui::PopID();
        return changed;
    }

    // Single-line text field. Edits a std::string (max 255 bytes).
    inline bool String(const char* label, std::string* value)
    {
        char buffer[256];
        std::snprintf(buffer, sizeof(buffer), "%s", value->c_str());

        ImGui::PushID(label);
        PropertyLabel(label);
        ImGui::SetNextItemWidth(-1.0f);
        const bool changed = ImGui::InputText("##value", buffer, sizeof(buffer));
        ImGui::PopID();

        if (changed)
            *value = buffer;
        return changed;
    }

    // Drop-down. `items` is an array of `count` strings; `current` is the index.
    inline bool Combo(
        const char* label, int* current, const char* const* items, int count)
    {
        ImGui::PushID(label);
        PropertyLabel(label);
        ImGui::SetNextItemWidth(-1.0f);
        const bool changed =
            ImGui::Combo("##value", current, items, count);
        ImGui::PopID();
        return changed;
    }

    // Drop-down for an enum whose values are 0..N-1.
    //   static const char* kNames[] = { "Sunny", "Rain" };
    //   EditorGui::Enum("Weather", &weather_, kNames);
    template <class E, size_t N>
    inline bool Enum(const char* label, E* value, const char* const (&names)[N])
    {
        int index = static_cast<int>(*value);
        if (!Combo(label, &index, names, static_cast<int>(N)))
            return false;

        *value = static_cast<E>(index);
        return true;
    }

    // Full-width button in the field column.
    inline bool Button(const char* label)
    {
        ImGui::PushID(label);
        PropertyLabel("");
        const bool pressed = ImGui::Button(label, ImVec2(-1.0f, 0.0f));
        ImGui::PopID();
        return pressed;
    }

    // ------------------------------------------------------------------
    // Vectors
    // ------------------------------------------------------------------

    namespace detail
    {
        // Row with 2..4 components, each with a colored axis tag.
        inline bool VecN(
            const char* label, float* v, int n, float speed, const char* format)
        {
            static const char* kAxis[4] = {"X", "Y", "Z", "W"};
            static const ImVec4 kColor[4] = {
                ImVec4(0.74f, 0.20f, 0.20f, 1.0f),
                ImVec4(0.33f, 0.62f, 0.20f, 1.0f),
                ImVec4(0.20f, 0.40f, 0.78f, 1.0f),
                ImVec4(0.45f, 0.45f, 0.48f, 1.0f),
            };

            bool changed = false;

            ImGui::PushID(label);
            PropertyLabel(label);

            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float tag_w = ImGui::GetFrameHeight();
            const float item_w =
                (ImGui::GetContentRegionAvail().x - spacing * (n - 1)) / n;

            for (int i = 0; i < n; ++i)
            {
                ImGui::PushID(i);

                // Tag (hover / active colors are identical so it does not
                // look clickable)
                ImGui::PushStyleColor(ImGuiCol_Button, kColor[i]);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColor[i]);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, kColor[i]);
                ImGui::Button(kAxis[i], ImVec2(tag_w, 0.0f));
                ImGui::PopStyleColor(3);

                ImGui::SameLine(0.0f, 0.0f);
                ImGui::SetNextItemWidth(item_w - tag_w);
                changed |= ImGui::DragFloat("##v", &v[i], speed, 0.0f, 0.0f, format);

                ImGui::PopID();

                if (i < n - 1)
                    ImGui::SameLine(0.0f, spacing);
            }

            ImGui::PopID();
            return changed;
        }
    }

    inline bool Vec2(
        const char* label, float v[2], float speed = 0.1f,
        const char* format = "%.2f")
    {
        return detail::VecN(label, v, 2, speed, format);
    }

    inline bool Vec2(
        const char* label, DirectX::XMFLOAT2* v, float speed = 0.1f,
        const char* format = "%.2f")
    {
        return detail::VecN(label, &v->x, 2, speed, format);
    }

    // Vector3 row with colored X / Y / Z tags (red / green / blue).
    inline bool Vec3(
        const char* label, float v[3], float speed = 0.1f,
        const char* format = "%.2f")
    {
        return detail::VecN(label, v, 3, speed, format);
    }

    inline bool Vec3(
        const char* label, DirectX::XMFLOAT3* v, float speed = 0.1f,
        const char* format = "%.2f")
    {
        return detail::VecN(label, &v->x, 3, speed, format);
    }

    inline bool Vec4(
        const char* label, float v[4], float speed = 0.1f,
        const char* format = "%.2f")
    {
        return detail::VecN(label, v, 4, speed, format);
    }

    inline bool Vec4(
        const char* label, DirectX::XMFLOAT4* v, float speed = 0.1f,
        const char* format = "%.2f")
    {
        return detail::VecN(label, &v->x, 4, speed, format);
    }

    // Edits radians (x, y, z) but shows degrees, like Unity.
    inline bool Vec3Rotation(const char* label, float radians[3])
    {
        float degrees[3] = {
            DirectX::XMConvertToDegrees(radians[0]),
            DirectX::XMConvertToDegrees(radians[1]),
            DirectX::XMConvertToDegrees(radians[2]),
        };

        if (!Vec3(label, degrees, 0.5f, "%.1f"))
            return false;

        for (int i = 0; i < 3; ++i)
            radians[i] = DirectX::XMConvertToRadians(degrees[i]);

        return true;
    }

    // ------------------------------------------------------------------
    // Color
    // ------------------------------------------------------------------

    // Full-width swatch; click opens a picker popup (like Unity's color field).
    inline bool Color(const char* label, float* rgba, bool has_alpha = true)
    {
        bool changed = false;

        ImGui::PushID(label);
        PropertyLabel(label);

        const ImVec4 color(
            rgba[0], rgba[1], rgba[2], has_alpha ? rgba[3] : 1.0f);

        const ImGuiColorEditFlags flags =
            ImGuiColorEditFlags_AlphaPreviewHalf |
            (has_alpha ? 0 : ImGuiColorEditFlags_NoAlpha);

        if (ImGui::ColorButton(
                "##swatch", color, flags,
                ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight())))
        {
            ImGui::OpenPopup("##picker");
        }

        if (ImGui::BeginPopup("##picker"))
        {
            changed = has_alpha ? ImGui::ColorPicker4("##pick", rgba, flags) : ImGui::ColorPicker3("##pick", rgba, flags);
            ImGui::EndPopup();
        }

        ImGui::PopID();
        return changed;
    }

    inline bool Color(const char* label, DirectX::XMFLOAT4* rgba)
    {
        return Color(label, &rgba->x, true);
    }

    inline bool Color(const char* label, DirectX::XMFLOAT3* rgb)
    {
        return Color(label, &rgb->x, false);
    }

    // ------------------------------------------------------------------
    // Read only (greyed out, like Unity's disabled fields)
    // ------------------------------------------------------------------

    inline void ReadOnlyText(const char* label, const char* text)
    {
        ImGui::PushID(label);
        PropertyLabel(label);
        ImGui::TextDisabled("%s", text);
        ImGui::PopID();
    }

    inline void ReadOnlyFloat(
        const char* label, float value, const char* format = "%.2f")
    {
        ImGui::PushID(label);
        PropertyLabel(label);
        ImGui::BeginDisabled();
        ImGui::Text(format, value);
        ImGui::EndDisabled();
        ImGui::PopID();
    }

    inline void ReadOnlyVec3(
        const char* label, const DirectX::XMFLOAT3& value,
        const char* format = "%.3f")
    {
        float copy[3] = {value.x, value.y, value.z};

        ImGui::BeginDisabled();
        Vec3(label, copy, 0.0f, format);
        ImGui::EndDisabled();
    }

    // "label | Valid" / "label | Invalid" in green / red.
    inline void Status(
        const char* label, bool ok, const char* ok_text, const char* ng_text)
    {
        ImGui::PushID(label);
        PropertyLabel(label);
        ImGui::TextColored(
            ok ? ImVec4(0.30f, 0.85f, 0.30f, 1.0f)
               : ImVec4(0.90f, 0.30f, 0.30f, 1.0f),
            "%s", ok ? ok_text : ng_text);
        ImGui::PopID();
    }

    // ------------------------------------------------------------------
    // Foldout inside a component
    // ------------------------------------------------------------------

    //   if (EditorGui::Foldout("Advanced")) { ...fields... EditorGui::EndFoldout(); }
    inline bool Foldout(const char* label, bool default_open = false)
    {
        return ImGui::TreeNodeEx(
            label,
            ImGuiTreeNodeFlags_SpanAvailWidth |
                (default_open ? ImGuiTreeNodeFlags_DefaultOpen : 0));
    }

    inline void EndFoldout()
    {
        ImGui::TreePop();
    }

    // ------------------------------------------------------------------
    // Component header
    // ------------------------------------------------------------------

    // Collapsible bar. Always pair with EndComponent():
    //   if (EditorGui::BeginComponent("Name", this, this)) { ...fields... }
    //   EditorGui::EndComponent();
    //
    // `menu_target` (optional):
    //  - GetEnabledFlag() != nullptr -> "[x] Title" enable checkbox
    //  - SupportsReset()             -> "..." button / right click "Reset"
    inline bool BeginComponent(
        const char* title, const void* id,
        IEditorInspectable* menu_target = nullptr, bool default_open = true)
    {
        ImGui::PushID(id);

        ImGui::Spacing();

        bool* enabled =
            menu_target != nullptr ? menu_target->GetEnabledFlag() : nullptr;

        // With an enable checkbox the title is drawn by hand next to it,
        // so the header itself gets an empty (hidden) label.
#if IMGUI_VERSION_NUM >= 18970
        ImGui::SetNextItemAllowOverlap();
#endif
        const bool open = ImGui::CollapsingHeader(
            enabled ? "##header" : title,
            default_open ? ImGuiTreeNodeFlags_DefaultOpen : 0);
#if IMGUI_VERSION_NUM < 18970
        ImGui::SetItemAllowOverlap();
#endif

        // Header rect / state, captured before any overlay item is drawn
        const ImVec2 rect_min = ImGui::GetItemRectMin();
        const ImVec2 rect_max = ImGui::GetItemRectMax();
        const bool right_clicked =
            ImGui::IsItemHovered() &&
            ImGui::IsMouseReleased(ImGuiMouseButton_Right);

        if (enabled != nullptr)
        {
            const ImGuiStyle& style = ImGui::GetStyle();
            const float frame_h = ImGui::GetFrameHeight();
            const ImVec2 next_cursor = ImGui::GetCursorScreenPos();

            const float check_x = rect_min.x + ImGui::GetTreeNodeToLabelSpacing();
            const float check_y = rect_min.y + ((rect_max.y - rect_min.y) - frame_h) * 0.5f;

            ImGui::SetCursorScreenPos(ImVec2(check_x, check_y));
            ImGui::Checkbox("##enabled", enabled);
            ImGui::SetCursorScreenPos(next_cursor);

            ImGui::GetWindowDrawList()->AddText(
                ImVec2(check_x + frame_h + style.ItemInnerSpacing.x,
                       rect_min.y + style.FramePadding.y),
                ImGui::GetColorU32(*enabled ? ImGuiCol_Text : ImGuiCol_TextDisabled),
                title);
        }

        if (menu_target != nullptr && menu_target->SupportsReset())
        {
            // "..." button at the right end of the header
            const float size = rect_max.y - rect_min.y;
            const ImVec2 next_cursor = ImGui::GetCursorScreenPos();

            ImGui::SetCursorScreenPos(ImVec2(rect_max.x - size, rect_min.y));
            const bool clicked = ImGui::InvisibleButton("##menu", ImVec2(size, size));
            const bool hovered = ImGui::IsItemHovered();

            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImU32 dot_color = ImGui::GetColorU32(
                hovered ? ImGuiCol_Text : ImGuiCol_TextDisabled);
            const ImVec2 center(
                rect_max.x - size * 0.5f, (rect_min.y + rect_max.y) * 0.5f);
            for (int i = -1; i <= 1; ++i)
            {
                draw->AddCircleFilled(
                    ImVec2(center.x, center.y + i * 4.0f), 1.5f, dot_color);
            }

            ImGui::SetCursorScreenPos(next_cursor);

            if (clicked || right_clicked)
                ImGui::OpenPopup("##component_menu");

            if (ImGui::BeginPopup("##component_menu"))
            {
                if (ImGui::MenuItem(ImGuiHelper::L("Reset", "リセット")))
                    menu_target->ResetInspector();
                ImGui::EndPopup();
            }
        }

        if (open)
            ImGui::Spacing();

        return open;
    }

    inline void EndComponent()
    {
        ImGui::Spacing();
        ImGui::PopID();
    }
}

#endif // !EDITOR_GUI_H_

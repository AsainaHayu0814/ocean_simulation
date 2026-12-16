#ifndef IMGUI_HELPER_H_
#define IMGUI_HELPER_H_

#include <imgui.h>
#include <d3d11.h>

namespace ImGuiHelper
{
// ---- GUI 用 ----
// ビルド構成で表示言語を切り替える（Debug: 英語 / Release: 日本語）
#ifdef _DEBUG
    constexpr const char* L(const char* en, const char* /*ja*/) { return en; }
#else
    constexpr const char* L(const char* /*en*/, const char* ja) { return ja; }
#endif

    inline void ShowTexture(
        const char* name,
        ID3D11ShaderResourceView* srv,
        const ImVec2& size = ImVec2(0, 0))
    {
        ImGui::BeginGroup();

        ImGui::TextUnformatted(name);

        if (srv)
        {
            ImGui::Image((ImTextureID)srv, size);
        }
        else
        {
            ImGui::Button("No Texture", size);
        }

        ImGui::EndGroup();
    }

    inline void ShowTextureFit(
        const char* name,
        ID3D11ShaderResourceView* srv)
    {
        float width = ImGui::GetContentRegionAvail().x;
        float height = width * 9.0f / 16.0f;

        ShowTexture(name, srv, {width, height});
    }

    inline void ShowTextureFit(
        ID3D11ShaderResourceView* srv)
    {
        float width = ImGui::GetContentRegionAvail().x;
        float height = width * 9.0f / 16.0f;

        if (srv)
        {
            ImGui::Image(
                (ImTextureID)srv,
                {width, height});
        }
    }
}
#endif // IMGUI_HELPER_H_

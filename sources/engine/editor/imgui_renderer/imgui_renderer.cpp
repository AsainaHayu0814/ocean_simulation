#ifdef USE_IMGUI
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#endif

#include "imgui_renderer.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
extern ImWchar glyph_ranges_japanese[];

namespace
{
    // Windows 標準フォントの探索先
    constexpr const char* kFontConsolas = "C:\\Windows\\Fonts\\consola.ttf";
    constexpr const char* kFontMeiryo = "C:\\Windows\\Fonts\\meiryo.ttc";

    bool FileExists(const char* path)
    {
        const DWORD attributes = GetFileAttributesA(path);
        return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
    }
}

#ifdef IMGUI_HAS_DOCK
namespace
{
    // Full-screen dockspace (central node is see-through so the 3D scene shows).
    // First run only: Hierarchy on the left, Inspector on the right,
    // GPU Profiler (bottom left) and Shader Manager (bottom right) underneath.
    // Once imgui.ini holds a layout, the user's layout is kept.
    void DrawDockSpace()
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();

        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);

        const ImGuiWindowFlags host_flags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBackground |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("##DockSpaceHost", nullptr, host_flags);
        ImGui::PopStyleVar(3);

#if _DEBUG
        const ImGuiID dockspace_id = ImGui::GetID("MainDockSpace_Debug");
#else
        const ImGuiID dockspace_id = ImGui::GetID("MainDockSpace_Release");
#endif

        if (ImGui::DockBuilderGetNode(dockspace_id) == nullptr)
        {
            ImGui::DockBuilderRemoveNode(dockspace_id);
            ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->WorkSize);

            ImGuiID center = dockspace_id;

            const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.20f, nullptr, &center);            
            const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.25f, nullptr, &center);            
            const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.25f, nullptr, &center);            

#if _DEBUG
            ImGui::DockBuilderDockWindow("###Hierarchy", left);
            ImGui::DockBuilderDockWindow("###Inspector", right);
            ImGui::DockBuilderDockWindow("###RenderSettings", right);
            ImGui::DockBuilderDockWindow("###ShaderManager", bottom);
            ImGui::DockBuilderDockWindow("###GPUProfiler", bottom);
#else
            ImGui::DockBuilderDockWindow("###Debug", right);
#endif

            ImGui::DockBuilderFinish(dockspace_id);
        }

        ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);        

        ImGui::End();
    }
}
#endif

void ImGuiRenderer::Initialize(HWND hwnd, ID3D11Device* device, ID3D11DeviceContext* dc)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();

#ifdef IMGUI_HAS_DOCK
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigDockingWithShift = false; // no Shift needed to dock
#endif

    // フォントが見つからない環境では ImGui 内蔵フォントにフォールバックする
    // (日本語は表示されないが、起動はできる)
    if (FileExists(kFontMeiryo))
    {
#if _DEBUG
        if (FileExists(kFontConsolas))
        {
            io.Fonts->AddFontFromFileTTF(kFontConsolas, 14.0f, nullptr, glyph_ranges_japanese);
            // consola has no Japanese glyphs: merge Meiryo so Japanese names display in Debug too
            ImFontConfig merge_config;
            merge_config.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(kFontMeiryo, 14.0f, &merge_config, glyph_ranges_japanese);
        }
        else
        {
            io.Fonts->AddFontFromFileTTF(kFontMeiryo, 14.0f, nullptr, glyph_ranges_japanese);
        }
#else
        io.Fonts->AddFontFromFileTTF(kFontMeiryo, 20.0f, nullptr, glyph_ranges_japanese);
#endif
    }
    else
    {
        io.Fonts->AddFontDefault();
    }

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(device, dc);
    ImGui::StyleColorsDark();

    ImGuiStyle& style = ImGui::GetStyle();

    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.02f, 0.06f, 0.10f, 0.6f);
    style.Colors[ImGuiCol_TitleBg] = ImVec4(0.00f, 0.20f, 0.35f, 1.00f);
    style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.00f, 0.35f, 0.55f, 1.00f);
    style.Colors[ImGuiCol_Header] = ImVec4(0.00f, 0.30f, 0.50f, 0.80f);
    style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.00f, 0.45f, 0.75f, 1.00f);
    style.Colors[ImGuiCol_Button] = ImVec4(0.00f, 0.35f, 0.55f, 0.80f);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.10f, 0.55f, 0.85f, 1.00f);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.00f, 0.25f, 0.45f, 1.00f);
}

void ImGuiRenderer::Finalize()
{
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
}

void ImGuiRenderer::NewFrame()
{
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

#ifdef IMGUI_HAS_DOCK
    DrawDockSpace();
#endif
}

void ImGuiRenderer::Render(ID3D11DeviceContext* context)
{
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    ImGuiIO& io = ImGui::GetIO();
}

LRESULT ImGuiRenderer::HandleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    return ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam);
}

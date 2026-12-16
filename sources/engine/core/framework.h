#ifndef FRAMEWORK_H_
#define FRAMEWORK_H_

#include <windows.h>
#include <tchar.h>
#include <sstream>
#include <memory>
#include <functional>
#include <wrl.h>

#include "engine/system/utility/misc.h"
#include "engine/scene/scene.h"
#include "high_resolution_timer.h"

#ifdef USE_IMGUI
#include "../imgui/imgui.h"
#include "../imgui/imgui_internal.h"
#include "../imgui/imgui_impl_dx11.h"
#include "../imgui/imgui_impl_win32.h"
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
extern ImWchar glyph_ranges_japanese[];
#endif

// Application constants

#ifdef _DEBUG
constexpr BOOL FULL_SCREEN = FALSE;
#else
constexpr BOOL FULL_SCREEN = TRUE;
#endif

constexpr LONG kScreenWidth = 1280;
constexpr LONG kScreenHeight = 720;

constexpr LPCWSTR APPLICATION_NAME = L"ocean_simulation";

class Framework
{
public:
    // 最初に表示するシーンを生成する関数 (アプリ側から渡す。engine は demo を知らない)
    using SceneFactory = std::function<std::unique_ptr<Scene>()>;

    Framework(HWND hwnd, SceneFactory create_initial_scene);
    ~Framework();

    Framework(const Framework&) = delete;
    Framework& operator=(const Framework&) = delete;
    Framework(Framework&&) noexcept = delete;
    Framework& operator=(Framework&&) noexcept = delete;

    int Run();
    LRESULT CALLBACK HandleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

private:
    void Update(float elapsed_time); // Elapsed seconds from last frame
    void Render(float elapsed_time); // Elapsed seconds from last frame
    void CalculateFrameStats();

    const HWND hwnd_;
    HDC hdc_;
    HighResolutionTimer timer_;

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> immediate_context_;
    uint32_t frames_ = 0;
    float elapsed_time_ = 0.0f;
};

#endif // FRAMEWORK_H_

#include <crtdbg.h>
#include <time.h>

#include "engine/core/framework.h"
#include "demo/scenes/ocean_scene/ocean_scene.h"

namespace
{
    // true : プライマリモニタ全体を使うボーダーレスフルスクリーン
    // false: kScreenWidth x kScreenHeight のウィンドウモード
    constexpr bool kBorderlessFullscreen = true;

    constexpr DWORD kWindowedStyle = WS_OVERLAPPEDWINDOW ^ WS_MAXIMIZEBOX ^ WS_THICKFRAME;

    LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
    {
        Framework* framework{reinterpret_cast<Framework*>(GetWindowLongPtr(hwnd, GWLP_USERDATA))};
        return framework ? framework->HandleMessage(hwnd, msg, wparam, lparam)
                         : DefWindowProc(hwnd, msg, wparam, lparam);
    }

    void RegisterWindowClass(HINSTANCE instance)
    {
        WNDCLASSEXW wcex{};
        wcex.cbSize = sizeof(WNDCLASSEX);
        wcex.style = CS_HREDRAW | CS_VREDRAW;
        wcex.lpfnWndProc = WindowProcedure;
        wcex.hInstance = instance;
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wcex.lpszClassName = APPLICATION_NAME;
        RegisterClassExW(&wcex);
    }

    HWND CreateMainWindow(HINSTANCE instance)
    {
        if (kBorderlessFullscreen)
        {
            MONITORINFO monitor_info{};
            monitor_info.cbSize = sizeof(monitor_info);
            GetMonitorInfo(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor_info);

            const RECT& rc = monitor_info.rcMonitor;
            return CreateWindowExW(
                0, APPLICATION_NAME, L"", WS_POPUP | WS_VISIBLE,
                rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                NULL, NULL, instance, NULL);
        }

        RECT rc{0, 0, kScreenWidth, kScreenHeight};
        AdjustWindowRect(&rc, kWindowedStyle, FALSE);
        return CreateWindowExW(
            0, APPLICATION_NAME, L"", kWindowedStyle | WS_VISIBLE,
            CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
            NULL, NULL, instance, NULL);
    }
}

int WINAPI WinMain(_In_ HINSTANCE instance, _In_opt_ HINSTANCE prev_instance, _In_ LPSTR cmd_line, _In_ int cmd_show)
{
    srand(static_cast<unsigned int>(time(nullptr)));

#if defined(DEBUG) | defined(_DEBUG)
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    RegisterWindowClass(instance);
    HWND hwnd = CreateMainWindow(instance);
    ShowWindow(hwnd, cmd_show);

    Framework framework(hwnd, [] { return std::make_unique<OceanScene>(); });
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&framework));
    return framework.Run();
}

#include "framework.h"

#include "graphics.h"
#include "engine/editor/imgui_renderer/imgui_renderer.h"

#include "engine/scene/scene_manager.h"

#include "engine/system/input/input.h"
#include "engine/system/input/mouse.h"

#include <memory>

#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"

// 垂直同期間隔設定
static const int sync_interval = 0;

/// コンストラクタ
Framework::Framework(HWND hwnd, SceneFactory create_initial_scene) : hwnd_(hwnd)
{
    // Input 初期化
    Input::Instance().Initialize(hwnd);

    // グラフィックス初期化
    Graphics::Instance().Initialize(hwnd);

    // メンバ初期化
    device_ = Graphics::Instance().GetDevice();
    immediate_context_ = Graphics::Instance().GetDeviceContext();

    // gpu_profiler_の初期化
    Graphics::Instance().GetGpuProfiler().Initialize(device_.Get(), immediate_context_.Get());

    // IMGUI初期化
    ImGuiRenderer::Initialize(hwnd, Graphics::Instance().GetDevice(), Graphics::Instance().GetDeviceContext());

    SceneManager::GetInstance().ChangeScene(create_initial_scene());
}

Framework::~Framework()
{
    SceneManager::GetInstance().Clear();

    ImGuiRenderer::Finalize();

    Graphics::Instance().Finalize();

    if (immediate_context_)
    {
        immediate_context_->ClearState();
        immediate_context_->Flush();
    }

    immediate_context_.Reset();

    device_.Reset();

    ReleaseDC(hwnd_, hdc_);
}

void Framework::Update(float elapsed_time /*Elapsed seconds from last frame*/)
{
    ID3D11DeviceContext* dc = Graphics::Instance().GetDeviceContext();

    // Input 更新処理
    Input::Instance().Update();

    // IMGUIフレーム開始処理
    ImGuiRenderer::NewFrame();

    SceneManager::GetInstance().Update(elapsed_time);

    SceneManager::GetInstance().DrawGUI();
}

void Framework::Render(float elapsed_time /*Elapsed seconds from last frame*/)
{
    ID3D11DeviceContext* dc = Graphics::Instance().GetDeviceContext();

    // 画面クリア
    Graphics::Instance().Clear(1, 0, 0, 1);

    // レンダーターゲット設定
    Graphics::Instance().BindRenderTargets();

    // 描画処理
    SceneManager::GetInstance().Render();

    ImGuiRenderer::Render(dc);

    // 画面表示
    Graphics::Instance().Present(sync_interval);
}

void Framework::CalculateFrameStats()
{
    if (++frames_, (timer_.TimeStamp() - elapsed_time_) >= 1.0f)
    {
        float fps = static_cast<float>(frames_);
        std::wostringstream outs;
        outs.precision(6);
        outs << APPLICATION_NAME << L" : FPS : " << fps << L" / " << L"Frame Time : " << 1000.0f / fps << L" (ms)";
        SetWindowTextW(hwnd_, outs.str().c_str());

        frames_ = 0;
        elapsed_time_ += 1.0f;
    }
}

int Framework::Run()
{
    MSG msg{};

    while (WM_QUIT != msg.message)
    {
        if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        else
        {
            timer_.Tick();
            CalculateFrameStats();

            Update(timer_.TimeInterval());
            Render(timer_.TimeInterval());
        }
    }

    return static_cast<int>(msg.wParam);
}

LRESULT Framework::HandleMessage(HWND hwnd, UINT msg, WPARAM w_param, LPARAM lparam)
{
    if (ImGuiRenderer::HandleMessage(hwnd, msg, w_param, lparam))
        return true;

    switch (msg)
    {
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc;
            hdc = BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            break;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            break;
        case WM_MOUSEWHEEL:
        {
            int delta = GET_WHEEL_DELTA_WPARAM(w_param);
            Input::Instance().GetMouse().SetWheel(delta);
            return 0;
        }
        case WM_CREATE:
            break;
        case WM_KEYDOWN:
        {
            if (w_param == VK_ESCAPE)
            {
                PostMessage(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
            break;
        }
        case WM_ENTERSIZEMOVE:
            // WM_EXITSIZEMOVE is sent when the user grabs the resize bars.
            timer_.Stop();
            break;
        case WM_EXITSIZEMOVE:
            // WM_EXITSIZEMOVE is sent when the user releases the resize bars.
            // Here we reset everything based on the new window dimensions.
            timer_.Start();
            break;

        case WM_SIZE:
        {
            RECT clientRect = {};
            GetClientRect(hwnd, &clientRect);
        }
        default:
            return DefWindowProc(hwnd, msg, w_param, lparam);
    }
    return 0;
}

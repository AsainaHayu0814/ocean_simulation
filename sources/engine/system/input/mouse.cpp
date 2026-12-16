#include "mouse.h"

static const int KeyMap[] =
    {
        VK_LBUTTON, // 左ボタン
        VK_MBUTTON, // 中ボタン
        VK_RBUTTON, // 右ボタン
};

Mouse::Mouse(HWND hwnd) : hwnd_(hwnd)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    screen_width_ = rc.right - rc.left;
    screen_height_ = rc.bottom - rc.top;
}

// 更新
void Mouse::Update()
{
    // スイッチ情報
    MouseButton newButtonState = 0;

    for (int i = 0; i < ARRAYSIZE(KeyMap); ++i)
    {
        if (::GetAsyncKeyState(KeyMap[i]) & 0x8000)
        {
            newButtonState |= (1 << i);
        }
    }

    // ホイール
    wheel_[1] = wheel_[0];
    wheel_[0] = 0;

    // ボタン情報更新
    button_state_[1] = button_state_[0]; // スイッチ履歴
    button_state_[0] = newButtonState;

    button_down_ = ~button_state_[1] & newButtonState; // 押した瞬間
    button_up_ = ~newButtonState & button_state_[1];   // 離した瞬間

    // カーソル位置の取得
    POINT cursor;
    ::GetCursorPos(&cursor);
    ::ScreenToClient(hwnd_, &cursor);

    // 画面のサイズを取得する。
    RECT rc;
    GetClientRect(hwnd_, &rc);
    UINT screenW = rc.right - rc.left;
    UINT screenH = rc.bottom - rc.top;
    UINT viewportW = screen_width_;
    UINT viewportH = screen_height_;

    // 画面補正
    position_x_[1] = position_x_[0];
    position_y_[1] = position_y_[0];
    position_x_[0] = (LONG)(cursor.x / static_cast<float>(viewportW) * static_cast<float>(screenW));
    position_y_[0] = (LONG)(cursor.y / static_cast<float>(viewportH) * static_cast<float>(screenH));
}

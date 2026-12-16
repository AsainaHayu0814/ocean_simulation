#ifndef INPUT_MOUSE_H_
#define INPUT_MOUSE_H_

#include <Windows.h>
#include <algorithm>
#include <DirectXMath.h>

using MouseButton = unsigned int;

class Mouse
{
public:
    static const MouseButton BTN_LEFT = (1 << 0);
    static const MouseButton BTN_MIDDLE = (1 << 1);
    static const MouseButton BTN_RIGHT = (1 << 2);

public:
    Mouse(HWND hWnd);
    ~Mouse() {}

    // 更新
    void Update();

    // ボタン入力状態の取得
    MouseButton GetButton() const { return button_state_[0]; }

    // ボタン押下状態の取得
    MouseButton GetButtonDown() const { return button_down_; }

    // ボタン押上状態の取得
    MouseButton GetButtonUp() const { return button_up_; }

    // ホイール値の設定
    void SetWheel(int wheel) { this->wheel_[0] += wheel; }

    // ホイール値の取得
    int GetWheel() const { return wheel_[1]; }

    // マウスカーソルX座標取得
    int GetPositionX() const { return position_x_[0]; }

    // マウスカーソルY座標取得
    int GetPositionY() const { return position_y_[0]; }

    // 前回のマウスカーソルX座標取得
    int GetOldPositionX() const { return position_x_[1]; }

    // 前回のマウスカーソルY座標取得
    int GetOldPositionY() const { return position_y_[1]; }

    // スクリーン幅設定
    void SetScreenWidth(int width) { screen_width_ = width; }

    // スクリーン高さ設定
    void SetScreenHeight(int height) { screen_height_ = height; }

    // スクリーン幅取得
    int GetScreenWidth() const { return screen_width_; }

    // スクリーン高さ取得
    int GetScreenHeight() const { return screen_height_; }

    /**
    * @brief マウスが使われているか
    *
    * マウスは常に反応するが、マウスが実際に使われているのかどうかを
    * 調べる関数です
    *
    * @return true : 使用中 | false : 未使用
    **/
    bool GetIsActive()
    {
        bool use_mouse;
        DirectX::XMINT2 curr_mouse_pos = {position_x_[0], position_y_[0]};
        DirectX::XMINT2 prev_mouse_pos = {position_x_[1], position_y_[1]};
        DirectX::XMINT2 mouse_delta = {curr_mouse_pos.x - prev_mouse_pos.x, curr_mouse_pos.y - prev_mouse_pos.y};
        use_mouse = std::abs(mouse_delta.x) || std::abs(mouse_delta.y);

        return use_mouse;
    }

private:
    MouseButton button_state_[2] = {0};
    MouseButton button_down_ = 0;
    MouseButton button_up_ = 0;
    int position_x_[2];
    int position_y_[2];
    int wheel_[2];
    int screen_width_ = 0;
    int screen_height_ = 0;
    HWND hwnd_ = nullptr;
};

#endif // INPUT_MOUSE_H_

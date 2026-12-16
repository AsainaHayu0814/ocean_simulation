#include "input.h"

#include "mouse.h"
#include "keyboard.h"

Input::Input()
{
}

Input::~Input()
{
}

// 初期化
void Input::Initialize(HWND hwnd)
{
    mouse_ = std::make_unique<Mouse>(hwnd);
    keyboard_ = std::make_unique<Keyboard>();
}

// 更新処理
void Input::Update()
{
    mouse_->Update();
    keyboard_->Update();
}

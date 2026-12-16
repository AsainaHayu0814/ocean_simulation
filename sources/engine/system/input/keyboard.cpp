#include "keyboard.h"

void Keyboard::Update()
{
    prev_states_ = current_states_;

    bool active = false;

    for (int key = 0; key < 256; key++)
    {
        SHORT state = GetAsyncKeyState(key);
        current_states_[key] = (state & 0x8000) != 0;

        // 前フレームと違う → 何かしら操作があった
        if (current_states_[key] != prev_states_[key])
        {
            active = true;
        }
    }

    use_keyboard_ = active;
}

bool Keyboard::GetKey(int key) const
{
    return current_states_[key];
}

bool Keyboard::GetKeyDown(int key) const
{
    return (current_states_[key] && !prev_states_[key]);
}

bool Keyboard::GetKeyUp(int key) const
{
    return (!current_states_[key] && prev_states_[key]);
}

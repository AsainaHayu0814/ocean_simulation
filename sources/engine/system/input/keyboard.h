#ifndef INPUT_KEYBOARD_H_
#define INPUT_KEYBOARD_H_

#include <windows.h>
#include <array>

class Keyboard
{
public:
    Keyboard() = default;
    void Update();

    bool GetKey(int key) const;     // 押されている
    bool GetKeyDown(int key) const; // 押された瞬間
    bool GetKeyUp(int key) const;   // 離された瞬間

    bool GetIsActive() const { return use_keyboard_; }

private:
    std::array<bool, 256> current_states_{};
    std::array<bool, 256> prev_states_{};

    bool use_keyboard_ = false;
};

#endif // INPUT_KEYBOARD_H_

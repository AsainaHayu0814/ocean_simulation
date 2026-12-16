#ifndef INPUT_H_
#define INPUT_H_

#include <memory>
#include <Windows.h>

class Mouse;
class Keyboard;

class Input
{
public:
    Input();
    ~Input();

    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;

    static Input& Instance()
    {
        static Input instance;
        return instance;
    }

    void Initialize(HWND hwnd);
    void Update();

public:
    Mouse& GetMouse() { return *mouse_; }
    Keyboard& GetKeyboard() { return *keyboard_; }

    bool GetIsActiveMouse() const { return is_active_mouse; }
    bool GetIsKeybordActive() const { return is_active_keyborad; };

private:
    std::unique_ptr<Mouse> mouse_;
    std::unique_ptr<Keyboard> keyboard_;

    inline static bool is_active_mouse = false;
    inline static bool is_active_keyborad = false;
};

#endif // INPUT_H_

#ifndef IEDITOR_INSPECTABLE_H_
#define IEDITOR_INSPECTABLE_H_

class IEditorInspectable
{
public:
    virtual ~IEditorInspectable() = default;

    virtual const char* GetInspectorName() const = 0;
    virtual void DrawInspector() = 0;
    virtual void DrawDemoGUI() {};

    // Optional: when SupportsReset() returns true the component header gets
    // a Unity-style "..." menu (also on right click) with a "Reset" entry
    // that calls ResetInspector().
    virtual bool SupportsReset() const { return false; }
    virtual void ResetInspector() {}

    // Optional: when non-null the component header gets an enable checkbox
    // (Unity's "[x] Component") bound to this flag.
    virtual bool* GetEnabledFlag() { return nullptr; }
};

#endif

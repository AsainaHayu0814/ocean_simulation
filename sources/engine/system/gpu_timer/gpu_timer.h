#ifndef GPU_TIMER_H
#define GPU_TIMER_H

#include <string>
#include <unordered_map>
#include <vector>
#include <memory>

#define GPU_CONCAT_IMPL(x, y) x##y
#define GPU_CONCAT(x, y) GPU_CONCAT_IMPL(x, y)

#define GPU_EVENT(PROFILER, NAME)   \
    [[maybe_unused]] ScopedGPUEvent \
    GPU_CONCAT(_gpu_scope_, __LINE__)((PROFILER), (NAME))

#include <d3d11.h>
#include <wrl/client.h>

#include "engine/editor/ieditor_inspectable.h"

class GPUTimer
{
public:
    void Initialize(ID3D11Device* device);

    void Begin(ID3D11DeviceContext* dc);
    void End(ID3D11DeviceContext* dc);

    bool Resolve(ID3D11DeviceContext* dc);

    float GetTimeMs() const { return gpu_time_ms_; }

private:
    Microsoft::WRL::ComPtr<ID3D11Query> disjoint_;
    Microsoft::WRL::ComPtr<ID3D11Query> start_;
    Microsoft::WRL::ComPtr<ID3D11Query> end_;

    float gpu_time_ms_ = 0.0f;

    bool running_ = false;
    bool pending_ = false;
};

template <size_t N>
class HistoryBuffer
{
public:
    void Push(float value)
    {
        values_[offset_] = value;
        offset_ = (offset_ + 1) % N;
    }

    const float* Data() const
    {
        return values_;
    }

    int Size() const
    {
        return static_cast<int>(N);
    }

    int Offset() const
    {
        return offset_;
    }

private:
    float values_[N]{};
    int offset_ = 0;
};

class GPUProfiler : public IEditorInspectable
{
public:
    struct EventKey
    {
        uint32_t parent = UINT32_MAX;
        std::string name;

        bool operator==(const EventKey& rhs) const
        {
            return parent == rhs.parent &&
                   name == rhs.name;
        }
    };

    struct EventKeyHash
    {
        size_t operator()(const EventKey& key) const
        {
            const size_t h1 = std::hash<uint32_t>{}(key.parent);
            const size_t h2 = std::hash<std::string>{}(key.name);
            return h1 ^ (h2 << 1);
        }
    };

    struct GpuProfileEventData
    {
        std::string name;

        uint32_t parent = UINT32_MAX;
        std::vector<uint32_t> children;

        GPUTimer timer;

        HistoryBuffer<120> history;
        float gpu_time_ms = 0.0f;
        uint32_t call_count = 0;
    };

public:
    GPUProfiler() = default;
    ~GPUProfiler();

    void Initialize(ID3D11Device* device, ID3D11DeviceContext* immediate_context);
    void Finalize();

    void BeginFrame();
    void EndFrame();

    uint32_t BeginEvent(const char* name);

    void BeginEvent(uint32_t id);
    void EndEvent(uint32_t id);

    void Resolve();

    const char* GetInspectorName() const override
    {
        return "GPU Profiler";
    }
    void DrawInspector() override;

    void DrawDemoGUI() override;

public:
    void SetEnabled(bool enabled) { enabled_ = enabled; }
    bool IsEnabled() const { return enabled_; }

private:
    void DrawEventTable();
    void DrawEventDetail(float graph_max_height);

    void DrawEventTree(uint32_t id);

    uint32_t GetOrCreateEvent(uint32_t parent, const char* name);

    float GetTimeMs(uint32_t id) const;

private:
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> immediate_context_;

    std::unordered_map<EventKey, uint32_t, EventKeyHash> event_map_;
    std::vector<GpuProfileEventData> events_;
    std::vector<uint32_t> event_stack_;
    uint32_t frame_event_id_ = 0;
    uint32_t selected_event_ = UINT32_MAX;

    bool enabled_ = true;
};

class ScopedGPUEvent
{
public:
    ScopedGPUEvent(GPUProfiler& profiler, const char* event_name) : profiler_(profiler)
    {
        event_id_ = profiler_.BeginEvent(event_name);
    }

    ~ScopedGPUEvent()
    {
        profiler_.EndEvent(event_id_);
    }

private:
    GPUProfiler& profiler_;
    uint32_t event_id_;
};

#endif // !GPU_TIMER_H

#include "gpu_timer.h"

#include <d3d11.h>
#include <imgui.h>
#include <algorithm>

#include "engine/system/utility/imgui_helper.h"

using namespace ImGuiHelper;

void GPUTimer::Initialize(ID3D11Device* device)
{
    D3D11_QUERY_DESC desc{};

    desc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
    device->CreateQuery(&desc, disjoint_.GetAddressOf());

    desc.Query = D3D11_QUERY_TIMESTAMP;

    device->CreateQuery(&desc, start_.GetAddressOf());

    device->CreateQuery(&desc, end_.GetAddressOf());
}

void GPUTimer::Begin(ID3D11DeviceContext* dc)
{
    // 前回Queryが未解決なら再利用しない
    if (pending_)
        return;

    dc->Begin(disjoint_.Get());
    dc->End(start_.Get());

    running_ = true;
}

void GPUTimer::End(ID3D11DeviceContext* dc)
{
    if (!running_)
        return;

    dc->End(end_.Get());
    dc->End(disjoint_.Get());

    running_ = false;
    pending_ = true;
}

bool GPUTimer::Resolve(ID3D11DeviceContext* dc)
{
    if (!pending_)
        return false;

    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint_data{};

    if (dc->GetData(disjoint_.Get(), &disjoint_data, sizeof(disjoint_data), 0) != S_OK)
        return false;

    UINT64 start = 0;
    if (dc->GetData(start_.Get(), &start, sizeof(start), 0) != S_OK)
        return false;

    UINT64 end = 0;
    if (dc->GetData(end_.Get(), &end, sizeof(end), 0) != S_OK)
        return false;

    if (!disjoint_data.Disjoint)
    {
        gpu_time_ms_ = static_cast<float>((double)(end - start) / (double)disjoint_data.Frequency * 1000.0);
    }

    pending_ = false;

    return true;
}

GPUProfiler::~GPUProfiler()
{
}

void GPUProfiler::Initialize(ID3D11Device* device, ID3D11DeviceContext* immediate_context)
{
    device_ = device;
    immediate_context_ = immediate_context;

    frame_event_id_ = GetOrCreateEvent(UINT32_MAX, "Frame");

    selected_event_ = frame_event_id_;
}

void GPUProfiler::Finalize()
{
    events_.clear();
    event_stack_.clear();
    event_map_.clear();

    immediate_context_.Reset();
    device_.Reset();
}

void GPUProfiler::BeginFrame()
{
    if (!enabled_)
        return;

    event_stack_.clear();

    for (auto& event : events_)
    {
        event.call_count = 0;
    }

    BeginEvent(frame_event_id_);
}

void GPUProfiler::EndFrame()
{
    if (!enabled_)
        return;

    EndEvent(frame_event_id_);

    event_stack_.clear();

    Resolve();
}

uint32_t GPUProfiler::BeginEvent(const char* name)
{
    if (!enabled_)
    {
        return UINT32_MAX;
    }

    uint32_t parent =
        event_stack_.empty()
            ? UINT32_MAX
            : event_stack_.back();

    uint32_t id =
        GetOrCreateEvent(
            parent,
            name);

    BeginEvent(id);

    return id;
}

void GPUProfiler::BeginEvent(uint32_t id)
{
    if (!enabled_)
        return;

    if (id >= events_.size())
        return;

    auto& evt = events_[id];

    if (!event_stack_.empty())
    {
        uint32_t parent = event_stack_.back();

        evt.parent = parent;

        auto& parent_evt = events_[parent];

        if (std::find(
                parent_evt.children.begin(),
                parent_evt.children.end(), id) == parent_evt.children.end())
        {
            parent_evt.children.push_back(id);
        }
    }

    event_stack_.push_back(id);

    ++evt.call_count;

    evt.timer.Begin(immediate_context_.Get());
}

void GPUProfiler::EndEvent(uint32_t id)
{
    if (!enabled_)
        return;

    if (id == UINT32_MAX)
        return;

    if (id >= events_.size())
        return;

    events_[id].timer.End(immediate_context_.Get());

    if (!event_stack_.empty())
    {
        event_stack_.pop_back();
    }
}

void GPUProfiler::Resolve()
{
    if (!enabled_)
        return;

    for (auto& event : events_)
    {
        if (event.timer.Resolve(immediate_context_.Get()))
        {
            event.gpu_time_ms = event.timer.GetTimeMs();

            event.history.Push(event.gpu_time_ms);
        }
    }
}

void GPUProfiler::DrawInspector()
{
    if (!enabled_)
        return;

    if (ImGui::Begin("GPU Profiler###GPUProfiler"))
    {
        ImGui::BeginChild("EventTree", ImVec2(500.0f, 0), true);
        DrawEventTable();
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("EventDetail", ImVec2(0, 0), true);
        DrawEventDetail(300.0f);
        ImGui::EndChild();
    }

    ImGui::End();
}

void GPUProfiler::DrawDemoGUI()
{
    if (!enabled_)
        return;

    const float table_height = ImGui::GetContentRegionAvail().y * 0.45f;

    // 上段：イベント一覧
    ImGui::BeginChild("DemoEventTree", ImVec2(0, table_height), true);
    DrawEventTable();
    ImGui::EndChild();

    // 下段：詳細・グラフ
    ImGui::BeginChild("DemoEventDetail", ImVec2(0, 0), true);
    DrawEventDetail(250.0f);
    ImGui::EndChild();
}

void GPUProfiler::DrawEventTable()
{
    if (ImGui::BeginTable(
            "GpuProfilerTable",
            5,
            ImGuiTableFlags_RowBg |
                ImGuiTableFlags_BordersInnerV))
    {
        ImGui::TableSetupColumn("Event", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, 80.0f);
        ImGui::TableSetupColumn("Frame", ImGuiTableColumnFlags_WidthFixed, 60.0f);
        ImGui::TableSetupColumn("Local", ImGuiTableColumnFlags_WidthFixed, 60.0f);
        ImGui::TableSetupColumn("Calls", ImGuiTableColumnFlags_WidthFixed, 50.0f);

        ImGui::TableHeadersRow();

        ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 12.0f);
        DrawEventTree(frame_event_id_);
        ImGui::PopStyleVar();

        ImGui::EndTable();
    }
}

void GPUProfiler::DrawEventDetail(float graph_max_height)
{
    if (selected_event_ >= events_.size())
    {
        ImGui::TextDisabled("Select an event to view details.");
        return;
    }

    auto& evt = events_[selected_event_];

    const ImGuiIO& io = ImGui::GetIO();
    const float fps = io.Framerate;
    const float frame_time = fps > 0.0f ? 1000.0f / fps : 0.0f;

    ImGui::Text("%s", evt.name.c_str());
    ImGui::Separator();

    ImGui::Text("FPS : %.1f", fps);
    ImGui::Text("%s : %.3f ms",
                L("Frame Time", "フレーム時間"),
                frame_time);

    ImGui::Separator();

    ImGui::Text("GPU Time : %.3f ms", evt.gpu_time_ms);
    ImGui::Text("Calls    : %u", evt.call_count);

    ImGui::Spacing();

    if (evt.history.Size() == 0)
    {
        ImGui::TextDisabled("No history available.");
        return;
    }

    const float* values = evt.history.Data();
    float max_value = 0.1f;

    for (int i = 0; i < evt.history.Size(); ++i)
    {
        max_value = std::max(max_value, values[i]);
    }

    max_value *= 1.1f;

    ImGui::Text("Max : %.3f ms", max_value / 1.1f);

    const float width = ImGui::GetContentRegionAvail().x;
    const float height = std::clamp(
        ImGui::GetContentRegionAvail().y,
        120.0f,
        graph_max_height);

    ImGui::PlotLines(
        "##History",
        values,
        evt.history.Size(),
        evt.history.Offset(),
        nullptr,
        0.0f,
        max_value,
        ImVec2(width, height));
}
void GPUProfiler::DrawEventTree(uint32_t id)
{
    auto& evt = events_[id];

    float frame_percent = 100.0f;
    float local_percent = 100.0f;

    const auto& frame = events_[frame_event_id_];

    if (frame.gpu_time_ms > 0.0001f)
    {
        frame_percent = std::clamp(evt.gpu_time_ms / frame.gpu_time_ms * 100.0f, 0.0f, 100.0f);
    }

    if (evt.parent != UINT32_MAX)
    {
        const auto& parent = events_[evt.parent];

        if (parent.gpu_time_ms > 0.0001f)
        {
            local_percent = std::clamp(evt.gpu_time_ms / parent.gpu_time_ms * 100.0f, 0.0f, 100.0f);
        }
    }

    ImGui::PushID(static_cast<int>(id));

    ImGui::TableNextRow();

    //----------------------------------------
    // Heat Map + Time Color
    //----------------------------------------

    ImVec4 time_color = ImGui::GetStyleColorVec4(ImGuiCol_Text);

    if (selected_event_ != id)
    {
        ImU32 bg = 0;

        if (frame_percent >= 25.0f)
        {
            bg = IM_COL32(255, 80, 80, 70);
            time_color = ImVec4(1.0f, 0.45f, 0.45f, 1.0f);
        }
        else if (frame_percent >= 10.0f)
        {
            bg = IM_COL32(255, 80, 80, 50);
            time_color = ImVec4(1.0f, 0.65f, 0.65f, 1.0f);
        }
        else if (frame_percent >= 5.0f)
        {
            bg = IM_COL32(255, 80, 80, 25);
        }

        if (bg != 0)
        {
            ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, bg);
        }
    }

    //----------------------------------------
    // Event
    //----------------------------------------

    ImGui::TableSetColumnIndex(0);

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAllColumns;

    if (evt.children.empty())
    {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }

    if (selected_event_ == id)
    {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    bool open = ImGui::TreeNodeEx((void*)(intptr_t)id, flags, "%s", evt.name.c_str());

    if (ImGui::IsItemClicked())
    {
        selected_event_ = id;
    }

    //----------------------------------------
    // Time
    //----------------------------------------

    ImGui::TableSetColumnIndex(1);
    ImGui::TextColored(time_color, "%7.3f ms", evt.gpu_time_ms);

    //----------------------------------------
    // Frame %
    //----------------------------------------

    ImGui::TableSetColumnIndex(2);
    ImGui::Text("%5.1f%%", frame_percent);

    //----------------------------------------
    // Local %
    //----------------------------------------

    ImGui::TableSetColumnIndex(3);

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.65f, 0.65f, 0.65f, 1.0f));
    ImGui::Text("%5.1f%%", local_percent);
    ImGui::PopStyleColor();

    //----------------------------------------
    // Calls
    //----------------------------------------

    ImGui::TableSetColumnIndex(4);
    ImGui::Text("%2u", evt.call_count);

    //----------------------------------------
    // Children
    //----------------------------------------

    if (open)
    {
        for (uint32_t child : evt.children)
        {
            DrawEventTree(child);
        }

        ImGui::TreePop();
    }

    ImGui::PopID();
}

uint32_t GPUProfiler::GetOrCreateEvent(uint32_t parent, const char* name)
{
    EventKey key{
        parent,
        name};

    auto it = event_map_.find(key);

    if (it != event_map_.end())
    {
        return it->second;
    }

    uint32_t id =
        static_cast<uint32_t>(events_.size());

    events_.emplace_back();

    auto& evt = events_.back();

    evt.name = name;
    evt.parent = parent;

    evt.timer.Initialize(device_.Get());

    event_map_.emplace(key, id);

    if (parent != UINT32_MAX)
    {
        auto& parent_evt = events_[parent];

        parent_evt.children.push_back(id);
    }

    return id;
}

float GPUProfiler::GetTimeMs(uint32_t id) const
{
    if (id >= events_.size())
        return 0.0f;

    return events_[id].gpu_time_ms;
}

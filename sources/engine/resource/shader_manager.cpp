#include "shader_manager.h"

#include <d3dcompiler.h>
#include <imgui.h>

#include <cassert>
#include <fstream>
#include <regex>
#include <string>
#include <system_error>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

namespace
{
constexpr const char* kEntryPoint = "main";
constexpr auto kCheckInterval = std::chrono::milliseconds(500);

void Log(const std::string& message)
{
    OutputDebugStringA(message.c_str());
}

// シェーダー種別に対応するShader Model 5.0のプロファイルを取得する
const char* TargetProfile(ShaderManager::Type type)
{
    switch (type)
    {
    case ShaderManager::Type::VS:
        return "vs_5_0";
    case ShaderManager::Type::PS:
        return "ps_5_0";
    case ShaderManager::Type::GS:
        return "gs_5_0";
    case ShaderManager::Type::CS:
        return "cs_5_0";
    case ShaderManager::Type::HS:
        return "hs_5_0";
    case ShaderManager::Type::DS:
        return "ds_5_0";
    }
    return nullptr;
}

// #include "..." を再帰的に辿って実在するファイルを out に追加する
void CollectIncludesRecursive(const fs::path& file, std::unordered_set<std::string>& visited,
                              std::vector<fs::path>& out)
{
    std::error_code ec;

    fs::path normalized = fs::weakly_canonical(file, ec);
    if (ec)
    {
        normalized = file.lexically_normal();
    }

    if (!visited.insert(normalized.generic_string()).second)
        return; // 訪問済み (循環 include 対策)

    if (!fs::exists(normalized, ec))
        return;

    out.push_back(normalized);

    std::ifstream ifs(normalized);
    if (!ifs)
        return;

    // 中身に )" を含むので raw 文字列には区切り文字(re)が必要
    static const std::regex include_regex(R"re(^\s*#\s*include\s*"([^"]+)")re");

    std::string line;
    std::smatch match;
    while (std::getline(ifs, line))
    {
        if (std::regex_search(line, match, include_regex))
        {
            CollectIncludesRecursive(normalized.parent_path() / match[1].str(), visited, out);
        }
    }
}

//--------------------------------------------------
// input layout
//--------------------------------------------------

// 各頂点バッファの入力形式を定義する
const D3D11_INPUT_ELEMENT_DESC kSkinnedLayout[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 2, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 3, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 4, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"JOINTS", 0, DXGI_FORMAT_R16G16B16A16_UINT, 5, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"WEIGHTS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 6, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
};

const D3D11_INPUT_ELEMENT_DESC kStaticLayout[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 2, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 3, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 4, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
};

const D3D11_INPUT_ELEMENT_DESC kShapeRendererLayout[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0},
};

const D3D11_INPUT_ELEMENT_DESC kSkyBoxLayout[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0},
};

const D3D11_INPUT_ELEMENT_DESC kOceanLayout[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
};

// 頂点データに加えて、インスタンスごとのワールド行列とLOD情報を受け取る
const D3D11_INPUT_ELEMENT_DESC kOceanInstanceLayout[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},

    {"INSTANCE_WORLD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1},
    {"INSTANCE_WORLD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1},
    {"INSTANCE_WORLD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1},
    {"INSTANCE_WORLD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 48, D3D11_INPUT_PER_INSTANCE_DATA, 1},

    {"INSTANCE_LOD", 0, DXGI_FORMAT_R32_UINT, 1, 64, D3D11_INPUT_PER_INSTANCE_DATA, 1},
};

//--------------------------------------------------
// GUI text (Debug: English / Release: Japanese)
//--------------------------------------------------

struct GuiText
{
    const char* title;
    const char* reload_all;
    const char* show_unchanged;
    const char* shader_count;
    const char* list_name;
    const char* shader_col;
    const char* changed_col;
    const char* action_col;
    const char* status_col;
    const char* reload_btn;

    const char* status_loaded;
    const char* status_no_change;
    const char* status_success;
    const char* status_compile_error;
    const char* status_create_failed;
};

#if _DEBUG
constexpr GuiText kGuiText = {
    "Shader Hot Reload", "Reload All",    "Show Unchanged", "%zu shaders", "Shaders", "Shader",
    "Changed",           "Action",        "Status",         "Reload",      "Loaded",  "No Change",
    "Success",           "Compile Error", "Create Failed",
};
#else
constexpr GuiText kGuiText = {
    "シェーダーホットリロード",
    "すべて再読み込み",
    "未変更も表示",
    "%zu 個のシェーダー",
    "シェーダー一覧",
    "シェーダー",
    "変更ファイル",
    "操作",
    "状態",
    "再読込",
    "読込済み",
    "変更なし",
    "成功",
    "コンパイルエラー",
    "作成失敗",
};
#endif
} // namespace

//==================================================
// lifetime
//==================================================

ShaderManager::ShaderManager(ID3D11Device* device, ID3D11DeviceContext* immediate_context)
    : device_(device), immediate_context_(immediate_context), shader_source_dir_("./sources/shader/"),
      shader_binary_dir_("./resources/shaders/"), last_check_(std::chrono::steady_clock::now())
{
}

bool ShaderManager::Initialize()
{
    // 既存データを初期化してから、登録済みシェーダーを読み込む
    Clear();
    failed_shaders_.clear();

    if (!RegisterAll())
    {
        Log("[ShaderManager] Shader registration failed.\n");

        for (const auto& name : failed_shaders_)
        {
            Log("  Failed Shader: " + name + "\n");
        }

        Clear();
        return false;
    }

    Log("[ShaderManager] Initialize succeeded.\n");
    return true;
}

void ShaderManager::Clear()
{
    shaders_.clear(); // ComPtr が解放される
    registration_order_.clear();
}

//==================================================
// registration
//==================================================

bool ShaderManager::RegisterAll()
{
    bool success = true;

    // 失敗しても残りを登録し続け、失敗一覧をまとめて出す
    auto reg = [&](const char* name, Type type, std::span<const D3D11_INPUT_ELEMENT_DESC> layout = {})
    { success = Register(name, type, layout) && success; };

    // 使用するシェーダーを機能ごとに登録する
    // gltf mesh
    reg("gltf_model_skinned_batch_vs", Type::VS, kSkinnedLayout);
    reg("gltf_model_static_batch_vs", Type::VS, kStaticLayout);
    reg("gltf_model_ps", Type::PS);

    // shadow
    reg("cascaded_shadow_skinned_batch_vs", Type::VS, kSkinnedLayout);
    reg("cascaded_shadow_static_batch_vs", Type::VS, kStaticLayout);
    reg("cascaded_shadow_ps", Type::PS);
    reg("cascaded_shadow_gs", Type::GS);

    // debug primitive
    reg("shape_renderer_vs", Type::VS, kShapeRendererLayout);
    reg("shape_renderer_ps", Type::PS);

    // skybox
    reg("sky_box_vs", Type::VS, kSkyBoxLayout);
    reg("sky_box_ps", Type::PS);
    reg("sky_box_gbuffer_ps", Type::PS);

    // fullscreen quad
    reg("fullscreen_quad_vs", Type::VS);
    reg("fullscreen_quad_ps", Type::PS);
    reg("depth_composite_ps", Type::PS);

    // caustics
    reg("ocean_caustics_ps", Type::PS);

    // bloom
    reg("gaussian_blur_downsampling_ps", Type::PS);
    reg("gaussian_blur_horizontal_ps", Type::PS);
    reg("gaussian_blur_upsampling_ps", Type::PS);
    reg("gaussian_blur_vertical_ps", Type::PS);
    reg("glow_extraction_ps", Type::PS);
    reg("bloom_final_ps", Type::PS);

    // GTAO
    reg("ground_truth_ambient_occlusion_ps", Type::PS);
    reg("ground_truth_ambient_occlusion_blur_x_ps", Type::PS);
    reg("ground_truth_ambient_occlusion_blur_y_ps", Type::PS);

    // SSR
    reg("ocean_screen_space_reflection_ps", Type::PS);
    reg("ocean_screen_space_reflection_taa_ps", Type::PS);

    // volumetric cloudscapes
    reg("low_freq_perlin_worley_cs", Type::CS);
    reg("high_freq_worley_cs", Type::CS);
    reg("volumetric_cloudscapes_ps", Type::PS);
    reg("volumetric_cloudspaces_taa_ps", Type::PS);
    reg("volumetric_cloudspaces_composite_ps", Type::PS);

    // fog / dof / tone mapping / fxaa
    reg("exponential_height_fog_ps", Type::PS);
    reg("depth_of_field_ps", Type::PS);
    reg("tone_mapping_ps", Type::PS);
    reg("fxaa_ps", Type::PS);

    // ocean
    reg("ocean_vs", Type::VS, kOceanLayout);
    reg("ocean_instance_vs", Type::VS, kOceanInstanceLayout);
    reg("ocean_ps", Type::PS);
    reg("ocean_geometry_ps", Type::PS);
    reg("ocean_lighting_ps", Type::PS);
    reg("ocean_wire_ps", Type::PS);

    reg("initial_spectrum_cs", Type::CS);
    reg("conjugated_spectrum_cs", Type::CS);
    reg("time_dependent_spectrum_cs", Type::CS);
    reg("precompute_twiddle_factor_cs", Type::CS);
    reg("fft_horizontal_cs", Type::CS);
    reg("fft_vertical_cs", Type::CS);
    reg("texture_merger_cs", Type::CS);
    reg("water_query_cs", Type::CS);

    // ripple
    reg("ripple_spawn_cs", Type::CS);
    reg("ripple_update_cs", Type::CS);
    reg("ripple_derivative_cs", Type::CS);
    reg("ripple_scroll_cs", Type::CS);

    // deferred
    reg("deferred_geometry_ps", Type::PS);
    reg("deferred_lighting_ps", Type::PS);

    // compute particles
    reg("compute_particle_init_cs", Type::CS);
    reg("compute_particle_emit_cs", Type::CS);
    reg("compute_particle_update_cs", Type::CS);
    reg("compute_particle_begin_frame_cs", Type::CS);
    reg("compute_particle_end_frame_cs", Type::CS);
    reg("compute_particle_render_vs", Type::VS);
    reg("compute_particle_render_gs", Type::GS);
    reg("compute_particle_render_ps", Type::PS);

    return success;
}

bool ShaderManager::Register(const std::string& name, Type type, std::span<const D3D11_INPUT_ELEMENT_DESC> layout)
{
    // 重複登録や読み込み失敗を検出し、失敗した名前を記録する
    if (shaders_.contains(name))
    {
        Log("[Register ERROR] Duplicate shader: " + name + "\n");
        failed_shaders_.push_back(name);
        return false;
    }

    if (!Load(name, type, layout))
    {
        Log("[Register ERROR] Failed to register: " + name + "\n");
        failed_shaders_.push_back(name);
        return false;
    }

    return true;
}

//==================================================
// load
//==================================================

bool ShaderManager::Load(const std::string& name, Type type, std::span<const D3D11_INPUT_ELEMENT_DESC> layout)
{
    // シェーダーの種類とファイルパス、入力レイアウトをまとめて管理する
    const char* target = TargetProfile(type);
    if (!target)
    {
        Log("[Load ERROR] Unknown shader type: " + name + "\n");
        return false;
    }

    ShaderData data;
    data.type = type;
    data.name = name;
    data.target = target;
    data.layout.assign(layout.begin(), layout.end());
    data.hlsl_path = shader_source_dir_ / (name + ".hlsl");
    data.cso_path = shader_binary_dir_ / (name + ".cso");

    // コンパイル中の更新を取りこぼさないよう、先にタイムスタンプを記録する
    CollectDependencies(data);

    // 最新のCSOがあれば読み込み、なければHLSLからコンパイルする
    Microsoft::WRL::ComPtr<ID3DBlob> blob;
    if (!LoadOrCompileBlob(data, blob))
    {
        Log("[Load ERROR] Compile failed: " + data.hlsl_path.string() + "\n");
        return false;
    }

    // コンパイル済みバイナリからDirect3Dのシェーダーオブジェクトを生成する
    if (!CreateFromBlob(data, blob.Get()))
    {
        Log("[Load ERROR] Create failed: " + name + "\n");
        return false;
    }

    const bool is_new = !shaders_.contains(name);
    shaders_[name] = std::move(data);
    if (is_new)
    {
        registration_order_.push_back(name);
    }

    Log("[Load OK] " + name + "\n");
    return true;
}

bool ShaderManager::LoadOrCompileBlob(const ShaderData& s, Microsoft::WRL::ComPtr<ID3DBlob>& blob) const
{
    // CSO が最新ならそれを使う (HLSL / include が新しければ再コンパイル)
    if (!IsBinaryStale(s))
    {
        if (SUCCEEDED(D3DReadFileToBlob(s.cso_path.c_str(), blob.ReleaseAndGetAddressOf())))
        {
            return true;
        }

        Log("[Load WARN] Failed to read CSO, recompiling: " + s.cso_path.string() + "\n");
    }

    return CompileAndSave(s, blob);
}

bool ShaderManager::CompileAndSave(const ShaderData& s, Microsoft::WRL::ComPtr<ID3DBlob>& blob) const
{
    // HLSLをコンパイルし、生成したバイナリをCSOとして保存する
    if (!CompileShader(s.hlsl_path, kEntryPoint, s.target.c_str(), blob.ReleaseAndGetAddressOf()))
    {
        return false;
    }

    // CSO の保存失敗はキャッシュが作れないだけなので警告に留める
    std::error_code ec;
    fs::create_directories(s.cso_path.parent_path(), ec);

    if (FAILED(D3DWriteBlobToFile(blob.Get(), s.cso_path.c_str(), TRUE)))
    {
        Log("[Compile WARN] Failed to write CSO: " + s.cso_path.string() + "\n");
    }

    return true;
}

bool ShaderManager::CompileShader(const fs::path& file_path, const char* entry_point, const char* shader_target,
                                  ID3DBlob** blob)
{
    UINT compile_flags = D3DCOMPILE_ENABLE_STRICTNESS;
#ifdef _DEBUG
    compile_flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

    Microsoft::WRL::ComPtr<ID3DBlob> error_blob;

    const HRESULT hr = D3DCompileFromFile(file_path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, entry_point,
                                          shader_target, compile_flags, 0, blob, error_blob.GetAddressOf());

    if (FAILED(hr))
    {
        if (error_blob)
        {
            OutputDebugStringA(static_cast<const char*>(error_blob->GetBufferPointer()));
        }
        else
        {
            Log("[CompileShader ERROR] file not found: " + file_path.string() + "\n");
        }
        return false;
    }

    return true;
}

bool ShaderManager::CreateFromBlob(ShaderData& s, ID3DBlob* blob)
{
    const void* code = blob->GetBufferPointer();
    const SIZE_T size = blob->GetBufferSize();

    // 新しいリソースの作成に成功してから差し替える
    // (失敗時は旧シェーダーが残るのでホットリロード中も描画が壊れない)
    switch (s.type)
    {
    case Type::VS:
    {
        Microsoft::WRL::ComPtr<ID3D11VertexShader> shader;
        if (FAILED(device_->CreateVertexShader(code, size, nullptr, shader.GetAddressOf())))
            return false;

        Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
        if (!s.layout.empty())
        {
            if (FAILED(device_->CreateInputLayout(s.layout.data(), static_cast<UINT>(s.layout.size()), code, size,
                                                  layout.GetAddressOf())))
            {
                return false;
            }
        }

        s.vs = std::move(shader);
        s.input_layout = std::move(layout); // レイアウト無し (SV_VertexID) なら null
        return true;
    }

    case Type::PS:
    {
        Microsoft::WRL::ComPtr<ID3D11PixelShader> shader;
        if (FAILED(device_->CreatePixelShader(code, size, nullptr, shader.GetAddressOf())))
            return false;
        s.ps = std::move(shader);
        return true;
    }

    case Type::GS:
    {
        Microsoft::WRL::ComPtr<ID3D11GeometryShader> shader;
        if (FAILED(device_->CreateGeometryShader(code, size, nullptr, shader.GetAddressOf())))
            return false;
        s.gs = std::move(shader);
        return true;
    }

    case Type::CS:
    {
        Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader;
        if (FAILED(device_->CreateComputeShader(code, size, nullptr, shader.GetAddressOf())))
            return false;
        s.cs = std::move(shader);
        return true;
    }

    case Type::HS:
    {
        Microsoft::WRL::ComPtr<ID3D11HullShader> shader;
        if (FAILED(device_->CreateHullShader(code, size, nullptr, shader.GetAddressOf())))
            return false;
        s.hs = std::move(shader);
        return true;
    }

    case Type::DS:
    {
        Microsoft::WRL::ComPtr<ID3D11DomainShader> shader;
        if (FAILED(device_->CreateDomainShader(code, size, nullptr, shader.GetAddressOf())))
            return false;
        s.ds = std::move(shader);
        return true;
    }
    }

    return false;
}

//==================================================
// dependencies / hot reload
//==================================================

void ShaderManager::CollectDependencies(ShaderData& s) const
{
    // メインHLSLとinclude先を収集し、それぞれの更新日時を記録する
    std::vector<fs::path> files;
    std::unordered_set<std::string> visited;
    CollectIncludesRecursive(s.hlsl_path, visited, files);

    s.dependencies.clear();
    s.dependencies.reserve(files.size());

    for (const auto& file : files)
    {
        std::error_code ec;
        const auto time = fs::last_write_time(file, ec);
        if (!ec)
        {
            s.dependencies.push_back({file, time});
        }
    }
}

const ShaderManager::Dependency* ShaderManager::FindChangedDependency(const ShaderData& s)
{
    // 登録時の更新日時と比較し、変更された依存ファイルを探す
    for (const auto& dep : s.dependencies)
    {
        std::error_code ec;
        const auto current = fs::last_write_time(dep.path, ec);
        if (!ec && current != dep.time)
        {
            return &dep;
        }
    }
    return nullptr;
}

bool ShaderManager::IsBinaryStale(const ShaderData& s)
{
    // CSOと依存ファイルの更新日時を比較して、再コンパイルが必要か判定する
    std::error_code ec;
    const auto cso_time = fs::last_write_time(s.cso_path, ec);
    if (ec)
        return true; // CSO が無い

    for (const auto& dep : s.dependencies)
    {
        if (dep.time > cso_time)
            return true;
    }
    return false;
}

bool ShaderManager::Reload(ShaderData& s, bool force)
{
    // HLSLまたはincludeに変更があった場合、シェーダーを再コンパイルする
    const Dependency* changed = FindChangedDependency(s);

    if (!changed && !force)
    {
        s.status = ReloadStatus::NoChange;
        return true;
    }

    if (changed)
    {
        s.last_changed_file = changed->path.filename().string();
        Log("[Shader Changed] " + s.name + " : " + changed->path.string() + "\n");
    }

    // 先にタイムスタンプを更新しておく。
    // 失敗しても同じ内容で毎回コンパイルを繰り返さず、次の編集まで待つ。
    // (include の増減もここで反映される)
    CollectDependencies(s);

    Microsoft::WRL::ComPtr<ID3DBlob> blob;
    if (!CompileAndSave(s, blob))
    {
        s.status = ReloadStatus::CompileError;
        return false;
    }

    if (!CreateFromBlob(s, blob.Get()))
    {
        s.status = ReloadStatus::CreateFailed;
        return false;
    }

    s.status = ReloadStatus::Success;
    return true;
}

void ShaderManager::Update()
{
    // 一定間隔で依存ファイルを確認し、変更されたシェーダーだけを再読み込みする
    const auto now = std::chrono::steady_clock::now();

    if (now - last_check_ < kCheckInterval)
        return;

    last_check_ = now;

    for (auto& [name, shader] : shaders_)
    {
        if (FindChangedDependency(shader))
        {
            Reload(shader, false);
        }
    }
}

//==================================================
// bind
//==================================================

void ShaderManager::Bind(const std::string& name)
{
    // 名前からシェーダーを検索し、対応するパイプラインステージに設定する
    const auto it = shaders_.find(name);
    if (it == shaders_.end())
    {
        Log("[Bind ERROR] Shader not found: " + name + "\n");
        assert(false);
        return;
    }

    const ShaderData& s = it->second;

    switch (s.type)
    {
    case Type::VS:
        if (!s.vs)
            Log("[Bind ERROR] VS is NULL: " + name + "\n");
        immediate_context_->VSSetShader(s.vs.Get(), nullptr, 0);
        immediate_context_->IASetInputLayout(s.input_layout.Get());
        break;

    case Type::PS:
        if (!s.ps)
            Log("[Bind ERROR] PS is NULL: " + name + "\n");
        immediate_context_->PSSetShader(s.ps.Get(), nullptr, 0);
        break;

    case Type::GS:
        if (!s.gs)
            Log("[Bind ERROR] GS is NULL: " + name + "\n");
        immediate_context_->GSSetShader(s.gs.Get(), nullptr, 0);
        break;

    case Type::HS:
        if (!s.hs)
            Log("[Bind ERROR] HS is NULL: " + name + "\n");
        immediate_context_->HSSetShader(s.hs.Get(), nullptr, 0);
        break;

    case Type::DS:
        if (!s.ds)
            Log("[Bind ERROR] DS is NULL: " + name + "\n");
        immediate_context_->DSSetShader(s.ds.Get(), nullptr, 0);
        break;

    case Type::CS:
        if (!s.cs)
            Log("[Bind ERROR] CS is NULL: " + name + "\n");
        immediate_context_->CSSetShader(s.cs.Get(), nullptr, 0);
        break;
    }
}

void ShaderManager::UnBindAll()
{
    // 全ステージのシェーダーと、VSに紐づくInputLayoutを解除する
    UnBind(Type::VS);
    UnBind(Type::PS);
    UnBind(Type::GS);
    UnBind(Type::HS);
    UnBind(Type::DS);
    UnBind(Type::CS);
}

void ShaderManager::UnBind(Type type)
{
    switch (type)
    {
    case Type::VS:
        immediate_context_->VSSetShader(nullptr, nullptr, 0);
        immediate_context_->IASetInputLayout(nullptr);
        break;
    case Type::PS:
        immediate_context_->PSSetShader(nullptr, nullptr, 0);
        break;
    case Type::GS:
        immediate_context_->GSSetShader(nullptr, nullptr, 0);
        break;
    case Type::HS:
        immediate_context_->HSSetShader(nullptr, nullptr, 0);
        break;
    case Type::DS:
        immediate_context_->DSSetShader(nullptr, nullptr, 0);
        break;
    case Type::CS:
        immediate_context_->CSSetShader(nullptr, nullptr, 0);
        break;
    }
}

void ShaderManager::DrawInspector()
{
    // ホットリロードの操作と、各シェーダーの状態を確認するGUI
    if (!ImGui::Begin("Shader Manager###ShaderManager"))
    {
        ImGui::End();
        return;
    }

    const GuiText& text = kGuiText;

    auto status_label = [&](ReloadStatus status) -> const char*
    {
        switch (status)
        {
        case ReloadStatus::Loaded:
            return text.status_loaded;
        case ReloadStatus::NoChange:
            return text.status_no_change;
        case ReloadStatus::Success:
            return text.status_success;
        case ReloadStatus::CompileError:
            return text.status_compile_error;
        case ReloadStatus::CreateFailed:
            return text.status_create_failed;
        }
        return "";
    };

    auto status_color = [](ReloadStatus status) -> ImVec4
    {
        switch (status)
        {
        case ReloadStatus::Success:
            return {0.2f, 1.0f, 0.2f, 1.0f};

        case ReloadStatus::Loaded:
        case ReloadStatus::NoChange:
            return {0.5f, 0.5f, 0.5f, 1.0f};

        default:
            return {1.0f, 0.3f, 0.3f, 1.0f};
        }
    };

    float left_width = ImGui::GetContentRegionAvail().x * 0.22f;
    if (left_width < 180.0f)
        left_width = 180.0f;

    if (ImGui::BeginChild("ShaderControls", ImVec2(left_width, 0.0f), false))
    {
        ImGui::TextUnformatted(text.title);
        ImGui::Spacing();

        if (ImGui::Button(text.reload_all, ImVec2(-1.0f, 0.0f)))
        {
            for (auto& [name, shader] : shaders_)
            {
                Reload(shader, false);
            }
        }

        ImGui::Checkbox(text.show_unchanged, &show_unchanged_);
        ImGui::TextDisabled(text.shader_count, shaders_.size());
    }
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("ShaderListRegion", ImVec2(0.0f, 0.0f), true))
    {
        if (ImGui::BeginTable("ShaderTable", 4,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                                  ImGuiTableFlags_SizingStretchProp))
        {
            ImGui::TableSetupScrollFreeze(0, 1); // keep the header visible
            ImGui::TableSetupColumn(text.shader_col);
            ImGui::TableSetupColumn(text.changed_col);
            ImGui::TableSetupColumn(text.action_col);
            ImGui::TableSetupColumn(text.status_col);

            ImGui::TableHeadersRow();

            // 登録順に一覧表示し、必要に応じて個別に再読み込みできるようにする
            for (const auto& name : registration_order_)
            {
                auto it = shaders_.find(name);

                if (it == shaders_.end())
                    continue;

                ShaderData& shader = it->second;

                const bool unchanged = shader.status == ReloadStatus::Loaded || shader.status == ReloadStatus::NoChange;

                if (!show_unchanged_ && unchanged)
                    continue;

                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(name.c_str());

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(shader.last_changed_file.empty() ? "-" : shader.last_changed_file.c_str());

                ImGui::TableSetColumnIndex(2);

                ImGui::PushID(name.c_str());

                if (ImGui::SmallButton(text.reload_btn))
                {
                    Reload(shader, true);
                }

                ImGui::PopID();

                ImGui::TableSetColumnIndex(3);

                ImGui::TextColored(status_color(shader.status), "%s", status_label(shader.status));
            }

            ImGui::EndTable();
        }
    }
    ImGui::EndChild();

    ImGui::End();
}
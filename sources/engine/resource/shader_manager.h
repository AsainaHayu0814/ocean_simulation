#ifndef SHADER_MANAGER_H_
#define SHADER_MANAGER_H_

#include <d3d11.h>
#include <wrl.h>

#include <chrono>
#include <filesystem>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/editor/ieditor_inspectable.h"

class ShaderManager : public IEditorInspectable
{
public:
    enum class Type
    {
        VS,
        PS,
        GS,
        CS,
        HS,
        DS
    };

    ShaderManager(ID3D11Device* device, ID3D11DeviceContext* immediate_context);
    ~ShaderManager() = default;

    ShaderManager(const ShaderManager&) = delete;
    ShaderManager& operator=(const ShaderManager&) = delete;

    bool Initialize();
    void Clear();

    // 単体ロード。既に同名があれば置き換える
    bool Load(const std::string& name, Type type,
              std::span<const D3D11_INPUT_ELEMENT_DESC> layout = {});

    void Bind(const std::string& name);
    void Update(); // 更新検知 + ホットリロード

    void UnBindAll();
    void UnBind(Type type);

    const char* GetInspectorName() const override
    {
        return "Shader Manager";
    }
    void DrawInspector() override;

private:
    using FileTime = std::filesystem::file_time_type;

    enum class ReloadStatus
    {
        Loaded, // 初回ロードのみ
        NoChange,
        Success,
        CompileError,
        CreateFailed,
    };

    struct Dependency
    {
        std::filesystem::path path;
        FileTime time{};
    };

    struct ShaderData
    {
        Type type = Type::VS;
        std::string name;
        std::string target;

        std::filesystem::path hlsl_path;
        std::filesystem::path cso_path;

        // 呼び出し元の寿命に依存しないようコピーして保持する
        std::vector<D3D11_INPUT_ELEMENT_DESC> layout;

        Microsoft::WRL::ComPtr<ID3D11InputLayout> input_layout;
        Microsoft::WRL::ComPtr<ID3D11VertexShader> vs;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;
        Microsoft::WRL::ComPtr<ID3D11GeometryShader> gs;
        Microsoft::WRL::ComPtr<ID3D11ComputeShader> cs;
        Microsoft::WRL::ComPtr<ID3D11HullShader> hs;
        Microsoft::WRL::ComPtr<ID3D11DomainShader> ds;

        std::vector<Dependency> dependencies; // hlsl 本体 + include 先

        ReloadStatus status = ReloadStatus::Loaded;
        std::string last_changed_file;
    };

    // 登録
    bool RegisterAll();
    bool Register(const std::string& name, Type type,
                  std::span<const D3D11_INPUT_ELEMENT_DESC> layout = {});

    // 依存関係
    void CollectDependencies(ShaderData& s) const;
    static const Dependency* FindChangedDependency(const ShaderData& s);
    static bool IsBinaryStale(const ShaderData& s);

    // バイナリ取得 / 生成
    bool LoadOrCompileBlob(const ShaderData& s,
                           Microsoft::WRL::ComPtr<ID3DBlob>& blob) const;
    bool CompileAndSave(const ShaderData& s,
                        Microsoft::WRL::ComPtr<ID3DBlob>& blob) const;
    static bool CompileShader(
        const std::filesystem::path& file_path,
        const char* entry_point,
        const char* shader_target,
        ID3DBlob** blob);

    bool CreateFromBlob(ShaderData& s, ID3DBlob* blob);

    // force = true なら変更が無くても再コンパイルする
    bool Reload(ShaderData& s, bool force);

private:
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> immediate_context_;

    std::unordered_map<std::string, ShaderData> shaders_;
    std::vector<std::string> registration_order_; // GUI 表示用
    std::vector<std::string> failed_shaders_;

    std::filesystem::path shader_source_dir_;
    std::filesystem::path shader_binary_dir_;

    std::chrono::steady_clock::time_point last_check_;
    bool show_unchanged_ = true;
};

#endif // SHADER_MANAGER_H_

#include "resource_manager.h"

#include <d3d11.h>

#include "shader_manager.h"

ResourceManager::ResourceManager() = default;
ResourceManager::~ResourceManager() = default;

#include <cassert>

void ResourceManager::Initialize(
    ID3D11Device* device,
    ID3D11DeviceContext* immediate_context)
{
    assert(device);
    assert(immediate_context);

    if (initialized_)
        return;

    // ShaderManager
    shader_manager_ = std::make_unique<ShaderManager>(device, immediate_context);

    if (!shader_manager_->Initialize())
    {
        shader_manager_.reset();
        return;
    }

    initialized_ = true;
}

void ResourceManager::Update()
{
    if (!initialized_)
        return;

    // Shader Hot Reload
    shader_manager_->Update();

    // 今後の拡張: Texture / Model マネージャもここで管理する
}

void ResourceManager::DrawGUI()
{
    if (!initialized_)
        return;

    shader_manager_->DrawInspector();

    // 今後の拡張: Texture / Model マネージャもここで管理する
}

void ResourceManager::Clear()
{
    if (!initialized_)
        return;

    // ShaderManagerの解放
    shader_manager_->Clear();

    shader_manager_.reset();

    initialized_ = false;
}

ShaderManager& ResourceManager::GetShaderManager()
{
    assert(initialized_);
    assert(shader_manager_);

    return *shader_manager_;
}

const ShaderManager& ResourceManager::GetShaderManager() const
{
    assert(initialized_);
    assert(shader_manager_);

    return *shader_manager_;
}

bool ResourceManager::IsInitialized() const
{
    return initialized_;
}

#ifndef RESOURCE_MANAGER_H_
#define RESOURCE_MANAGER_H_

#include <memory>

class ID3D11Device;
class ID3D11DeviceContext;
class ShaderManager;

class ResourceManager
{
public:
    ResourceManager();
    ~ResourceManager();

    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;

    void Initialize(ID3D11Device* device, ID3D11DeviceContext* immediate_context);
    void Update();
    void DrawGUI();
    void Clear();

    ShaderManager& GetShaderManager();
    const ShaderManager& GetShaderManager() const;

    bool IsInitialized() const;

private:
    bool initialized_ = false;
    std::unique_ptr<ShaderManager> shader_manager_;
};

#endif // RESOURCE_MANAGER_H_

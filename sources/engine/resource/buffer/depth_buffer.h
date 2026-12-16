#ifndef PROJECT_DEPTH_BUFFER_H_
#define PROJECT_DEPTH_BUFFER_H_

#include <d3d11.h>
#include <wrl/client.h>

class DepthBuffer
{
public:
    DepthBuffer(ID3D11Device* device, UINT width, UINT height);
    void Clear(ID3D11DeviceContext* immediateContext);

    ID3D11DepthStencilView* GetDepthStencilView() const { return depth_stencil_view_.Get(); }
    ID3D11ShaderResourceView* GetShaderResourceView() const { return shader_resource_view_.Get(); }
    ID3D11Texture2D* GetTexture() const { return texture_.Get(); }

private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth_stencil_view_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shader_resource_view_;
};

#endif // PROJECT_DEPTH_BUFFER_H_

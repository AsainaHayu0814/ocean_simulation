#ifndef COLOR_BUFFER_H_
#define COLOR_BUFFER_H_

#include <d3d11.h>
#include <wrl/client.h>

class ColorBuffer
{
public:
    ColorBuffer(ID3D11Device* device, UINT width, UINT height,
                DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM);

    ColorBuffer(ID3D11Device* device, ID3D11Texture2D* back_buffer);

    ColorBuffer() = default;
    ~ColorBuffer() = default;

    ColorBuffer(const ColorBuffer&) = delete;
    ColorBuffer& operator=(const ColorBuffer&) = delete;
    ColorBuffer(ColorBuffer&&) noexcept = delete;
    ColorBuffer& operator=(ColorBuffer&&) noexcept = delete;

    ID3D11RenderTargetView* GetRenderTargetView() const { return render_target_view_.Get(); }
    ID3D11RenderTargetView** GetRenderTargetViewAddress() { return render_target_view_.GetAddressOf(); }
    ID3D11ShaderResourceView* GetShaderResourceView() const { return shader_resource_view_.Get(); }
    ID3D11ShaderResourceView** GetShaderResourceViewAddress() { return shader_resource_view_.GetAddressOf(); }
    ID3D11Texture2D* GetTexture() const { return texture_.Get(); }

    void Clear(ID3D11DeviceContext* immediate_context, const float color[4]);

private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> render_target_view_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shader_resource_view_;
};

#endif // COLOR_BUFFER_H_

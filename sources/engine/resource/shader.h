#ifndef SHADER_H_
#define SHADER_H_

HRESULT CreateVSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11VertexShader** vertex_shader, ID3D11InputLayout** input_layout, D3D11_INPUT_ELEMENT_DESC* input_elements, UINT num_elements);

HRESULT CreatePSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11PixelShader** pixel_shader);

HRESULT CreateGSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11GeometryShader** geometry_shader);

HRESULT CreateCSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11ComputeShader** compute_shader);

HRESULT CreateHSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11HullShader** hull_shader);

HRESULT CreateDSFromCSO(ID3D11Device* device, const char* cso_filename, ID3D11DomainShader** domain_shader);

#endif // SHADER_H_

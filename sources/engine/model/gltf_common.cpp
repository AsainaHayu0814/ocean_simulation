#include "gltf_common.h"

#include "tinygltf-release/tiny_gltf.h"

#include "engine/system/utility/misc.h"
#include "engine/resource/texture.h"

#include <filesystem>
#include <functional>
#include <stack>

using namespace DirectX;

namespace gltf_common
{
    void CumulateTransform(ModelAssetBase& asset)
    {
        using namespace DirectX;

        std::stack<XMFLOAT4X4> parent_global_transforms;
        std::function<void(int)> traverse = {[&](int node_index) -> void
                                             {
                                                 auto& node = asset.nodes[node_index];
                                                 XMMATRIX S{XMMatrixScaling(node.scale.x, node.scale.y, node.scale.z)};
                                                 XMMATRIX R{XMMatrixRotationQuaternion(DirectX::XMVectorSet(node.rotation.x, node.rotation.y, node.rotation.z, node.rotation.w))};
                                                 XMMATRIX T{XMMatrixTranslation(node.translation.x, node.translation.y, node.translation.z)};
                                                 XMStoreFloat4x4(&node.global_transform, S * R * T * XMLoadFloat4x4(&parent_global_transforms.top()));

                                                 for (int child_index : node.children)
                                                 {
                                                     parent_global_transforms.push(node.global_transform);
                                                     traverse(child_index);
                                                     parent_global_transforms.pop();
                                                 }
                                             }};

        for (std::vector<int>::value_type node_index : asset.scenes.at(asset.default_scene).nodes)
        {
            parent_global_transforms.push({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
            traverse(node_index);
            parent_global_transforms.pop();
        }
    }

    // =====================================================================
    // Buffers
    // =====================================================================
    void LoadBuffers(const tinygltf::Model& model, ModelAssetBase& out_asset)
    {
        for (std::vector<tinygltf::Buffer>::const_reference buf : model.buffers)
        {
            out_asset.buffers.push_back(buf.data);
        }
    }

    // =====================================================================
    // Images
    // =====================================================================
    void LoadImages(ID3D11Device* device, const tinygltf::Model& model, ModelAssetBase& out_asset)
    {

        HRESULT hr = S_OK;

        for (const tinygltf::Image& img : model.images)
        {
            ImageData id;
            id.name = img.name;
            id.width = img.width;
            id.height = img.height;
            id.component = img.component;
            id.bits = img.bits;
            id.mime_type = img.mimeType;
            id.uri = img.uri;

            // Keep texture_srvs index-aligned with images (null SRV on failure).
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& slot = out_asset.texture_srvs.emplace_back();

            if (img.bufferView > -1)
            {
                const tinygltf::BufferView& buffer_view = model.bufferViews.at(img.bufferView);
                const tinygltf::Buffer& buffer = model.buffers.at(buffer_view.buffer);
                const byte* data = buffer.data.data() + buffer_view.byteOffset;

                ID3D11ShaderResourceView* texture_resource_view{};
                hr = LoadTextureFromMemory(device, data, buffer_view.byteLength, &texture_resource_view);
                if (hr == S_OK)
                {
                    slot.Attach(texture_resource_view);
                }
            }
            else if (!img.uri.empty())
            {
                const std::filesystem::path path(out_asset.filename);
                ID3D11ShaderResourceView* shader_resource_view{};
                D3D11_TEXTURE2D_DESC texture2d_desc;
                std::wstring filename{path.parent_path().concat(L"/").wstring() + std::wstring(img.uri.begin(), img.uri.end())};
                hr = LoadTextureFromFile(device, filename.c_str(), &shader_resource_view, &texture2d_desc);
                if (hr == S_OK)
                {
                    slot.Attach(shader_resource_view);
                }
            }

            out_asset.images.push_back(std::move(id));
        }
    }

    // =====================================================================
    // Textures
    // =====================================================================
    void LoadTextures(const tinygltf::Model& model, ModelAssetBase& out_asset)
    {
        for (std::vector<tinygltf::Texture>::const_reference tex : model.textures)
        {
            TextureData td;
            td.name = tex.name;
            td.source = tex.source;
            out_asset.textures.push_back(td);
        }
    }

    // =====================================================================
    // Materials
    // =====================================================================
    void LoadMaterials(ID3D11Device* device, const tinygltf::Model& model, ModelAssetBase& out_asset)
    {
        for (std::vector<tinygltf::Material>::const_reference mat : model.materials)
        {
            MaterialData md;
            md.name = mat.name;

            MaterialData::Cbuffer& cb = md.data;

            for (int i = 0; i < 3; i++)
                cb.emissive_factor[i] = (float)mat.emissiveFactor[i];

            cb.alpha_mode = (mat.alphaMode == "MASK" ? 1 : mat.alphaMode == "BLEND" ? 2
                                                                                    : 0);
            cb.alpha_cutoff = (float)mat.alphaCutoff;
            cb.double_sided = mat.doubleSided;

            for (int i = 0; i < 4; i++)
                cb.pbr.base_color_factor[i] = (float)mat.pbrMetallicRoughness.baseColorFactor[i];
            cb.pbr.base_color_texture.index = mat.pbrMetallicRoughness.baseColorTexture.index;
            cb.pbr.base_color_texture.texcoord = mat.pbrMetallicRoughness.baseColorTexture.texCoord;

            cb.pbr.metallic_factor = (float)mat.pbrMetallicRoughness.metallicFactor;
            cb.pbr.roughness_factor = (float)mat.pbrMetallicRoughness.roughnessFactor;

            cb.pbr.metallic_roughness_texture.index = mat.pbrMetallicRoughness.metallicRoughnessTexture.index;
            cb.pbr.metallic_roughness_texture.texcoord = mat.pbrMetallicRoughness.metallicRoughnessTexture.texCoord;

            cb.normal_texture.index = mat.normalTexture.index;
            cb.normal_texture.texcoord = mat.normalTexture.texCoord;
            cb.normal_texture.scale = (float)mat.normalTexture.scale;

            cb.occlusion_texture.index = mat.occlusionTexture.index;
            cb.occlusion_texture.texcoord = mat.occlusionTexture.texCoord;
            cb.occlusion_texture.strength = static_cast<float>(mat.occlusionTexture.strength);

            cb.emissive_texture.index = mat.emissiveTexture.index;
            cb.emissive_texture.texcoord = mat.emissiveTexture.texCoord;

            out_asset.materials.push_back(md);
        }

        if (out_asset.materials.empty())
        {
            return;
        }

        std::vector<MaterialData::Cbuffer> material_cb;
        material_cb.reserve(out_asset.materials.size());
        for (auto& m : out_asset.materials)
            material_cb.push_back(m.data);

        HRESULT hr;
        Microsoft::WRL::ComPtr<ID3D11Buffer> material_buffer;

        D3D11_BUFFER_DESC buffer_desc = {};
        buffer_desc.ByteWidth = static_cast<UINT>(sizeof(MaterialData::Cbuffer) * material_cb.size());
        buffer_desc.StructureByteStride = sizeof(MaterialData::Cbuffer);
        buffer_desc.Usage = D3D11_USAGE_DEFAULT;
        buffer_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        buffer_desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;

        D3D11_SUBRESOURCE_DATA subresourceData = {};
        subresourceData.pSysMem = material_cb.data();

        hr = device->CreateBuffer(&buffer_desc, &subresourceData, material_buffer.GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

        D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
        srv_desc.Format = DXGI_FORMAT_UNKNOWN;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        srv_desc.Buffer.FirstElement = 0;
        srv_desc.Buffer.NumElements = static_cast<UINT>(material_cb.size());

        hr = device->CreateShaderResourceView(material_buffer.Get(), &srv_desc,
                                              out_asset.material_srv.GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // =====================================================================
    // Scenes
    // =====================================================================
    void LoadScenes(const tinygltf::Model& model, ModelAssetBase& out_asset)
    {
        for (std::vector<tinygltf::Scene>::const_reference scene : model.scenes)
        {
            SceneData sd;
            sd.name = scene.name;
            sd.nodes = scene.nodes;
            out_asset.scenes.push_back(sd);
        }
        out_asset.default_scene = model.defaultScene < 0 ? 0 : model.defaultScene;
    }

    // =====================================================================
    // Nodes
    // =====================================================================
    void LoadNodes(const tinygltf::Model& model, ModelAssetBase& out_asset)
    {
        using namespace DirectX;

        out_asset.nodes.clear();
        out_asset.nodes.reserve(model.nodes.size());

        for (const tinygltf::Node& gltf_node : model.nodes)
        {
            NodeData nd;

            nd.name = gltf_node.name;
            nd.mesh = gltf_node.mesh;
            nd.skin = gltf_node.skin;
            nd.children = gltf_node.children;

            if (!gltf_node.matrix.empty())
            {
                DirectX::XMFLOAT4X4 matrix;
                for (size_t row = 0; row < 4; row++)
                {
                    for (size_t column = 0; column < 4; column++)
                    {
                        matrix(row, column) = static_cast<float>(gltf_node.matrix.at(4 * row + column));
                    }
                }
                DirectX::XMVECTOR S, T, R;
                bool succeed = DirectX::XMMatrixDecompose(&S, &R, &T, DirectX::XMLoadFloat4x4(&matrix));
                _ASSERT_EXPR(succeed, L"Failed to decompose matrix.");

                DirectX::XMStoreFloat3(&nd.scale, S);
                DirectX::XMStoreFloat4(&nd.rotation, R);
                DirectX::XMStoreFloat3(&nd.translation, T);
            }
            else
            {
                if (gltf_node.scale.size() > 0)
                    nd.scale = {(float)gltf_node.scale[0], (float)gltf_node.scale[1], (float)gltf_node.scale[2]};

                if (gltf_node.rotation.size() > 0)
                    nd.rotation = {(float)gltf_node.rotation[0], (float)gltf_node.rotation[1], (float)gltf_node.rotation[2], (float)gltf_node.rotation[3]};

                if (gltf_node.translation.size() > 0)
                    nd.translation = {(float)gltf_node.translation[0], (float)gltf_node.translation[1], (float)gltf_node.translation[2]};
            }
            nd.rest_translation = nd.translation;
            nd.rest_rotation = nd.rotation;
            nd.rest_scale = nd.scale;

            out_asset.nodes.push_back(nd);
        }

        CumulateTransform(out_asset);
    }
}

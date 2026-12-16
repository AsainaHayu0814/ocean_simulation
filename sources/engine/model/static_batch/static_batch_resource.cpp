#include "static_batch_resource.h"

#include "tinygltf-release/tiny_gltf.h"

#include "engine/system/utility/misc.h"
#include "engine/resource/texture.h"

#include <algorithm>
#include <functional>
#include <filesystem>
#include <fstream>
#include <stack>
#include <map>

using namespace DirectX;

namespace static_batch::resource
{
    using namespace gltf_common;


    // ---------------- Load ----------------
    bool LoadGltfAsset(ID3D11Device* device, const std::string& filename, ModelAsset& out_asset, std::string* out_error)
    {
        out_asset.filename = filename;
        tinygltf::TinyGLTF loader;
        tinygltf::Model model;
        std::string err, warn;
        bool ret = false;

        if (filename.size() >= 4 && filename.substr(filename.size() - 4) == ".glb")
        {
            ret = loader.LoadBinaryFromFile(&model, &err, &warn, filename);
        }
        else
        {
            ret = loader.LoadASCIIFromFile(&model, &err, &warn, filename);
        }

        if (!warn.empty() && out_error)
            *out_error = warn;
        if (!ret)
        {
            if (out_error)
                *out_error = err;
            return false;
        }

        LoadBuffers(model, out_asset);
        LoadScenes(model, out_asset);
        LoadNodes(model, out_asset);
        LoadMeshs(device, model, out_asset);
        LoadMaterials(device, model, out_asset);
        LoadImages(device, model, out_asset);
        LoadTextures(model, out_asset);
        LoadSkins(model, out_asset);
        LoadAnimations(model, out_asset);

        return true;
    }

    // ---------------- Animation Update ----------------
    void UpdateAnimation(ModelAsset& asset, size_t animation_index, float time_sec)
    {
        if (animation_index >= asset.animations.size())
            return;
        auto& anim = asset.animations[animation_index];

        for (auto& ch : anim.channels)
        {
            if (ch.targetNode < 0 || ch.targetNode >= (int)asset.nodes.size())
                continue;
            auto& node = asset.nodes[ch.targetNode];

            if (ch.target_path == "translation")
            {
                auto it = anim.translations.find(ch.sampler);
                if (it != anim.translations.end() && !it->second.empty())
                {
                    node.translation = it->second.front();
                }
            }
            else if (ch.target_path == "rotation")
            {
                auto it = anim.rotations.find(ch.sampler);
                if (it != anim.rotations.end() && !it->second.empty())
                {
                    node.rotation = it->second.front();
                }
            }
            else if (ch.target_path == "scale")
            {
                auto it = anim.scales.find(ch.sampler);
                if (it != anim.scales.end() && !it->second.empty())
                {
                    node.scale = it->second.front();
                }
            }
        }
    }

void LoadMeshs(ID3D11Device* device, const tinygltf::Model& model, ModelAsset& out_asset)
    {
        using namespace DirectX;

        struct CombinedBuffer
        {
            bool has_tangent = false;
            int wind_type = 0;
            std::vector<unsigned int> indices;

            struct StructureOfArrays
            {
                std::vector<XMFLOAT3> positions;
                std::vector<XMFLOAT3> normals;
                std::vector<XMFLOAT4> tangents;
                std::vector<XMFLOAT2> texcoords;
                std::vector<XMFLOAT4> colors;
            } vertices;
        };

        std::map<std::pair<int, int>, CombinedBuffer> combined_buffers;

        // AccessorのデータとStrideを取得
        struct AccessorData
        {
            const uint8_t* data = nullptr;
            size_t stride = 0;
        };

        auto GetAccessorData = [&](const tinygltf::Accessor& accessor,
                                   const tinygltf::BufferView& buffer_view) -> AccessorData
        {
            const auto& buffer = model.buffers.at(buffer_view.buffer).data;

            const int byte_stride = accessor.ByteStride(buffer_view);
            _ASSERT_EXPR(byte_stride > 0, L"Invalid accessor stride.");

            AccessorData result;
            result.data = buffer.data() + buffer_view.byteOffset + accessor.byteOffset;
            result.stride = static_cast<size_t>(byte_stride);
            return result;
        };

        // Node単位でMeshを読み込む
        for (size_t node_index = 0; node_index < out_asset.nodes.size(); ++node_index)
        {
            const auto& node = out_asset.nodes[node_index];

            if (node.mesh < 0)
                continue;

            const XMMATRIX transform = XMLoadFloat4x4(&node.global_transform);
            const tinygltf::Mesh& gltf_mesh = model.meshes.at(node.mesh);
            const tinygltf::Node& gltf_node = model.nodes.at(node_index);

            // Wind Type
            int wind_type = 0;

            if (gltf_node.extras.Has("wind_type"))
            {
                const tinygltf::Value& value = gltf_node.extras.Get("wind_type");

                if (value.IsString())
                {
                    const std::string& type = value.Get<std::string>();

                    if (type == "TREE")
                        wind_type = 1;
                    else if (type == "BUSH")
                        wind_type = 2;
                    else if (type == "GRASS")
                        wind_type = 3;
                }
            }

            for (const tinygltf::Primitive& gltf_primitive : gltf_mesh.primitives)
            {
                if (gltf_primitive.attributes.find("POSITION") == gltf_primitive.attributes.end())
                    continue;

                CombinedBuffer& combined = combined_buffers[{gltf_primitive.material, wind_type}];

                combined.wind_type = wind_type;

                const size_t vertex_offset = combined.vertices.positions.size();
                const size_t old_vertex_count = vertex_offset;

                bool has_tangent = false;
                bool has_texcoord = false;
                bool has_color = false;
                bool has_normal = false;

                // Primitive単位のIndex
                std::vector<unsigned int> primitive_indices;

                // Index読み込み
                if (gltf_primitive.indices >= 0)
                {
                    const tinygltf::Accessor& accessor = model.accessors.at(gltf_primitive.indices);

                    const tinygltf::BufferView& buffer_view = model.bufferViews.at(accessor.bufferView);

                    if (accessor.count == 0)
                        continue;

                    const AccessorData source = GetAccessorData(accessor, buffer_view);

                    const size_t component_size =
                        static_cast<size_t>(tinygltf::GetComponentSizeInBytes(accessor.componentType));

                    for (size_t i = 0; i < accessor.count; ++i)
                    {
                        const uint8_t* element = source.data + i * source.stride;
                        unsigned int index = 0;

                        switch (accessor.componentType)
                        {
                        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                        {
                            uint8_t value;
                            memcpy(&value, element, sizeof(value));
                            index = value;
                            break;
                        }
                        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                        {
                            uint16_t value;
                            memcpy(&value, element, sizeof(value));
                            index = value;
                            break;
                        }
                        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                        {
                            uint32_t value;
                            memcpy(&value, element, sizeof(value));
                            index = value;
                            break;
                        }
                        default:
                            _ASSERT_EXPR(FALSE, L"Unsupported index component type.");
                            continue;
                        }

                        primitive_indices.emplace_back(index);
                    }
                }

                // 頂点属性読み込み
                for (const auto& attribute : gltf_primitive.attributes)
                {
                    const std::string& semantic = attribute.first;

                    const tinygltf::Accessor& accessor = model.accessors.at(attribute.second);

                    if (accessor.count == 0)
                        continue;

                    const tinygltf::BufferView& buffer_view = model.bufferViews.at(accessor.bufferView);

                    const AccessorData source = GetAccessorData(accessor, buffer_view);

                    if (semantic == "POSITION")
                    {
                        _ASSERT_EXPR(accessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT &&
                                         accessor.type == TINYGLTF_TYPE_VEC3,
                                     L"Invalid POSITION format.");

                        for (size_t i = 0; i < accessor.count; ++i)
                        {
                            XMFLOAT3 position;
                            memcpy(&position, source.data + i * source.stride, sizeof(XMFLOAT3));

                            XMStoreFloat3(&position, XMVector3TransformCoord(XMLoadFloat3(&position), transform));

                            combined.vertices.positions.emplace_back(position);
                        }
                    }
                    else if (semantic == "NORMAL")
                    {
                        _ASSERT_EXPR(accessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT &&
                                         accessor.type == TINYGLTF_TYPE_VEC3,
                                     L"Invalid NORMAL format.");

                        has_normal = true;

                        for (size_t i = 0; i < accessor.count; ++i)
                        {
                            XMFLOAT3 normal;
                            memcpy(&normal, source.data + i * source.stride, sizeof(XMFLOAT3));

                            XMStoreFloat3(&normal, XMVector3TransformNormal(XMLoadFloat3(&normal), transform));

                            combined.vertices.normals.emplace_back(normal);
                        }
                    }
                    else if (semantic == "TANGENT")
                    {
                        _ASSERT_EXPR(accessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT &&
                                         accessor.type == TINYGLTF_TYPE_VEC4,
                                     L"Invalid TANGENT format.");

                        has_tangent = true;
                        combined.has_tangent = true;

                        for (size_t i = 0; i < accessor.count; ++i)
                        {
                            XMFLOAT4 tangent;
                            memcpy(&tangent, source.data + i * source.stride, sizeof(XMFLOAT4));

                            const float sigma = tangent.w;
                            tangent.w = 0.0f;

                            XMStoreFloat4(&tangent, XMVector4Transform(XMLoadFloat4(&tangent), transform));

                            tangent.w = sigma;
                            combined.vertices.tangents.emplace_back(tangent);
                        }
                    }
                    else if (semantic == "TEXCOORD_0")
                    {
                        _ASSERT_EXPR(accessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT &&
                                         accessor.type == TINYGLTF_TYPE_VEC2,
                                     L"Invalid TEXCOORD_0 format.");

                        has_texcoord = true;

                        for (size_t i = 0; i < accessor.count; ++i)
                        {
                            XMFLOAT2 texcoord;
                            memcpy(&texcoord, source.data + i * source.stride, sizeof(XMFLOAT2));

                            combined.vertices.texcoords.emplace_back(texcoord);
                        }
                    }
                    else if (semantic == "COLOR_0")
                    {
                        _ASSERT_EXPR(accessor.type == TINYGLTF_TYPE_VEC3 || accessor.type == TINYGLTF_TYPE_VEC4,
                                     L"Invalid COLOR_0 format.");

                        has_color = true;

                        const int component_count = tinygltf::GetNumComponentsInType(accessor.type);

                        for (size_t i = 0; i < accessor.count; ++i)
                        {
                            const uint8_t* element = source.data + i * source.stride;

                            XMFLOAT4 color(1, 1, 1, 1);

                            switch (accessor.componentType)
                            {
                            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                            {
                                const float scale = accessor.normalized ? 1.0f / 255.0f : 1.0f;

                                const uint8_t* values = reinterpret_cast<const uint8_t*>(element);

                                color.x = values[0] * scale;
                                color.y = values[1] * scale;
                                color.z = values[2] * scale;

                                if (component_count == 4)
                                    color.w = values[3] * scale;
                                break;
                            }
                            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                            {
                                const float scale = accessor.normalized ? 1.0f / 65535.0f : 1.0f;

                                uint16_t values[4] = {};
                                memcpy(values, element, sizeof(uint16_t) * component_count);

                                color.x = values[0] * scale;
                                color.y = values[1] * scale;
                                color.z = values[2] * scale;

                                if (component_count == 4)
                                    color.w = values[3] * scale;
                                break;
                            }
                            case TINYGLTF_COMPONENT_TYPE_FLOAT:
                            {
                                float values[4] = {1, 1, 1, 1};
                                memcpy(values, element, sizeof(float) * component_count);

                                color = XMFLOAT4(values[0], values[1], values[2], values[3]);
                                break;
                            }
                            default:
                                _ASSERT_EXPR(FALSE, L"Unsupported COLOR_0 component type.");
                                break;
                            }

                            combined.vertices.colors.emplace_back(color);
                        }
                    }
                }

                const size_t added_vertices = combined.vertices.positions.size() - old_vertex_count;

                if (added_vertices == 0)
                    continue;

                // 頂点属性が存在しない場合はデフォルト値を補完
                if (!has_normal)
                {
                    combined.vertices.normals.insert(combined.vertices.normals.end(), added_vertices,
                                                     XMFLOAT3(0, 1, 0));
                }

                if (!has_tangent)
                {
                    combined.vertices.tangents.insert(combined.vertices.tangents.end(), added_vertices,
                                                      XMFLOAT4(1, 0, 0, 1));
                }

                if (!has_texcoord)
                {
                    combined.vertices.texcoords.insert(combined.vertices.texcoords.end(), added_vertices,
                                                       XMFLOAT2(0, 0));
                }

                if (!has_color)
                {
                    combined.vertices.colors.insert(combined.vertices.colors.end(), added_vertices,
                                                    XMFLOAT4(1, 1, 1, 1));
                }

                // Indexが存在しないPrimitiveは連番Indexを生成
                if (primitive_indices.empty())
                {
                    primitive_indices.resize(added_vertices);

                    for (size_t i = 0; i < added_vertices; ++i)
                        primitive_indices[i] = static_cast<unsigned int>(i);
                }

                // Indexに結合先の頂点オフセットを加算
                for (unsigned int index : primitive_indices)
                {
                    _ASSERT_EXPR(index < added_vertices, L"Primitive index is out of vertex range.");

                    combined.indices.emplace_back(static_cast<unsigned int>(vertex_offset + index));
                }
            }
        }

        // Dummy Vertex Buffer View
        auto MakeDummy = [](DXGI_FORMAT format)
        {
            BufferView view{};
            view.byte_offset = 0;
            view.size_in_bytes = 0;
            view.format = format;

            switch (format)
            {
            case DXGI_FORMAT_R32G32B32A32_FLOAT:
                view.stride_in_bytes = 16;
                break;
            case DXGI_FORMAT_R32G32_FLOAT:
                view.stride_in_bytes = 8;
                break;
            default:
                view.stride_in_bytes = 0;
                break;
            }

            return view;
        };

        // GPU Buffer生成
        auto CreateGpuBuffer = [&](const void* data, UINT byte_width, UINT bind_flags, ID3D11Buffer** buffer)
        {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = byte_width;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = bind_flags;

            D3D11_SUBRESOURCE_DATA initial_data{};
            initial_data.pSysMem = data;

            const HRESULT hr = device->CreateBuffer(&desc, &initial_data, buffer);

            _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
            return SUCCEEDED(hr);
        };

        // PrimitiveData生成
        for (const auto& entry : combined_buffers)
        {
            const CombinedBuffer& combined = entry.second;

            const size_t vertex_count = combined.vertices.positions.size();

            if (vertex_count == 0)
                continue;

            _ASSERT_EXPR(vertex_count == combined.vertices.normals.size(), L"POSITION / NORMAL count mismatch.");

            _ASSERT_EXPR(vertex_count == combined.vertices.tangents.size(), L"POSITION / TANGENT count mismatch.");

            _ASSERT_EXPR(vertex_count == combined.vertices.texcoords.size(), L"POSITION / TEXCOORD count mismatch.");

            _ASSERT_EXPR(vertex_count == combined.vertices.colors.size(), L"POSITION / COLOR count mismatch.");

            PrimitiveData primitive{};
            primitive.material = entry.first.first;
            primitive.wind_type = combined.wind_type;
            primitive.has_tangent = combined.has_tangent;

            // Index Buffer
            if (!combined.indices.empty())
            {
                primitive.index_buffer_view.format = DXGI_FORMAT_R32_UINT;
                primitive.index_buffer_view.stride_in_bytes = sizeof(UINT);
                primitive.index_buffer_view.size_in_bytes = combined.indices.size() * sizeof(UINT);

                CreateGpuBuffer(combined.indices.data(), static_cast<UINT>(primitive.index_buffer_view.size_in_bytes),
                                D3D11_BIND_INDEX_BUFFER, primitive.index_buffer_view.buffer.ReleaseAndGetAddressOf());
            }

            // POSITION
            {
                BufferView view{};
                view.format = DXGI_FORMAT_R32G32B32_FLOAT;
                view.stride_in_bytes = sizeof(XMFLOAT3);
                view.size_in_bytes = vertex_count * sizeof(XMFLOAT3);

                CreateGpuBuffer(combined.vertices.positions.data(), static_cast<UINT>(view.size_in_bytes),
                                D3D11_BIND_VERTEX_BUFFER, view.buffer.ReleaseAndGetAddressOf());

                primitive.vertex_buffer_views.emplace("POSITION", view);
            }

            // NORMAL
            {
                BufferView view{};
                view.format = DXGI_FORMAT_R32G32B32_FLOAT;
                view.stride_in_bytes = sizeof(XMFLOAT3);
                view.size_in_bytes = vertex_count * sizeof(XMFLOAT3);

                CreateGpuBuffer(combined.vertices.normals.data(), static_cast<UINT>(view.size_in_bytes),
                                D3D11_BIND_VERTEX_BUFFER, view.buffer.ReleaseAndGetAddressOf());

                primitive.vertex_buffer_views.emplace("NORMAL", view);
            }

            // TANGENT
            {
                BufferView view{};
                view.format = DXGI_FORMAT_R32G32B32A32_FLOAT;
                view.stride_in_bytes = sizeof(XMFLOAT4);
                view.size_in_bytes = vertex_count * sizeof(XMFLOAT4);

                CreateGpuBuffer(combined.vertices.tangents.data(), static_cast<UINT>(view.size_in_bytes),
                                D3D11_BIND_VERTEX_BUFFER, view.buffer.ReleaseAndGetAddressOf());

                primitive.vertex_buffer_views.emplace("TANGENT", view);
            }

            // TEXCOORD_0
            {
                BufferView view{};
                view.format = DXGI_FORMAT_R32G32_FLOAT;
                view.stride_in_bytes = sizeof(XMFLOAT2);
                view.size_in_bytes = vertex_count * sizeof(XMFLOAT2);

                CreateGpuBuffer(combined.vertices.texcoords.data(), static_cast<UINT>(view.size_in_bytes),
                                D3D11_BIND_VERTEX_BUFFER, view.buffer.ReleaseAndGetAddressOf());

                primitive.vertex_buffer_views.emplace("TEXCOORD_0", view);
            }

            // COLOR_0
            {
                BufferView view{};
                view.format = DXGI_FORMAT_R32G32B32A32_FLOAT;
                view.stride_in_bytes = sizeof(XMFLOAT4);
                view.size_in_bytes = vertex_count * sizeof(XMFLOAT4);

                CreateGpuBuffer(combined.vertices.colors.data(), static_cast<UINT>(view.size_in_bytes),
                                D3D11_BIND_VERTEX_BUFFER, view.buffer.ReleaseAndGetAddressOf());

                primitive.vertex_buffer_views.emplace("COLOR_0", view);
            }

            out_asset.primitives.emplace_back(std::move(primitive));
        }
    }

    // ---------------- Skins ----------------
    void LoadSkins(const tinygltf::Model& model, ModelAsset& out_asset)
    {
        for (std::vector<tinygltf::Skin>::const_reference skin : model.skins)
        {
            SkinData sd;
            for (auto j : skin.joints)
                sd.joints.push_back(j);
            out_asset.skins.push_back(sd);
        }
    }

    // ---------------- Animations ----------------
    void LoadAnimations(const tinygltf::Model& model, ModelAsset& out_asset)
    {
        for (std::vector<tinygltf::Animation>::const_reference anim : model.animations)
        {
            AnimationData ad;
            ad.name = anim.name;
            for (auto& ch : anim.channels)
            {
                AnimationChannel ac;
                ac.sampler = ch.sampler;
                ac.targetNode = ch.target_node;
                ac.target_path = ch.target_path;
                ad.channels.push_back(ac);
            }
            for (auto& smp : anim.samplers)
            {
                AnimationSampler as;
                as.input = smp.input;
                as.output = smp.output;
                as.interpolation = smp.interpolation;
                ad.samplers.push_back(as);
            }
            ad.duration = 0.f;
            out_asset.animations.push_back(ad);
        }
    }

    DXGI_FORMAT ConvertToDXGIFormat(const tinygltf::Accessor& accessor)
    {
        int numComp = tinygltf::GetNumComponentsInType(accessor.type);
        bool normalized = accessor.normalized;

        switch (accessor.type)
        {
            case TINYGLTF_TYPE_SCALAR:
                switch (accessor.componentType)
                {
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                        return DXGI_FORMAT_R8_UINT;
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                        return DXGI_FORMAT_R16_UINT;
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                        return DXGI_FORMAT_R32_UINT;
                    default:
                        _ASSERT_EXPR(FALSE, L"This accessor component type is not supported.");
                        return DXGI_FORMAT_UNKNOWN;
                }
            case TINYGLTF_TYPE_VEC2:
                switch (accessor.componentType)
                {
                    case TINYGLTF_COMPONENT_TYPE_FLOAT:
                        return DXGI_FORMAT_R32G32_FLOAT;
                    default:
                        _ASSERT_EXPR(FALSE, L"This accessor component type is not supported.");
                        return DXGI_FORMAT_UNKNOWN;
                }
            case TINYGLTF_TYPE_VEC3:
                switch (accessor.componentType)
                {
                    case TINYGLTF_COMPONENT_TYPE_FLOAT:
                        return DXGI_FORMAT_R32G32B32_FLOAT;
                    default:
                        _ASSERT_EXPR(FALSE, L"This accessor component type is not supported.");
                        return DXGI_FORMAT_UNKNOWN;
                }
            case TINYGLTF_TYPE_VEC4:
                switch (accessor.componentType)
                {
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                        return DXGI_FORMAT_R8G8B8A8_UINT;
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                        return DXGI_FORMAT_R16G16B16A16_UINT;
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                        return DXGI_FORMAT_R32G32B32A32_UINT;
                    case TINYGLTF_COMPONENT_TYPE_FLOAT:
                        return DXGI_FORMAT_R32G32B32A32_FLOAT;
                    default:
                        _ASSERT_EXPR(FALSE, L"This accessor component type is not supported.");
                        return DXGI_FORMAT_UNKNOWN;
                }
                break;
            default:
                _ASSERT_EXPR(FALSE, L"This accessor type is not supported.");
                return DXGI_FORMAT_UNKNOWN;
        }
    }

    BufferView MakeBufferView(const tinygltf::Accessor& accessor,
                              const tinygltf::Model& model)
    {
        BufferView bv{};

        const auto& bvSrc = model.bufferViews[accessor.bufferView];

        // --- component size ---
        int componentSize = tinygltf::GetComponentSizeInBytes(accessor.componentType);
        int numComponents = tinygltf::GetNumComponentsInType(accessor.type);

        // --- stride ---
        int stride = accessor.ByteStride(bvSrc);
        if (stride == 0)
            stride = componentSize * numComponents;

        bv.stride_in_bytes = stride;

        // --- size ---
        bv.size_in_bytes = accessor.count * stride;

        // --- DXGI format ---
        bv.format = ConvertToDXGIFormat(accessor);

        return bv;
    }
}

#include "skinned_batch_resource.h"

#include "tinygltf-release/tiny_gltf.h"

#include "engine/system/utility/misc.h"
#include "engine/resource/texture.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <filesystem>
#include <fstream>
#include <stack>

using namespace DirectX;

namespace skinned_batch::resource
{
    using namespace gltf_common;

    // =====================================================================
    // glTF Accessor の読み取りヘルパー
    // =====================================================================
    namespace
    {
        float ReadComponent(const uint8_t* p, int component_type, bool normalized)
        {
            switch (component_type)
            {
                case TINYGLTF_COMPONENT_TYPE_FLOAT:
                {
                    float v;
                    std::memcpy(&v, p, sizeof(v));
                    return v;
                }
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                {
                    const float v = static_cast<float>(*p);
                    return normalized ? v / 255.0f : v;
                }
                case TINYGLTF_COMPONENT_TYPE_BYTE:
                {
                    const float v = static_cast<float>(*reinterpret_cast<const int8_t*>(p));
                    return normalized ? (std::max)(v / 127.0f, -1.0f) : v;
                }
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                {
                    uint16_t s;
                    std::memcpy(&s, p, sizeof(s));
                    const float v = static_cast<float>(s);
                    return normalized ? v / 65535.0f : v;
                }
                case TINYGLTF_COMPONENT_TYPE_SHORT:
                {
                    int16_t s;
                    std::memcpy(&s, p, sizeof(s));
                    const float v = static_cast<float>(s);
                    return normalized ? (std::max)(v / 32767.0f, -1.0f) : v;
                }
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                {
                    uint32_t u;
                    std::memcpy(&u, p, sizeof(u));
                    return static_cast<float>(u);
                }
                default:
                    _ASSERT_EXPR(false, L"Unsupported accessor component type.");
                    return 0.0f;
            }
        }

        // Returns count * numComponents floats. Zero-filled if the accessor has no bufferView.
        std::vector<float> ReadAsFloats(const tinygltf::Model& model, const tinygltf::Accessor& accessor, bool force_normalize = false)
        {
            const int num_components = tinygltf::GetNumComponentsInType(accessor.type);
            std::vector<float> out(accessor.count * num_components, 0.0f);
            if (accessor.bufferView < 0)
            {
                return out;
            }

            const tinygltf::BufferView& bv = model.bufferViews.at(accessor.bufferView);
            const int component_size = tinygltf::GetComponentSizeInBytes(accessor.componentType);
            int stride = accessor.ByteStride(bv);
            if (stride <= 0)
            {
                stride = component_size * num_components;
            }

            const uint8_t* base = model.buffers.at(bv.buffer).data.data() + bv.byteOffset + accessor.byteOffset;
            const bool normalized = accessor.normalized || force_normalize;

            for (size_t i = 0; i < accessor.count; ++i)
            {
                const uint8_t* element = base + i * stride;
                for (int c = 0; c < num_components; ++c)
                {
                    out[i * num_components + c] = ReadComponent(element + c * component_size, accessor.componentType, normalized);
                }
            }
            return out;
        }

        std::vector<uint32_t> ReadIndices(const tinygltf::Model& model, const tinygltf::Accessor& accessor)
        {
            std::vector<uint32_t> out(accessor.count, 0);
            if (accessor.bufferView < 0)
            {
                return out;
            }
            const tinygltf::BufferView& bv = model.bufferViews.at(accessor.bufferView);
            const int component_size = tinygltf::GetComponentSizeInBytes(accessor.componentType);
            int stride = accessor.ByteStride(bv);
            if (stride <= 0)
            {
                stride = component_size;
            }
            const uint8_t* base = model.buffers.at(bv.buffer).data.data() + bv.byteOffset + accessor.byteOffset;

            for (size_t i = 0; i < accessor.count; ++i)
            {
                const uint8_t* p = base + i * stride;
                switch (accessor.componentType)
                {
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                        out[i] = *p;
                        break;
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                    {
                        uint16_t v;
                        std::memcpy(&v, p, sizeof(v));
                        out[i] = v;
                        break;
                    }
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                    {
                        uint32_t v;
                        std::memcpy(&v, p, sizeof(v));
                        out[i] = v;
                        break;
                    }
                    default:
                        _ASSERT_EXPR(false, L"This index format is not supported.");
                        break;
                }
            }
            return out;
        }

        struct Joint4
        {
            uint16_t j[4];
        };
    }

    // =====================================================================
    // Load
    // =====================================================================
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

        // Order matters:
        //   Nodes need Scenes (CumulateTransform),
        //   Meshs need Nodes (global transform / skin) and Skins (joint offset).
        LoadBuffers(model, out_asset);
        LoadScenes(model, out_asset);
        LoadNodes(model, out_asset);
        LoadSkins(model, out_asset);
        LoadMeshs(device, model, out_asset);
        LoadMaterials(device, model, out_asset);
        LoadImages(device, model, out_asset);
        LoadTextures(model, out_asset);
        LoadAnimations(model, out_asset);

        return true;
    }

    // =====================================================================
    // Animation
    // =====================================================================
    namespace
    {
        // Finds the key interval [i0, i1] and interpolation factor f for time.
        void FindKey(const std::vector<float>& t, float time, size_t& i0, size_t& i1, float& f)
        {
            if (t.size() <= 1 || time <= t.front())
            {
                i0 = i1 = 0;
                f = 0.0f;
                return;
            }
            if (time >= t.back())
            {
                i0 = i1 = t.size() - 1;
                f = 0.0f;
                return;
            }
            const size_t i = static_cast<size_t>(std::upper_bound(t.begin(), t.end(), time) - t.begin());
            i1 = i;
            i0 = i - 1;
            const float dt = t[i1] - t[i0];
            f = dt > 0.0f ? (time - t[i0]) / dt : 0.0f;
        }
    }

    void UpdateAnimation(ModelAsset& asset, size_t animation_index, float time_sec)
    {
        if (animation_index >= asset.animations.size())
            return;

        const AnimationData& anim = asset.animations[animation_index];

        const float time = (std::max)(
            0.0f, (std::min)(time_sec, anim.duration));

        // 全ノードを一度だけ初期姿勢に戻す
        for (NodeData& node : asset.nodes)
        {
            node.translation = node.rest_translation;
            node.rotation = node.rest_rotation;
            node.scale = node.rest_scale;
        }

        // ここからチャンネルを適用する
        for (const AnimationChannel& ch : anim.channels)
        {
            if (ch.targetNode < 0 ||
                ch.targetNode >= static_cast<int>(asset.nodes.size()))
                continue;

            if (ch.sampler < 0 ||
                ch.sampler >= static_cast<int>(anim.samplers.size()))
                continue;

            NodeData& node = asset.nodes[ch.targetNode];
            const AnimationSampler& sampler = anim.samplers[ch.sampler];

            const auto times_it = anim.times.find(ch.sampler);
            if (times_it == anim.times.end() || times_it->second.empty())
                continue;

            const std::vector<float>& times = times_it->second;

            const bool cubic = sampler.interpolation == "CUBICSPLINE";
            const bool step = sampler.interpolation == "STEP";
            const size_t stride = cubic ? 3 : 1;
            const size_t offset = cubic ? 1 : 0;

            size_t i0, i1;
            float f;
            FindKey(times, time, i0, i1, f);

            if (step)
                f = 0.0f;

            if (ch.target_path == "translation")
            {
                auto it = anim.translations.find(ch.sampler);
                if (it == anim.translations.end() ||
                    it->second.size() < i1 * stride + offset + 1)
                    continue;

                const XMVECTOR a =
                    XMLoadFloat3(&it->second[i0 * stride + offset]);
                const XMVECTOR b =
                    XMLoadFloat3(&it->second[i1 * stride + offset]);

                XMStoreFloat3(&node.translation, XMVectorLerp(a, b, f));
            }
            else if (ch.target_path == "rotation")
            {
                auto it = anim.rotations.find(ch.sampler);
                if (it == anim.rotations.end() ||
                    it->second.size() < i1 * stride + offset + 1)
                    continue;

                const XMVECTOR a =
                    XMLoadFloat4(&it->second[i0 * stride + offset]);
                const XMVECTOR b =
                    XMLoadFloat4(&it->second[i1 * stride + offset]);

                XMStoreFloat4(
                    &node.rotation,
                    XMQuaternionNormalize(XMQuaternionSlerp(a, b, f)));
            }
            else if (ch.target_path == "scale")
            {
                auto it = anim.scales.find(ch.sampler);
                if (it == anim.scales.end() ||
                    it->second.size() < i1 * stride + offset + 1)
                    continue;

                const XMVECTOR a =
                    XMLoadFloat3(&it->second[i0 * stride + offset]);
                const XMVECTOR b =
                    XMLoadFloat3(&it->second[i1 * stride + offset]);

                XMStoreFloat3(&node.scale, XMVectorLerp(a, b, f));
            }
        }

        CumulateTransform(asset);
    }

    void ComputeJointPalette(const ModelAsset& asset, std::vector<XMFLOAT4X4>& out_palette)
    {
        XMFLOAT4X4 identity;
        XMStoreFloat4x4(&identity, XMMatrixIdentity());
        out_palette.assign(asset.total_joint_count, identity);

        for (const SkinData& skin : asset.skins)
        {
            for (size_t j = 0; j < skin.joints.size(); ++j)
            {
                const int node_index = skin.joints[j];
                if (node_index < 0 || node_index >= static_cast<int>(asset.nodes.size()))
                    continue;

                XMMATRIX ibm = XMMatrixIdentity();
                if (j < skin.inverse_bind_matrices.size())
                {
                    ibm = XMLoadFloat4x4(&skin.inverse_bind_matrices[j]);
                }
                // Row-vector convention: v * inverse_bind * joint_global
                const XMMATRIX global = XMLoadFloat4x4(&asset.nodes[node_index].global_transform);
                XMStoreFloat4x4(&out_palette[skin.joint_offset + j], ibm * global);
            }
        }

        for (size_t i = 0; i < out_palette.size(); ++i)
        {
            const XMFLOAT4X4& m = out_palette[i];
            if (m._11 == 0 && m._22 == 0 && m._33 == 0)
                OutputDebugStringA(("[Skin] zero palette matrix at joint " + std::to_string(i) + "\n").c_str());
        }
    }

    // =====================================================================
    // Meshes (batched by material + skinned flag)
    // =====================================================================
    void LoadMeshs(ID3D11Device* device, const tinygltf::Model& model, ModelAsset& out_asset)
    {
        HRESULT hr = S_OK;

        struct CombinedBuffer
        {
            bool has_tangent = false;

            std::vector<uint32_t> indices;

            std::vector<XMFLOAT3> positions;
            std::vector<XMFLOAT3> normals;
            std::vector<XMFLOAT4> tangents;
            std::vector<XMFLOAT2> texcoords;
            std::vector<XMFLOAT4> colors;
            std::vector<Joint4> joints;
            std::vector<XMFLOAT4> weights;
        };

        std::map<std::pair<int, bool>, CombinedBuffer> combined_buffers;

        for (const NodeData& node : out_asset.nodes)
        {
            if (node.mesh < 0)
            {
                continue;
            }

            const tinygltf::Mesh& gltf_mesh = model.meshes.at(node.mesh);

            for (const tinygltf::Primitive& prim : gltf_mesh.primitives)
            {
                if (prim.mode != -1 && prim.mode != TINYGLTF_MODE_TRIANGLES)
                {
                    continue;
                }

                const auto pos_it = prim.attributes.find("POSITION");
                if (pos_it == prim.attributes.end())
                {
                    continue;
                }
                const tinygltf::Accessor& pos_accessor = model.accessors.at(pos_it->second);
                const size_t vertex_count = pos_accessor.count;
                if (vertex_count == 0)
                {
                    continue;
                }

                const bool skinned =
                    node.skin > -1 &&
                    node.skin < static_cast<int>(out_asset.skins.size()) &&
                    prim.attributes.count("JOINTS_0") > 0 &&
                    prim.attributes.count("WEIGHTS_0") > 0;

                CombinedBuffer& cb = combined_buffers[{prim.material, skinned}];
                const size_t base_vertex = cb.positions.size();

                // Static part is baked (same as static_batch). Skinned part stays in mesh space,
                // because the joint matrices already carry the full transform.
                const XMMATRIX world = skinned ? XMMatrixIdentity() : XMLoadFloat4x4(&node.global_transform);
                XMVECTOR det = XMMatrixDeterminant(world);
                const XMMATRIX normal_matrix = XMMatrixTranspose(XMMatrixInverse(&det, world));
                const bool flip_winding = !skinned && XMVectorGetX(det) < 0.0f;

                // ---- indices ----
                {
                    std::vector<uint32_t> idx;
                    if (prim.indices > -1)
                    {
                        idx = ReadIndices(model, model.accessors.at(prim.indices));
                    }
                    else
                    {
                        idx.resize(vertex_count);
                        for (size_t i = 0; i < vertex_count; ++i)
                            idx[i] = static_cast<uint32_t>(i);
                    }

                    for (size_t i = 0; i + 2 < idx.size(); i += 3)
                    {
                        const uint32_t a = idx[i + 0] + static_cast<uint32_t>(base_vertex);
                        const uint32_t b = idx[i + 1] + static_cast<uint32_t>(base_vertex);
                        const uint32_t c = idx[i + 2] + static_cast<uint32_t>(base_vertex);
                        cb.indices.push_back(a);
                        cb.indices.push_back(flip_winding ? c : b);
                        cb.indices.push_back(flip_winding ? b : c);
                    }
                }

                // ---- POSITION ----
                {
                    const std::vector<float> v = ReadAsFloats(model, pos_accessor);
                    for (size_t i = 0; i < vertex_count; ++i)
                    {
                        XMFLOAT3 p(v[i * 3 + 0], v[i * 3 + 1], v[i * 3 + 2]);
                        if (!skinned)
                        {
                            XMStoreFloat3(&p, XMVector3TransformCoord(XMLoadFloat3(&p), world));
                        }
                        cb.positions.emplace_back(p);
                    }
                }

                // ---- NORMAL ----
                {
                    const auto it = prim.attributes.find("NORMAL");
                    if (it != prim.attributes.end() && model.accessors.at(it->second).count == vertex_count)
                    {
                        const std::vector<float> v = ReadAsFloats(model, model.accessors.at(it->second));
                        for (size_t i = 0; i < vertex_count; ++i)
                        {
                            XMFLOAT3 n(v[i * 3 + 0], v[i * 3 + 1], v[i * 3 + 2]);
                            if (!skinned)
                            {
                                XMStoreFloat3(&n, XMVector3Normalize(XMVector3TransformNormal(XMLoadFloat3(&n), normal_matrix)));
                            }
                            cb.normals.emplace_back(n);
                        }
                    }
                    else
                    {
                        cb.normals.insert(cb.normals.end(), vertex_count, XMFLOAT3(0, 0, 1));
                    }
                }

                // ---- TANGENT ----
                {
                    const auto it = prim.attributes.find("TANGENT");
                    if (it != prim.attributes.end() && model.accessors.at(it->second).count == vertex_count)
                    {
                        const std::vector<float> v = ReadAsFloats(model, model.accessors.at(it->second));
                        cb.has_tangent = true;
                        for (size_t i = 0; i < vertex_count; ++i)
                        {
                            XMFLOAT4 t(v[i * 4 + 0], v[i * 4 + 1], v[i * 4 + 2], v[i * 4 + 3]);
                            if (!skinned)
                            {
                                const float sigma = flip_winding ? -t.w : t.w;
                                XMFLOAT3 xyz(t.x, t.y, t.z);
                                XMStoreFloat3(&xyz, XMVector3Normalize(XMVector3TransformNormal(XMLoadFloat3(&xyz), world)));
                                t = XMFLOAT4(xyz.x, xyz.y, xyz.z, sigma);
                            }
                            cb.tangents.emplace_back(t);
                        }
                    }
                    else
                    {
                        cb.tangents.insert(cb.tangents.end(), vertex_count, XMFLOAT4(1, 0, 0, 1));
                    }
                }

                // ---- TEXCOORD_0 ----
                {
                    const auto it = prim.attributes.find("TEXCOORD_0");
                    if (it != prim.attributes.end() && model.accessors.at(it->second).count == vertex_count)
                    {
                        const std::vector<float> v = ReadAsFloats(model, model.accessors.at(it->second));
                        for (size_t i = 0; i < vertex_count; ++i)
                        {
                            cb.texcoords.emplace_back(v[i * 2 + 0], v[i * 2 + 1]);
                        }
                    }
                    else
                    {
                        cb.texcoords.insert(cb.texcoords.end(), vertex_count, XMFLOAT2(0, 0));
                    }
                }

                // ---- COLOR_0 (VEC3 or VEC4) ----
                {
                    const auto it = prim.attributes.find("COLOR_0");
                    if (it != prim.attributes.end() && model.accessors.at(it->second).count == vertex_count)
                    {
                        const tinygltf::Accessor& a = model.accessors.at(it->second);
                        const int comps = tinygltf::GetNumComponentsInType(a.type);
                        const std::vector<float> v = ReadAsFloats(model, a, true);
                        for (size_t i = 0; i < vertex_count; ++i)
                        {
                            cb.colors.emplace_back(
                                v[i * comps + 0], v[i * comps + 1], v[i * comps + 2],
                                comps == 4 ? v[i * comps + 3] : 1.0f);
                        }
                    }
                    else
                    {
                        cb.colors.insert(cb.colors.end(), vertex_count, XMFLOAT4(0, 0, 0, 1));
                    }
                }

                // ---- JOINTS_0 / WEIGHTS_0 ----
                if (skinned)
                {
                    const uint32_t joint_offset = out_asset.skins[node.skin].joint_offset;

                    const tinygltf::Accessor& ja = model.accessors.at(prim.attributes.at("JOINTS_0"));
                    const tinygltf::Accessor& wa = model.accessors.at(prim.attributes.at("WEIGHTS_0"));
                    const std::vector<float> jv = ReadAsFloats(model, ja);
                    const std::vector<float> wv = ReadAsFloats(model, wa);
                    const bool has_weights = wa.count == vertex_count && ja.count == vertex_count;

                    for (size_t i = 0; i < vertex_count; ++i)
                    {
                        Joint4 j{};
                        XMFLOAT4 w(0, 0, 0, 0);
                        if (has_weights)
                        {
                            for (int k = 0; k < 4; ++k)
                            {
                                j.j[k] = static_cast<uint16_t>(static_cast<uint32_t>(jv[i * 4 + k]) + joint_offset);
                            }
                            w = XMFLOAT4(wv[i * 4 + 0], wv[i * 4 + 1], wv[i * 4 + 2], wv[i * 4 + 3]);
                        }
                        cb.joints.emplace_back(j);

                        const float wsum = w.x + w.y + w.z + w.w;
                        if (wsum < 0.5f || wsum > 1.5f)
                        {
                            char buf[128];
                            sprintf_s(buf, "[Skin] vtx %zu (mesh node '%s') weight sum = %f\n",
                                      i, node.name.c_str(), wsum);
                            OutputDebugStringA(buf);
                        }

                        cb.weights.emplace_back(w);
                    }
                }
                else
                {
                    cb.joints.insert(cb.joints.end(), vertex_count, Joint4{});
                    cb.weights.insert(cb.weights.end(), vertex_count, XMFLOAT4(0, 0, 0, 0));
                }
            }
        }

        // ---- GPU buffers ----
        auto create_buffer = [&](const void* data, size_t size_in_bytes, UINT bind_flags, ID3D11Buffer** out)
        {
            D3D11_BUFFER_DESC desc = {};
            desc.ByteWidth = static_cast<UINT>(size_in_bytes);
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = bind_flags;
            D3D11_SUBRESOURCE_DATA sub = {};
            sub.pSysMem = data;
            HRESULT result = device->CreateBuffer(&desc, &sub, out);
            _ASSERT_EXPR(SUCCEEDED(result), HRTrace(result));
        };

        auto add_vertex_buffer = [&](PrimitiveData& pd, const char* semantic, const void* data,
                                     size_t count, size_t stride, DXGI_FORMAT format)
        {
            BufferView bv;
            bv.format = format;
            bv.stride_in_bytes = stride;
            bv.size_in_bytes = count * stride;
            create_buffer(data, bv.size_in_bytes, D3D11_BIND_VERTEX_BUFFER, bv.buffer.ReleaseAndGetAddressOf());
            pd.vertex_buffer_views.emplace(semantic, std::move(bv));
        };

        for (const auto& kv : combined_buffers)
        {
            const CombinedBuffer& cb = kv.second;
            if (cb.positions.empty() || cb.indices.empty())
            {
                continue;
            }

            _ASSERT_EXPR(cb.positions.size() == cb.normals.size(), L"P != N");
            _ASSERT_EXPR(cb.positions.size() == cb.tangents.size(), L"P != T");
            _ASSERT_EXPR(cb.positions.size() == cb.texcoords.size(), L"P != UV");
            _ASSERT_EXPR(cb.positions.size() == cb.colors.size(), L"P != COLOR");
            _ASSERT_EXPR(cb.positions.size() == cb.joints.size(), L"P != JOINTS");
            _ASSERT_EXPR(cb.positions.size() == cb.weights.size(), L"P != WEIGHTS");

            PrimitiveData pd;
            pd.material = kv.first.first;
            pd.skinned = kv.first.second;
            pd.has_tangent = cb.has_tangent;

            pd.index_buffer_view.format = DXGI_FORMAT_R32_UINT;
            pd.index_buffer_view.stride_in_bytes = sizeof(uint32_t);
            pd.index_buffer_view.size_in_bytes = cb.indices.size() * sizeof(uint32_t);
            create_buffer(cb.indices.data(), pd.index_buffer_view.size_in_bytes, D3D11_BIND_INDEX_BUFFER,
                          pd.index_buffer_view.buffer.ReleaseAndGetAddressOf());

            const size_t n = cb.positions.size();
            add_vertex_buffer(pd, "POSITION", cb.positions.data(), n, sizeof(XMFLOAT3), DXGI_FORMAT_R32G32B32_FLOAT);
            add_vertex_buffer(pd, "NORMAL", cb.normals.data(), n, sizeof(XMFLOAT3), DXGI_FORMAT_R32G32B32_FLOAT);
            add_vertex_buffer(pd, "TANGENT", cb.tangents.data(), n, sizeof(XMFLOAT4), DXGI_FORMAT_R32G32B32A32_FLOAT);
            add_vertex_buffer(pd, "TEXCOORD_0", cb.texcoords.data(), n, sizeof(XMFLOAT2), DXGI_FORMAT_R32G32_FLOAT);
            add_vertex_buffer(pd, "COLOR_0", cb.colors.data(), n, sizeof(XMFLOAT4), DXGI_FORMAT_R32G32B32A32_FLOAT);
            add_vertex_buffer(pd, "JOINTS_0", cb.joints.data(), n, sizeof(Joint4), DXGI_FORMAT_R16G16B16A16_UINT);
            add_vertex_buffer(pd, "WEIGHTS_0", cb.weights.data(), n, sizeof(XMFLOAT4), DXGI_FORMAT_R32G32B32A32_FLOAT);

            out_asset.primitives.push_back(std::move(pd));
        }
    }

    // =====================================================================
    // Skins
    // =====================================================================
    void LoadSkins(const tinygltf::Model& model, ModelAsset& out_asset)
    {
        out_asset.skins.clear();
        out_asset.total_joint_count = 0;

        for (std::vector<tinygltf::Skin>::const_reference skin : model.skins)
        {
            SkinData sd;
            sd.joint_offset = out_asset.total_joint_count;

            for (auto j : skin.joints)
                sd.joints.push_back(j);

            XMFLOAT4X4 identity;
            XMStoreFloat4x4(&identity, XMMatrixIdentity());
            sd.inverse_bind_matrices.assign(sd.joints.size(), identity);

            if (skin.inverseBindMatrices > -1)
            {
                const std::vector<float> v = ReadAsFloats(model, model.accessors.at(skin.inverseBindMatrices));
                const size_t count = (std::min)(v.size() / 16, sd.joints.size());
                for (size_t i = 0; i < count; ++i)
                {
                    // glTF is column-major; same memory layout as the row-vector XMFLOAT4X4 used here.
                    std::memcpy(&sd.inverse_bind_matrices[i], &v[i * 16], sizeof(float) * 16);
                }
            }

            out_asset.total_joint_count += static_cast<uint32_t>(sd.joints.size());
            out_asset.skins.push_back(std::move(sd));
        }
    }

    // =====================================================================
    // Animations
    // =====================================================================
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

            // keyframe times
            for (size_t s = 0; s < ad.samplers.size(); ++s)
            {
                const AnimationSampler& smp = ad.samplers[s];
                if (smp.input < 0)
                    continue;

                std::vector<float> t = ReadAsFloats(model, model.accessors.at(smp.input));
                for (float v : t)
                    ad.duration = (std::max)(ad.duration, v);
                ad.times[static_cast<int>(s)] = std::move(t);
            }

            // keyframe values (per channel, since the target path decides the type)
            for (const AnimationChannel& ac : ad.channels)
            {
                if (ac.sampler < 0 || ac.sampler >= static_cast<int>(ad.samplers.size()))
                    continue;
                const int out_index = ad.samplers[ac.sampler].output;
                if (out_index < 0)
                    continue;

                const std::vector<float> v = ReadAsFloats(model, model.accessors.at(out_index));

                if (ac.target_path == "translation" || ac.target_path == "scale")
                {
                    std::vector<XMFLOAT3> values;
                    values.reserve(v.size() / 3);
                    for (size_t i = 0; i + 2 < v.size(); i += 3)
                        values.emplace_back(v[i], v[i + 1], v[i + 2]);

                    if (ac.target_path == "translation")
                        ad.translations[ac.sampler] = std::move(values);
                    else
                        ad.scales[ac.sampler] = std::move(values);
                }
                else if (ac.target_path == "rotation")
                {
                    std::vector<XMFLOAT4> values;
                    values.reserve(v.size() / 4);
                    for (size_t i = 0; i + 3 < v.size(); i += 4)
                        values.emplace_back(v[i], v[i + 1], v[i + 2], v[i + 3]);
                    ad.rotations[ac.sampler] = std::move(values);
                }
                // "weights" (morph targets) is not supported.
            }

            out_asset.animations.push_back(std::move(ad));
        }
    }
}

#ifndef SKINNED_BATCH_RESOURCE_H_
#define SKINNED_BATCH_RESOURCE_H_

#include <d3d11.h>
#include <wrl.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>

#include <DirectXMath.h>

#include "engine/model/gltf_common.h"

// Forward declaration
namespace tinygltf
{
    class Model;
    struct Accessor;
}

namespace skinned_batch::resource
{
    // 共通の glTF データ型は gltf_common に定義 (static_batch / skinned_batch で共有)
    using gltf_common::BufferView;
    using gltf_common::ImageData;
    using gltf_common::MaterialData;
    using gltf_common::NormalTextureInfo;
    using gltf_common::OcclusionTextureInfo;
    using gltf_common::PbrMetallicRoughness;
    using gltf_common::TextureData;
    using gltf_common::TextureInfo;

    // ---------------- Primitive ----------------
    // One PrimitiveData == one draw call.
    // Batches are split by (material, skinned).
    //   skinned == true  : vertices are in mesh space, JOINTS_0 already
    //                      offset into the shared joint palette.
    //   skinned == false : node global transform is baked into the vertices
    //                      (same as static_batch). JOINTS_0/WEIGHTS_0 are zero.
    struct PrimitiveData
    {
        int material = -1;
        bool has_tangent = false;
        bool skinned = false;

        BufferView index_buffer_view;
        std::map<std::string, BufferView> vertex_buffer_views;
    };

    using gltf_common::AnimationChannel;
    using gltf_common::AnimationSampler;
    using gltf_common::NodeData;
    using gltf_common::SceneData;
    using gltf_common::SkinData;

    struct AnimationData
    {
        std::string name;

        std::vector<AnimationChannel> channels;
        std::vector<AnimationSampler> samplers;

        float duration = 0.f;

        // keyed by sampler index
        std::unordered_map<int, std::vector<float>> times;
        std::unordered_map<int, std::vector<DirectX::XMFLOAT3>> translations;
        std::unordered_map<int, std::vector<DirectX::XMFLOAT4>> rotations;
        std::unordered_map<int, std::vector<DirectX::XMFLOAT3>> scales;
    };

    // ---------------- ModelAsset ----------------
    // 共通部分 (buffers / images / textures / materials / nodes / scenes) は gltf_common::ModelAssetBase
    struct ModelAsset : gltf_common::ModelAssetBase
    {
        std::vector<PrimitiveData> primitives;
        std::vector<SkinData> skins;
        std::vector<AnimationData> animations;
        uint32_t total_joint_count = 0;
    };

    // ---------------- API ----------------
    bool LoadGltfAsset(ID3D11Device* device, const std::string& filename, ModelAsset& out_asset, std::string* out_error);

    // Samples the animation at time_sec (looping) into node TRS, then rebuilds global transforms.
    void UpdateAnimation(ModelAsset& asset, size_t animation_index, float time_sec);

    // Fills out_palette (size == asset.total_joint_count) with
    // inverse_bind_matrix * joint_global_transform for every joint of every skin.
    // Upload this to a structured buffer / cbuffer and index it with JOINTS_0.
    void ComputeJointPalette(const ModelAsset& asset, std::vector<DirectX::XMFLOAT4X4>& out_palette);

    // NOTE: Load order matters: Buffers -> Scenes -> Nodes -> Skins -> Meshs.
    void LoadMeshs(ID3D11Device* device, const tinygltf::Model& model, ModelAsset& out_asset);
    void LoadSkins(const tinygltf::Model& model, ModelAsset& out_asset);
    void LoadAnimations(const tinygltf::Model& model, ModelAsset& out_asset);
}

#endif // !SKINNED_BATCH_RESOURCE_H_

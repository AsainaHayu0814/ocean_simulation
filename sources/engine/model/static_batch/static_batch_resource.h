#ifndef STATIC_BATCH_RESOURCE_H_
#define STATIC_BATCH_RESOURCE_H_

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

namespace static_batch::resource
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
    enum class FoliageWindType : int32_t
    {
        None = 0,
        Tree,
        Bush,
        Grass,
    };

    struct PrimitiveData
    {
        int material = -1;
        bool has_tangent = false;
        int wind_type = 0;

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
    };

    // ---------------- API ----------------
    bool LoadGltfAsset(ID3D11Device* device, const std::string& filename, ModelAsset& out_asset, std::string* out_error);

    void UpdateAnimation(ModelAsset& asset, size_t animation_index, float time_sec);

    void LoadMeshs(ID3D11Device* device, const tinygltf::Model& model, ModelAsset& out_asset);
    void LoadSkins(const tinygltf::Model& model, ModelAsset& out_asset);
    void LoadAnimations(const tinygltf::Model& model, ModelAsset& out_asset);

    DXGI_FORMAT ConvertToDXGIFormat(const tinygltf::Accessor& accessor);

    BufferView MakeBufferView(const tinygltf::Accessor& accessor, const tinygltf::Model& model);
}

#endif // !STATIC_BATCH_RESOURCE_H_

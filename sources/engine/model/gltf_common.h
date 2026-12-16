#ifndef GLTF_COMMON_H_
#define GLTF_COMMON_H_

// static_batch / skinned_batch で共有する glTF アセットの型と読み込み処理。
// 共通部分のみをここに置き、バッチ方式ごとの違い (Mesh / Skin / Animation) は各モジュール側に残す。

#include <d3d11.h>
#include <wrl.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <DirectXMath.h>

namespace tinygltf
{
    class Model;
}

namespace gltf_common
{
    // ---------------- Image ----------------
    struct ImageData
    {
        std::string name;
        int width = 0;
        int height = 0;
        int component = 0;
        int bits = 0;
        std::string mime_type;
        std::string uri;
        std::vector<std::byte> raw;
    };

    // ---------------- Texture ----------------
    struct TextureData
    {
        std::string name;
        int source = -1;
    };

    // ---------------- Material ----------------
    struct TextureInfo
    {
        int index = -1;
        int texcoord = 0;
    };

    struct NormalTextureInfo
    {
        int index = -1;
        int texcoord = 0;
        float scale = 1.0f;
    };

    struct OcclusionTextureInfo
    {
        int index = -1;
        int texcoord = 0;
        float strength = 1.0f;
    };

    struct PbrMetallicRoughness
    {
        float base_color_factor[4] = {1, 1, 1, 1};
        TextureInfo base_color_texture;

        float metallic_factor = 1.0f;
        float roughness_factor = 1.0f;

        TextureInfo metallic_roughness_texture;
    };

    struct MaterialData
    {
        std::string name;

        struct Cbuffer
        {
            float emissive_factor[3];
            int alpha_mode;

            float alpha_cutoff;
            uint32_t double_sided;           
            uint32_t padding;

            PbrMetallicRoughness pbr;
            NormalTextureInfo normal_texture;
            OcclusionTextureInfo occlusion_texture;
            TextureInfo emissive_texture;
        };

        Cbuffer data = {};
    };

    // ---------------- BufferView ----------------
    struct BufferView
    {
        size_t byte_offset = 0;
        size_t size_in_bytes = 0;
        size_t stride_in_bytes = 0;

        DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;

        size_t Count() const
        {
            return stride_in_bytes != 0
                       ? size_in_bytes / stride_in_bytes
                       : 0;
        }
    };

    // ---------------- Node ----------------

    struct NodeData
    {
        std::string name;
        int mesh = -1;
        int skin = -1;        

        // 現在の姿勢（アニメーションで更新する）
        DirectX::XMFLOAT3 translation = {0, 0, 0};
        DirectX::XMFLOAT4 rotation = {0, 0, 0, 1};
        DirectX::XMFLOAT3 scale = {1, 1, 1};

        // 初期姿勢（アニメーション適用前の値を保持する）
        DirectX::XMFLOAT3 rest_translation = {0, 0, 0};
        DirectX::XMFLOAT4 rest_rotation = {0, 0, 0, 1};
        DirectX::XMFLOAT3 rest_scale = {1, 1, 1};

        std::vector<int> children;

        DirectX::XMFLOAT4X4 global_transform = {
            1, 0, 0, 0,
            0, 1, 0, 0,
            0, 0, 1, 0,
            0, 0, 0, 1};
    };

    // ---------------- Scene ----------------
    struct SceneData
    {
        std::string name;
        std::vector<int> nodes;
    };

    // ---------------- Skin ----------------
    struct SkinData
    {
        std::vector<int> joints;
        std::vector<DirectX::XMFLOAT4X4> inverse_bind_matrices;

        // Index of this skin's first joint in the shared palette
        // (palette = all skins' joints concatenated).
        uint32_t joint_offset = 0;
    };

    // ---------------- Animation ----------------
    struct AnimationChannel
    {
        int sampler = -1;
        int targetNode = -1;
        std::string target_path;
    };

    struct AnimationSampler
    {
        int input = -1;
        int output = -1;
        std::string interpolation;
    };

    // ---------------- ModelAsset (共通部分) ----------------
    // static_batch::resource::ModelAsset / skinned_batch::resource::ModelAsset の基底。
    struct ModelAssetBase
    {
        std::string filename;
        std::vector<std::vector<uint8_t>> buffers;

        std::vector<ImageData> images;
        std::vector<TextureData> textures;

        std::vector<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> texture_srvs;

        std::vector<MaterialData> materials;
        std::vector<NodeData> nodes;
        std::vector<SceneData> scenes;

        int default_scene = 0;

        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> material_srv;
    };

    // ---------------- Load ----------------
    // NOTE: 読み込み順序: Buffers -> Scenes -> Nodes (Nodes は Scenes を使って global_transform を計算する)
    void LoadBuffers(const tinygltf::Model& model, ModelAssetBase& out_asset);
    void LoadImages(ID3D11Device* device, const tinygltf::Model& model, ModelAssetBase& out_asset);
    void LoadTextures(const tinygltf::Model& model, ModelAssetBase& out_asset);
    void LoadMaterials(ID3D11Device* device, const tinygltf::Model& model, ModelAssetBase& out_asset);
    void LoadScenes(const tinygltf::Model& model, ModelAssetBase& out_asset);
    void LoadNodes(const tinygltf::Model& model, ModelAssetBase& out_asset);

    // default_scene から辿って各ノードの global_transform を更新する
    void CumulateTransform(ModelAssetBase& asset);
}

#endif // !GLTF_COMMON_H_

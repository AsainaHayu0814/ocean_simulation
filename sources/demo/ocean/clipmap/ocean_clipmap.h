#ifndef OCEAN_CLIPMAP_H_
#define OCEAN_CLIPMAP_H_

#include <cstdint>
#include <string>
#include <vector>
#include <array>
#include <memory>

#include <wrl.h>
#include <d3d11.h>
#include <DirectXMath.h>

#include "engine/math/transform.h"

struct RenderContext;

// ============================================================
// OceanClipmap
// カメラ位置を基準に海面メッシュを配置するクリップマップ。
// 距離に応じたLOD切り替えとインスタンシング描画に対応する。
// ============================================================
class OceanClipmap
{
  public:
    // ========================================================
    // 型定義
    // ========================================================

    // 海面メッシュの頂点データ
    struct Vertex
    {
        DirectX::XMFLOAT3 position;
        DirectX::XMFLOAT3 normal;
        DirectX::XMFLOAT2 uv;
    };

    // 海面メッシュとGPUバッファ
    struct Mesh
    {
        std::string name;
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertex_buffer;
        Microsoft::WRL::ComPtr<ID3D11Buffer> index_buffer;
        // バウンディングボックス
        DirectX::XMFLOAT3 bounds_center{};
        DirectX::XMFLOAT3 bounds_extents{};
    };

    // インスタンシング用のGPU転送データ
    struct OceanInstance
    {
        DirectX::XMFLOAT4X4 world;
        uint32_t lod;              // LOD種別(OceanLOD)
        DirectX::XMFLOAT3 padding; // 16バイト境界合わせ
    };

    // インスタンシング描画に必要な情報
    struct InstanceBatch
    {
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        uint32_t index_count = 0;
        uint32_t instance_count = 0;
    };

    // 海面のLODレベル
    enum class OceanLOD
    {
        LOD_CLOSE,
        LOD_MID,
        LOD_FAR,
    };

    // 隣接するメッシュとの接続辺
    enum Seams
    {
        NONE = 0,
        LEFT = 1,
        RIGHT = 2,
        TOP = 4,
        BOTTOM = 8,
        ALL = LEFT | RIGHT | TOP | BOTTOM
    };

    // クリップマップを構成する海面要素
    struct OceanElement
    {
        Mesh* mesh = nullptr;
        Transform transform;
        OceanLOD lod = OceanLOD::LOD_FAR;
        bool active = true;
    };

    // CLOSE / MID / FAR のLOD数
    static constexpr int kRingLODCount = 3;

  public:
    // ========================================================
    // ライフサイクル・初期化・更新
    // ========================================================

    OceanClipmap();
    ~OceanClipmap();
    // メッシュとGPUリソースを初期化する
    void Initialize();
    // カメラ位置に応じて配置・LOD・インスタンス情報を更新する
    void PrepareRender(const RenderContext& rc);
    // メッシュ設定の変更を確認し、必要に応じて再生成する
    void RefreshMeshes();
    // デバッグ用GUIを描画する
    void DrawGUI();
    // ========================================================
    // Getter
    // ========================================================

    // 中心メッシュを取得する
    const OceanElement& GetCenter() const { return center_; }
    // スカートメッシュを取得する
    const OceanElement& GetSkirt() const { return skirt_; }
    // 指定インデックスのリング／トリムを取得する（範囲外は例外）
    const OceanElement& GetRing(int index) const { return rings_.at(static_cast<size_t>(index)); }
    const OceanElement& GetTrim(int index) const { return trims_.at(static_cast<size_t>(index)); }
    // すべてのリング／トリムを取得する
    const std::vector<OceanElement>& GetRings() const { return rings_; }
    const std::vector<OceanElement>& GetTrims() const { return trims_; }
    // 共通メッシュを取得する。未初期化の場合は空メッシュを返す
    const Mesh& GetCenterMesh() const
    {
        static const Mesh empty{};
        return center_mesh_ ? *center_mesh_ : empty;
    }
    const Mesh& GetRingMesh() const
    {
        static const Mesh empty{};
        return ring_mesh_ ? *ring_mesh_ : empty;
    }
    const Mesh& GetTrimMesh() const
    {
        static const Mesh empty{};
        return trim_mesh_ ? *trim_mesh_ : empty;
    }
    const Mesh& GetSkirtMesh() const
    {
        static const Mesh empty{};
        return skirt_mesh_ ? *skirt_mesh_ : empty;
    }

    // トリムのインスタンスバッチを取得する
    const InstanceBatch& GetTrimBatch() const { return trim_batch_; }
    // リングのLOD別メッシュ／インスタンスバッチを取得する
    const Mesh* GetRingMeshLOD(int index) const;
    const InstanceBatch& GetRingBatchLOD(int index) const;
    // 現在のクリップマップのスナップ位置を取得する
    const DirectX::XMFLOAT3& GetSnappedPosition() const { return snapped_position_; }

  private:
    // ========================================================
    // クリップマップ構築
    // ========================================================

    // カメラ位置を基準にクリップマップ全体を構築する
    void BuildLayout(const RenderContext& rc);
    void BuildCenter(const DirectX::XMFLOAT3& viewer_pos, int active_levels);
    // リングとトリムを配置し、最外周のスナップ位置を返す
    DirectX::XMFLOAT3 BuildRingsAndTrims(const DirectX::XMFLOAT3& viewer_pos, int active_levels);
    // 指定LODのトリム／リング／スカートを配置する
    void BuildTrim(int index, int grid_size, float scale, const DirectX::XMFLOAT3& center_offset,
                   const DirectX::XMFLOAT3& snapped_position, const DirectX::XMFLOAT3& previous_snapped_position);
    void BuildRing(int index, float scale, const DirectX::XMFLOAT3& center_offset,
                   const DirectX::XMFLOAT3& snapped_position);
    void BuildSkirt(const DirectX::XMFLOAT3& snapped_position);
    // 各要素のワールド変換行列を更新する
    void UpdateTransforms();
    // ========================================================
    // LOD・座標計算
    // ========================================================

    // カメラ高度に応じて使用するLODを選択する
    void SelectLods(const RenderContext& rc);
    // 指定レベルのメッシュスケール／配置オフセットを計算する
    float ClipLevelScale(int level, int activeLevels) const;
    DirectX::XMFLOAT3 OffsetFromCenter(int level, int active_levels) const;
    // 等比数列の和とグリッドへのスナップ位置を計算する
    float GeometricProgressionSum(float b0, float q, int n1, int n2) const;
    DirectX::XMFLOAT3 Snap(DirectX::XMFLOAT3 coords, float scale) const;
    // LOD種別・グリッドサイズ・有効LOD数を取得する
    OceanLOD GetLOD(int lod_level) const;
    // グリッド一辺の頂点数 = 4 * vertex_density_ + 1
    int GridSize() const;
    int ActiveLodLevels(const RenderContext& rc) const;
    // LOD種別を配列インデックスに変換する
    static constexpr int LodIndex(OceanLOD lod) { return static_cast<int>(lod); }
    // ========================================================
    // メッシュ生成・結合
    // ========================================================

    // 2つのメッシュを指定した変換行列で結合する
    void AppendMesh(Mesh& dst, const Mesh& src, const DirectX::XMMATRIX& transform);
    // 平面・トリム・スカート・LOD別リングのメッシュを生成する
    Mesh CreatePlaneMesh(int width, int height, float length_scale, Seams seams = Seams::NONE, int triangle_shift = 0,
                         int step = 1);
    Mesh CreateTrimMesh(int k, float length_scale);
    Mesh CreateSkirtMesh(int k, float outer_border_scale);
    Mesh CreateRingMeshLOD(int k, float length_scale, int step);
    // ========================================================
    // GPUリソース・要素・インスタンシング
    // ========================================================

    // メッシュの頂点／インデックスバッファを生成する
    void CreateMeshBuffer(ID3D11Device* device, Mesh& mesh);
    // 共有メッシュとLOD別リングメッシュを生成する
    void CreateSharedMeshes(ID3D11Device* device, int k);
    void CreateRingLodMeshes(ID3D11Device* device, int k);
    // すべてのメッシュとGPUリソースを生成する
    void InstantiateMeshes(ID3D11Device* device);
    // インスタンスバッファを生成する
    bool CreateInstanceBuffer(ID3D11Device* device, InstanceBatch& batch, uint32_t index_count);
    // OceanElementと各配置要素を生成する
    OceanElement CreateElement(Mesh* mesh, OceanLOD lod);
    void CreateElements();
    // 描画対象の要素からインスタンスデータをGPUバッファへ書き込む
    void WriteInstances(ID3D11DeviceContext* immediate_context, const std::vector<OceanElement>& elements,
                        InstanceBatch& batch, int lod_filter = -1);

  private:
    // ========================================================
    // 定数・LOD設定
    // ========================================================

    // リング中間部の頂点間隔(CLOSE / MID / FAR)。
    // 外周・内周の頂点間隔はLODによらず固定なので、1以上の任意の値にできる。
    static constexpr int kRingSteps[kRingLODCount] = {1, 2, 4};
    // LODの切り替え条件
    struct LodPolicy
    {
        int close_max_level = 2;    // CLOSEを使用する最大レベル
        int mid_max_level = 4;      // MIDを使用する最大レベル
        float height_scale = 1.7f;  // カメラ高度に対する切り替え感度
        float height_offset = 1.0f; // 高度計算の補正値
    };

    // カメラ高度が上がるほど有効な段数が減り、各段のスケールが大きくなる(少ない段数で同じ範囲を覆う)
    LodPolicy lod_policy_;
    int cached_active_levels_ = -1; // 追従OFF時にLOD段数を固定するための前回値(-1=未算出)
    // ========================================================
    // メッシュリソース
    // ========================================================

    std::shared_ptr<Mesh> center_mesh_;                               // 中心メッシュ
    std::shared_ptr<Mesh> ring_mesh_;                                 // 基準リングメッシュ（CLOSE）
    std::shared_ptr<Mesh> trim_mesh_;                                 // トリムメッシュ
    std::shared_ptr<Mesh> skirt_mesh_;                                // スカートメッシュ
    std::array<std::shared_ptr<Mesh>, kRingLODCount> ring_mesh_lods_; // LOD別リングメッシュ
    // ========================================================
    // 海面要素
    // ========================================================

    OceanElement center_;             // 中心メッシュ
    OceanElement skirt_;              // 最外周スカート
    std::vector<OceanElement> rings_; // リング
    std::vector<OceanElement> trims_; // トリム
    // ========================================================
    // インスタンシングリソース
    // ========================================================

    InstanceBatch trim_batch_; // トリム用インスタンスバッチ
    std::array<InstanceBatch, kRingLODCount> ring_batches_lod_;
    // ========================================================
    // 配置・クリップマップ設定
    // ========================================================

    DirectX::XMFLOAT4 trim_rotations_[4];                     // トリムの回転パターン
    DirectX::XMFLOAT3 snapped_position_ = {0.0f, 0.0f, 0.0f}; // 前回のスナップ位置
    float length_scale_ = 10.0f;                              // 基本メッシュスケール
    int vertex_density_ = 15;                                 // グリッドの頂点密度
    int clip_levels_ = 8;                                     // クリップマップのLOD段数
    float skirt_size_ = 20.0f;                                // スカートのサイズ
    // メッシュ再生成判定用の前回設定値
    int previous_vertex_density_ = 0;
    float previous_skirt_size_ = 0.0f;
    // ========================================================
    // デバッグ・配置設定
    // ========================================================

    bool follow_camera_ = true;                             // カメラに追従するか
    DirectX::XMFLOAT3 fixed_position_ = {0.0f, 0.0f, 0.0f}; // 固定配置位置
};

// Seams同士をビット演算で結合する
inline constexpr OceanClipmap::Seams operator|(OceanClipmap::Seams a, OceanClipmap::Seams b)
{
    return static_cast<OceanClipmap::Seams>(static_cast<int>(a) | static_cast<int>(b));
}

#endif // OCEAN_CLIPMAP_H_
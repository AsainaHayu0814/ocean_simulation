#include "ocean_clipmap.h"

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <limits>
#include <unordered_map>
#include <utility>

#include <imgui.h>

#include "engine/core/graphics.h"
#include "engine/system/utility/misc.h"
#include "engine/system/utility/imgui_helper.h"
#include "engine/renderer/render_context.h"

using namespace DirectX;
using namespace ImGuiHelper;

OceanClipmap::OceanClipmap()
{
    // トリム回転パターン
    trim_rotations_[0] = {0.0f, XM_PI, 0.0f, 1.0f};
    trim_rotations_[1] = {0.0f, XM_PIDIV2, 0.0f, 1.0f};
    trim_rotations_[2] = {0.0f, XM_PI * 1.5f, 0.0f, 1.0f};
    trim_rotations_[3] = {0.0f, 0.0f, 0.0f, 1.0f};
    // 再生成判定用設定
    previous_vertex_density_ = vertex_density_;
    previous_skirt_size_ = skirt_size_;
}

OceanClipmap::~OceanClipmap() {}

void OceanClipmap::Initialize()
{
    auto* device = Graphics::Instance().GetDevice();
    InstantiateMeshes(device);
}

void OceanClipmap::PrepareRender(const RenderContext& rc)
{
    if (!rc.immediate_context || !center_mesh_ || !trim_mesh_)
        return;
    // メッシュ生成
    BuildLayout(rc);
    // LOD選択
    SelectLods(rc);
    // インスタンスバッファ更新
    for (int lod = 0; lod < kRingLODCount; ++lod)
        WriteInstances(rc.immediate_context, rings_, ring_batches_lod_[lod], lod);
    WriteInstances(rc.immediate_context, trims_, trim_batch_);
}

void OceanClipmap::RefreshMeshes()
{
    // メッシュ再生成
    if (static_cast<int>(rings_.size()) != clip_levels_ || static_cast<int>(trims_.size()) != clip_levels_ ||
        previous_vertex_density_ != vertex_density_ || previous_skirt_size_ != skirt_size_)
    {
        auto* device = Graphics::Instance().GetDevice();
        if (!device)
            return;
        InstantiateMeshes(device);
        previous_vertex_density_ = vertex_density_;
        previous_skirt_size_ = skirt_size_;
    }
}

void OceanClipmap::DrawGUI()
{
    if (ImGui::CollapsingHeader(L("Clipmap Settings", "クリップマップ設定"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        bool regenerate = false;
        if (ImGui::TreeNodeEx(L("Basic Settings", "基本設定"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloat(L("Length Scale", "スケール"), &length_scale_, 0.1f, 1.0f, 100.0f);
            regenerate |= ImGui::SliderInt(L("Vertex Density", "頂点密度"), &vertex_density_, 4, 64);
            regenerate |= ImGui::SliderInt(L("Clip Levels", "クリップレベル数"), &clip_levels_, 1, 12);
            regenerate |= ImGui::DragFloat(L("Skirt Size", "スカートサイズ"), &skirt_size_, 0.1f, 1.0f, 100.0f);
            ImGui::TreePop();
        }

        if (ImGui::TreeNodeEx(L("Placement Settings", "配置設定"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Checkbox(L("Follow Camera", "カメラに追従"), &follow_camera_);
            if (!follow_camera_)
                ImGui::DragFloat3(L("Fixed Position", "固定位置"), &fixed_position_.x, 0.1f);
            ImGui::TreePop();
        }

        if (ImGui::TreeNodeEx(L("LOD Settings", "LOD設定"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::SliderInt(L("CLOSE Max Level", "近距離 最大レベル"), &lod_policy_.close_max_level, 0, clip_levels_);
            ImGui::SliderInt(L("MID Max Level", "中距離 最大レベル"), &lod_policy_.mid_max_level, 0, clip_levels_);
            lod_policy_.mid_max_level = std::max(lod_policy_.mid_max_level, lod_policy_.close_max_level);
            ImGui::TreePop();
        }

        if (regenerate)
            RefreshMeshes();
    }

#ifdef _DEBUG
    if (ImGui::CollapsingHeader(L("Debug", "デバッグ"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Text("%s : %d", L("Grid Size", "グリッドサイズ"), GridSize());
        // 既存のデバッグ表示をここに配置
    }
#endif
}

const OceanClipmap::Mesh* OceanClipmap::GetRingMeshLOD(int index) const
{
    if (index < 0 || index >= kRingLODCount)
        return nullptr;
    return ring_mesh_lods_[index].get();
}

const OceanClipmap::InstanceBatch& OceanClipmap::GetRingBatchLOD(int index) const
{
    return ring_batches_lod_[std::clamp(index, 0, kRingLODCount - 1)];
}

void OceanClipmap::BuildLayout(const RenderContext& rc)
{
    // LODレベルを取得
    int active_levels = cached_active_levels_;
    // 追従ON: 毎フレーム高度から有効段数を更新 / OFF: 初回のみ算出して固定する
    if (follow_camera_)
    {
        active_levels = ActiveLodLevels(rc);
        cached_active_levels_ = active_levels;
    }
    else if (active_levels < 0)
    {
        // 初回は現在のカメラ位置から取得
        active_levels = ActiveLodLevels(rc);
        cached_active_levels_ = active_levels;
    }

    // ビューアの位置
    const DirectX::XMFLOAT3 viewer_pos = follow_camera_ ? rc.camera_position : fixed_position_;
    BuildCenter(viewer_pos, active_levels);
    const DirectX::XMFLOAT3 skirt_anchor = BuildRingsAndTrims(viewer_pos, active_levels);
    BuildSkirt(skirt_anchor);
    UpdateTransforms();
}

void OceanClipmap::BuildCenter(const DirectX::XMFLOAT3& viewer_pos, int active_levels)
{
    // クリップマップのスケールを取得
    // 中心メッシュは格子(scale*2)にスナップして配置する。カメラ移動で頂点が動く(泳ぐ)のを防ぐため
    const float scale = ClipLevelScale(-1, active_levels);
    // 中心メッシュのスナップ位置を取得
    snapped_position_ = Snap(viewer_pos, scale * 2.0f);
    // 中心メッシュのオフセットを取得
    const DirectX::XMFLOAT3 center_offset = OffsetFromCenter(-1, active_levels);
    // 中心メッシュの位置を設定
    center_.transform.SetPosition({snapped_position_.x + center_offset.x, snapped_position_.y + center_offset.y,
                                   snapped_position_.z + center_offset.z});
    // 中心メッシュのスケールを設定
    center_.transform.SetScale({scale, 1.0f, scale});
}

DirectX::XMFLOAT3 OceanClipmap::BuildRingsAndTrims(const DirectX::XMFLOAT3& viewer_pos, int active_levels)
{
    using namespace DirectX;
    // クリップマップのスナップ位置を取得
    XMFLOAT3 previous_snapped_position = snapped_position_;
    // クリップマップのグリッドサイズを取得
    const int grid_size = GridSize();
    for (int i = 0; i < clip_levels_; ++i)
    {
        // 内側の段から外側へ順に配置する。同じ中心でスナップ位置が段ごとに異なる
        // 有効LOD判定
        const bool active = (i < active_levels);
        rings_[i].active = active;
        trims_[i].active = active;
        // 有効でない場合はスキップ
        if (!active)
            continue;
        // スケールとオフセットを取得
        const float scale = ClipLevelScale(i, active_levels);
        const XMFLOAT3 center_offset = OffsetFromCenter(i, active_levels);
        // スナップ位置を取得
        const XMFLOAT3 lod_snapped_position = Snap(viewer_pos, scale * 2.0f);
        BuildTrim(i, grid_size, scale, center_offset, lod_snapped_position, previous_snapped_position);
        BuildRing(i, scale, center_offset, lod_snapped_position);
        // スナップ位置を更新
        previous_snapped_position = lod_snapped_position;
    }

    return previous_snapped_position;
}

void OceanClipmap::BuildTrim(int index, int grid_size, float scale, const DirectX::XMFLOAT3& center_offset,
                             const DirectX::XMFLOAT3& snapped_position,
                             const DirectX::XMFLOAT3& previous_snapped_position)
{
    using namespace DirectX;
    // トリムの位置を計算
    XMFLOAT3 trim_position = {center_offset.x + snapped_position.x + scale * (grid_size - 1) * 0.5f, 0.0f,
                              center_offset.z + snapped_position.z + scale * (grid_size - 1) * 0.5f};
    // トリムの回転を判定
    // 内側/外側のスナップ位置の差で、L字トリムの向き(4通り)を決める。段ごとに格子が1マスずれる隙間を埋める役割
    const int shift_x = (previous_snapped_position.x - snapped_position.x) < FLT_EPSILON ? 1 : 0;
    const int shift_z = (previous_snapped_position.z - snapped_position.z) < FLT_EPSILON ? 1 : 0;
    // トリムの位置を更新
    trim_position.x += shift_x * (grid_size + 1) * scale;
    trim_position.z += shift_z * (grid_size + 1) * scale;
    trims_[index].transform.SetPosition(trim_position);
    trims_[index].transform.SetRotation(trim_rotations_[shift_x + 2 * shift_z]);
    trims_[index].transform.SetScale({scale, 1.0f, scale});
}

void OceanClipmap::BuildRing(int index, float scale, const DirectX::XMFLOAT3& center_offset,
                             const DirectX::XMFLOAT3& snapped_position)
{
    rings_[index].transform.SetPosition(
        {snapped_position.x + center_offset.x, 0.0f, snapped_position.z + center_offset.z});
    rings_[index].transform.SetScale({scale, 1.0f, scale});
}

void OceanClipmap::BuildSkirt(const DirectX::XMFLOAT3& snapped_position)
{
    // スカートのスケールを計算
    // 最外周の外側に巨大な枠を置き、水平線まで海面が続いて見えるようにする
    const float scale = length_scale_ * 2.0f * powf(2.0f, static_cast<float>(clip_levels_));
    // スカートのオフセットを計算
    const float skirt_offset = scale * (skirt_size_ + 0.5f - 0.5f / GridSize());
    skirt_.transform.SetPosition({-skirt_offset + snapped_position.x, 0.0f, -skirt_offset + snapped_position.z});
    skirt_.transform.SetScale({scale, 1.0f, scale});
}

void OceanClipmap::UpdateTransforms()
{
    center_.transform.UpdateTransform();
    for (auto& ring : rings_)
        ring.transform.UpdateTransform();
    for (auto& trim : trims_)
        trim.transform.UpdateTransform();
    skirt_.transform.UpdateTransform();
}

void OceanClipmap::SelectLods(const RenderContext& rc)
{
    const int active_levels = std::clamp(cached_active_levels_, 0, clip_levels_);
    // 有効段数と段ごとのレベルからLOD種別(CLOSE/MID/FAR)を決める
    // 中央メッシュ
    center_.lod = GetLOD(clip_levels_ - active_levels - 1);
    // リング・トリム
    for (int i = 0; i < clip_levels_; ++i)
    {
        rings_[i].lod = GetLOD(clip_levels_ - active_levels + i);
        trims_[i].lod = GetLOD(clip_levels_ - active_levels + i);
    }

    // スカート
    skirt_.lod = OceanLOD::LOD_FAR;

#if 0 // テスト用にすべて最高解像度にしたとき

    center_.lod = OceanLOD::LOD_CLOSE;
    for (int i = 0; i < clip_levels_; ++i)
    {
        rings_[i].lod  = OceanLOD::LOD_CLOSE;
        trims_[i].lod  = OceanLOD::LOD_CLOSE;
    }
    skirt_.lod = OceanLOD::LOD_CLOSE;

#endif
}

float OceanClipmap::ClipLevelScale(int level, int activeLevels) const
{
    // 1段外側ごとにスケールが2倍になる。有効段数が減ると全体が粗くなる
    return length_scale_ / GridSize() * powf(2.0f, static_cast<float>(clip_levels_ - activeLevels + level + 1));
}

DirectX::XMFLOAT3 OceanClipmap::OffsetFromCenter(int level, int active_levels) const
{
    // 段の左下角のオフセット。内側の段の合計幅(等比数列の和)だけ外側にずらす
    float offset = (powf(2.0f, static_cast<float>(clip_levels_)) +
                    GeometricProgressionSum(2, 2, clip_levels_ - active_levels + level + 1, clip_levels_ - 1)) *
                   length_scale_ / GridSize() * (GridSize() - 1) * 0.5f;
    return {-offset, 0, -offset};
}

float OceanClipmap::GeometricProgressionSum(float b0, float q, int n1, int n2) const
{
    return b0 / (1.0f - q) * (powf(q, static_cast<float>(n2)) - powf(q, static_cast<float>(n1)));
}

DirectX::XMFLOAT3 OceanClipmap::Snap(DirectX::XMFLOAT3 coords, float scale) const
{
    // scale刻みの格子へ切り下げ/切り上げでスナップ。x と z で丸め方向が異なる点に注意。yは0固定
    if (coords.x >= 0)
    {
        coords.x = floorf(coords.x / scale) * scale;
    }
    else
    {
        coords.x = ceilf((coords.x - scale + 1) / scale) * scale;
    }

    if (coords.z < 0)
    {
        coords.z = floorf(coords.z / scale) * scale;
    }
    else
    {
        coords.z = ceilf((coords.z - scale + 1) / scale) * scale;
    }

    coords.y = 0;
    return coords;
}

OceanClipmap::OceanLOD OceanClipmap::GetLOD(int lod_level) const
{
    if (lod_level <= lod_policy_.close_max_level)
        return OceanLOD::LOD_CLOSE;
    if (lod_level <= lod_policy_.mid_max_level)
        return OceanLOD::LOD_MID;
    return OceanLOD::LOD_FAR;
}

int OceanClipmap::ActiveLodLevels(const RenderContext& rc) const
{
    // カメラ高度が2倍になるごとに有効段数が1減る
    const float h = fabsf(rc.camera_position.y);
    int lod = static_cast<int>(log2f((lod_policy_.height_scale * h + lod_policy_.height_offset) / length_scale_));
    lod = std::clamp(lod, 0, clip_levels_);
    return clip_levels_ - lod;
}

int OceanClipmap::GridSize() const
{
    return 4 * vertex_density_ + 1;
}

// ------------------------------------------------------------
// リングメッシュ(同心の正方形ループ方式)
//
// ・外周ループ: 頂点間隔2(隣接する外側レベルの内周と合う)
// ・内周ループ: 頂点間隔1(トリム・内側ブロックの外周と合う)
// ・中間ループ: 頂点間隔 step(LODで間引く)
// 外周・内周の頂点間隔はLODに依存しないため、カメラ位置による
// 格子のずれが起きても継ぎ目は割れない。
// ------------------------------------------------------------

namespace
{
struct RingLoopMesh
{
    std::vector<int> x;
    std::vector<int> z;
    std::vector<uint32_t> indices;
};

struct LoopPoint
{
    std::pair<int, int> pos;
    int side = 0;     // 0:下 1:右 2:上 3:左
    int progress = 0; // 辺に沿った進行方向の座標
};

// 0からextentまでstep刻みの座標を生成
std::vector<int> MakeLatticeCoords(int extent, int step)
{
    std::vector<int> coords;
    coords.push_back(0);
    for (int p = step; p < extent; p += step)
        coords.push_back(p);
    if (coords.back() != extent)
        coords.push_back(extent);
    return coords;
}

// 正方形の閉じたループを生成
std::vector<LoopPoint> MakeLoopPoints(int size, int radius, int spacing)
{
    const int length = size - 2 * radius;
    const auto coords = MakeLatticeCoords(length, spacing);
    std::vector<LoopPoint> points;
    // 下辺：左から右
    for (int d : coords)
        points.push_back({{radius + d, radius}, 0, radius + d});
    // 右辺：下から上
    for (size_t i = 1; i < coords.size(); ++i)
        points.push_back({{size - radius, radius + coords[i]}, 1, radius + coords[i]});
    // 上辺：右から左
    for (int i = static_cast<int>(coords.size()) - 2; i >= 0; --i)
        points.push_back({{radius + coords[i], size - radius}, 2, size - (radius + coords[i])});
    // 左辺：上から下
    for (int i = static_cast<int>(coords.size()) - 2; i >= 1; --i)
        points.push_back({{radius, radius + coords[i]}, 3, size - (radius + coords[i])});
    // 始点に戻る
    points.push_back({points.front().pos, 3, size - radius});
    return points;
}

// 同心ループ間を三角形化
RingLoopMesh BuildRingLoopMesh(int k, int step)
{
    RingLoopMesh mesh;
    step = std::max(step, 1);
    const int size = 2 * k;
    const int half = (k - 1) / 2;
    // 半径を生成
    std::vector<int> radii;
    radii.push_back(0);
    for (int r = step; r < half; r += step)
        radii.push_back(r);
    if (radii.back() != half)
        radii.push_back(half);
    const int loop_count = static_cast<int>(radii.size());
    // 外周・中間・内周の頂点間隔
    std::vector<int> spacing(loop_count, step);
    spacing.front() = 2;
    spacing.back() = 1;
    // 頂点共有
    std::unordered_map<int, uint32_t> vertex_map;
    auto get_vertex = [&](const std::pair<int, int>& p) -> uint32_t
    {
        const int key = p.first * (size + 1) + p.second;
        auto it = vertex_map.find(key);
        if (it != vertex_map.end())
            return it->second;
        const uint32_t index = static_cast<uint32_t>(mesh.x.size());
        mesh.x.push_back(p.first);
        mesh.z.push_back(p.second);
        vertex_map.emplace(key, index);
        return index;
    };

    // 三角形追加
    auto add_triangle = [&](uint32_t a, uint32_t b, uint32_t c)
    {
        const long long ax = mesh.x[a];
        const long long az = mesh.z[a];
        const long long bx = mesh.x[b];
        const long long bz = mesh.z[b];
        const long long cx = mesh.x[c];
        const long long cz = mesh.z[c];
        const long long det = (bx - ax) * (cz - az) - (bz - az) * (cx - ax);
        // 面積0の三角形を除外
        if (det == 0)
            return;
        // 巻き順を統一
        if (det > 0)
            std::swap(b, c);
        mesh.indices.push_back(a);
        mesh.indices.push_back(b);
        mesh.indices.push_back(c);
    };

    // 隣接するループを接続
    for (int j = 0; j + 1 < loop_count; ++j)
    {
        const auto outer = MakeLoopPoints(size, radii[j], spacing[j]);
        const auto inner = MakeLoopPoints(size, radii[j + 1], spacing[j + 1]);
        const int lo = radii[j + 1];
        const int hi = size - radii[j + 1];
        auto key = [&](const LoopPoint& p) { return std::make_pair(p.side, std::clamp(p.progress, lo, hi)); };

        size_t i = 0;
        size_t m = 0;
        while (i + 1 < outer.size() || m + 1 < inner.size())
        {
            const uint32_t a = get_vertex(outer[i].pos);
            const uint32_t b = get_vertex(inner[m].pos);
            bool advance_outer;
            if (i + 1 >= outer.size())
                advance_outer = false;
            else if (m + 1 >= inner.size())
                advance_outer = true;
            else
                advance_outer = key(outer[i + 1]) <= key(inner[m + 1]);
            if (advance_outer)
            {
                add_triangle(a, b, get_vertex(outer[i + 1].pos));
                ++i;
            }
            else
            {
                add_triangle(a, b, get_vertex(inner[m + 1].pos));
                ++m;
            }
        }
    }

    return mesh;
}
} // namespace

void OceanClipmap::AppendMesh(Mesh& dst, const Mesh& src, const DirectX::XMMATRIX& transform)
{
    using namespace DirectX;
    // 頂点追加
    uint32_t base_vertex = static_cast<uint32_t>(dst.vertices.size());
    for (const Vertex& v : src.vertices)
    {
        Vertex out = v;
        XMVECTOR pos = XMLoadFloat3(&v.position);
        pos = XMVector3TransformCoord(pos, transform);
        XMStoreFloat3(&out.position, pos);
        dst.vertices.push_back(out);
    }

    // インデックス追加
    for (uint32_t idx : src.indices)
    {
        dst.indices.push_back(idx + base_vertex);
    }
}

OceanClipmap::Mesh OceanClipmap::CreatePlaneMesh(int width, int height, float length_scale, Seams seams,
                                                 int triangle_shift, int step)
{
    Mesh mesh;
    mesh.name = "clipmap plane";
    if (width <= 0 || height <= 0)
        return mesh;

    step = std::max(step, 1);

    // step 1 -> 2 / step 2 -> 4 / step 4 -> 8 
    // T字接合の継ぎ目割れを防ぐため、端の頂点は粗い格子に揃える
    const int seam_interval = step * 2;

    // 0からextentまでstep刻みの座標を生成
    auto make_coordinates = [step](int extent)
    {
        std::vector<int> c;
        c.push_back(0);
        for (int p = step; p < extent; p += step)
            c.push_back(p);
        if (c.back() != extent)
            c.push_back(extent);
        return c;
    };

    // 端の頂点だけ粗い格子(seam_interval)へ揃え、隣接メッシュとの継ぎ目割れ(T字接合)を防ぐ
    const std::vector<int> xs = make_coordinates(width);
    const std::vector<int> zs = make_coordinates(height);
    const int nx = static_cast<int>(xs.size());
    const int nz = static_cast<int>(zs.size());
    mesh.vertices.resize(static_cast<size_t>(nx) * nz);
    mesh.indices.reserve(static_cast<size_t>(nx - 1) * (nz - 1) * 6);
    // 継ぎ目のスナップで同位置になった頂点が作る縮退三角形を除外するための判定
    auto same_position = [](const Vertex& a, const Vertex& b)
    {
        constexpr float eps = 0.00001f;
        return fabsf(a.position.x - b.position.x) < eps && fabsf(a.position.z - b.position.z) < eps;
    };

    auto add_triangle = [&](uint32_t a, uint32_t b, uint32_t c)
    {
        if (same_position(mesh.vertices[a], mesh.vertices[b]) || same_position(mesh.vertices[b], mesh.vertices[c]) ||
            same_position(mesh.vertices[c], mesh.vertices[a]))
            return;
        mesh.indices.push_back(a);
        mesh.indices.push_back(b);
        mesh.indices.push_back(c);
    };

    for (int iz = 0; iz < nz; ++iz)
    {
        for (int ix = 0; ix < nx; ++ix)
        {
            int x = xs[ix];
            int z = zs[iz];
            const bool bottom = iz == 0 && (seams & Seams::BOTTOM);
            const bool top = iz == nz - 1 && (seams & Seams::TOP);
            const bool left = ix == 0 && (seams & Seams::LEFT);
            const bool right = ix == nx - 1 && (seams & Seams::RIGHT);
            if (bottom || top)
                x = (x / seam_interval) * seam_interval;
            if (left || right)
                z = (z / seam_interval) * seam_interval;
            Vertex v{};
            v.position = {x * length_scale, 0.0f, z * length_scale};
            v.normal = {0.0f, 1.0f, 0.0f};
            v.uv = {static_cast<float>(x) / width, static_cast<float>(z) / height};
            mesh.vertices[ix + iz * nx] = v;
        }
    }

    for (int iz = 0; iz < nz - 1; ++iz)
    {
        for (int ix = 0; ix < nx - 1; ++ix)
        {
            const uint32_t a = ix + iz * nx;
            const uint32_t b = a + nx;
            const uint32_t c = b + 1;
            const uint32_t d = a + 1;
            if ((iz + ix + triangle_shift) % 2 == 0)
            {
                add_triangle(a, b, c);
                add_triangle(a, c, d);
            }
            else
            {
                add_triangle(a, b, d);
                add_triangle(d, b, c);
            }
        }
    }

    return mesh;
}

OceanClipmap::Mesh OceanClipmap::CreateTrimMesh(int k, float length_scale)
{
    using namespace DirectX;
    Mesh mesh;
    mesh.name = "clipmap trim";
    // L字型: 横帯(k+1 x 1)と縦帯(1 x k)を結合する
    // 領域生成
    Mesh horizontal = CreatePlaneMesh(k + 1, 1, length_scale, Seams::NONE, 1);
    Mesh vertical = CreatePlaneMesh(1, k, length_scale, Seams::NONE, 1);
    // メッシュ結合
    AppendMesh(mesh, horizontal, XMMatrixTranslation((-k - 1.0f) * length_scale, 0.0f, -length_scale));
    AppendMesh(mesh, vertical, XMMatrixTranslation(-length_scale, 0.0f, (-k - 1.0f) * length_scale));
    return mesh;
}

OceanClipmap::Mesh OceanClipmap::CreateSkirtMesh(int k, float outer_border_scale)
{
    using namespace DirectX;
    Mesh mesh;
    mesh.name = "clipmap skirt";
    // 3x3の枠(角4 + 辺4)。中央は中心メッシュ側が担当するため空
    // パーツ生成
    Mesh quad = CreatePlaneMesh(1, 1, 1);
    Mesh h_strip = CreatePlaneMesh(k, 1, 1);
    Mesh v_strip = CreatePlaneMesh(1, k, 1);
    // スケール設定
    XMFLOAT3 corner_quad_scale = {outer_border_scale, 1.0f, outer_border_scale};
    XMFLOAT3 mid_quad_scale_vert = {1.0f / k, 1.0f, outer_border_scale};
    XMFLOAT3 mid_quad_scale_hor = {outer_border_scale, 1.0f, 1.0f / k};
    // 左上角
    AppendMesh(mesh, quad, XMMatrixScaling(corner_quad_scale.x, corner_quad_scale.y, corner_quad_scale.z));
    // 上辺
    AppendMesh(mesh, h_strip,
               XMMatrixScaling(mid_quad_scale_vert.x, mid_quad_scale_vert.y, mid_quad_scale_vert.z) *
                   XMMatrixTranslation(outer_border_scale, 0, 0));
    // 右上角
    AppendMesh(mesh, quad,
               XMMatrixScaling(corner_quad_scale.x, corner_quad_scale.y, corner_quad_scale.z) *
                   XMMatrixTranslation(outer_border_scale + 1, 0, 0));
    // 左辺
    AppendMesh(mesh, v_strip,
               XMMatrixScaling(mid_quad_scale_hor.x, mid_quad_scale_hor.y, mid_quad_scale_hor.z) *
                   XMMatrixTranslation(0, 0, outer_border_scale));
    // 右辺
    AppendMesh(mesh, v_strip,
               XMMatrixScaling(mid_quad_scale_hor.x, mid_quad_scale_hor.y, mid_quad_scale_hor.z) *
                   XMMatrixTranslation(outer_border_scale + 1, 0, outer_border_scale));
    // 左下角
    AppendMesh(mesh, quad,
               XMMatrixScaling(corner_quad_scale.x, corner_quad_scale.y, corner_quad_scale.z) *
                   XMMatrixTranslation(0, 0, outer_border_scale + 1));
    // 下辺
    AppendMesh(mesh, h_strip,
               XMMatrixScaling(mid_quad_scale_vert.x, mid_quad_scale_vert.y, mid_quad_scale_vert.z) *
                   XMMatrixTranslation(outer_border_scale, 0, outer_border_scale + 1));
    // 右下角
    AppendMesh(mesh, quad,
               XMMatrixScaling(corner_quad_scale.x, corner_quad_scale.y, corner_quad_scale.z) *
                   XMMatrixTranslation(outer_border_scale + 1, 0, outer_border_scale + 1));
    return mesh;
}

OceanClipmap::Mesh OceanClipmap::CreateRingMeshLOD(int k, float length_scale, int step)
{
    Mesh mesh;
    mesh.name = "clipmap ring LOD";
    // 外周・内周は固定間隔、中間だけ step で間引いた同心ループのメッシュ
    const RingLoopMesh loops = BuildRingLoopMesh(k, step);
    const float size = static_cast<float>(2 * k);
    mesh.vertices.resize(loops.x.size());
    for (size_t i = 0; i < loops.x.size(); ++i)
    {
        const float x = static_cast<float>(loops.x[i]);
        const float z = static_cast<float>(loops.z[i]);
        Vertex v{};
        v.position = {x * length_scale, 0.0f, z * length_scale};
        v.normal = {0.0f, 1.0f, 0.0f};
        v.uv = {x / size, z / size};
        mesh.vertices[i] = v;
    }
    mesh.indices = loops.indices;
    return mesh;
}

void OceanClipmap::CreateMeshBuffer(ID3D11Device* device, Mesh& mesh)
{
    if (!device)
        return;
    mesh.vertex_buffer.Reset();
    mesh.index_buffer.Reset();
    // メッシュチェック
    if (mesh.vertices.empty() || mesh.indices.empty())
        return;
    HRESULT hr;
    // 頂点バッファ
    {
        D3D11_BUFFER_DESC vb_desc{};
        vb_desc.ByteWidth = static_cast<UINT>(sizeof(Vertex) * mesh.vertices.size());
        vb_desc.Usage = D3D11_USAGE_DEFAULT;
        vb_desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        vb_desc.CPUAccessFlags = 0;
        vb_desc.MiscFlags = 0;
        D3D11_SUBRESOURCE_DATA vb_data{};
        vb_data.pSysMem = mesh.vertices.data();
        hr = device->CreateBuffer(&vb_desc, &vb_data, mesh.vertex_buffer.GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }

    // インデックスバッファ
    {
        D3D11_BUFFER_DESC ib_desc{};
        ib_desc.ByteWidth = static_cast<UINT>(sizeof(uint32_t) * mesh.indices.size());
        ib_desc.Usage = D3D11_USAGE_DEFAULT;
        ib_desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
        ib_desc.CPUAccessFlags = 0;
        ib_desc.MiscFlags = 0;
        D3D11_SUBRESOURCE_DATA ib_data{};
        ib_data.pSysMem = mesh.indices.data();
        hr = device->CreateBuffer(&ib_desc, &ib_data, mesh.index_buffer.GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }
}

void OceanClipmap::CreateSharedMeshes(ID3D11Device* device, int k)
{
    center_mesh_ = std::make_shared<Mesh>(CreatePlaneMesh(2 * k, 2 * k, 1.0f, Seams::ALL));
    trim_mesh_ = std::make_shared<Mesh>(CreateTrimMesh(k, 1.0f));
    skirt_mesh_ = std::make_shared<Mesh>(CreateSkirtMesh(k, skirt_size_));
    CreateMeshBuffer(device, *center_mesh_);
    CreateMeshBuffer(device, *trim_mesh_);
    CreateMeshBuffer(device, *skirt_mesh_);
}

void OceanClipmap::CreateRingLodMeshes(ID3D11Device* device, int k)
{
    for (int lod = 0; lod < kRingLODCount; ++lod)
    {
        ring_mesh_lods_[lod] = std::make_shared<Mesh>(CreateRingMeshLOD(k, 1.0f, kRingSteps[lod]));
        CreateMeshBuffer(device, *ring_mesh_lods_[lod]);
        CreateInstanceBuffer(device, ring_batches_lod_[lod],
                             static_cast<uint32_t>(ring_mesh_lods_[lod]->indices.size()));
    }

    // 既存の共通リングメッシュGetterとの互換性を維持する
    ring_mesh_ = ring_mesh_lods_[0];
}

void OceanClipmap::InstantiateMeshes(ID3D11Device* device)
{
    if (!device)
        return;
    const int k = GridSize();
    CreateSharedMeshes(device, k);
    CreateRingLodMeshes(device, k);
    CreateElements();
    CreateInstanceBuffer(device, trim_batch_, static_cast<uint32_t>(trim_mesh_->indices.size()));
}

bool OceanClipmap::CreateInstanceBuffer(ID3D11Device* device, InstanceBatch& batch, uint32_t index_count)
{
    batch.index_count = index_count;
    batch.instance_count = 0;
    batch.buffer.Reset();
    if (!device || clip_levels_ <= 0)
        return false;
    // 1段につき1インスタンス。毎フレームMapで書き換えるDYNAMIC頂点バッファ
    const size_t buffer_size = sizeof(OceanInstance) * static_cast<size_t>(clip_levels_);
    if (buffer_size > static_cast<size_t>((std::numeric_limits<UINT>::max)()))
        return false;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(buffer_size);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    const HRESULT hr = device->CreateBuffer(&desc, nullptr, batch.buffer.ReleaseAndGetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    if (FAILED(hr))
    {
        batch.buffer.Reset();
        return false;
    }

    return true;
}

OceanClipmap::OceanElement OceanClipmap::CreateElement(Mesh* mesh, OceanLOD lod)
{
    OceanElement element;
    element.mesh = mesh;
    element.lod = lod;
    element.transform.SetCoordinateSystem(Transform::CoordinateSystem::LHS_Y_UP);
    return element;
}

void OceanClipmap::CreateElements()
{
    center_ = CreateElement(center_mesh_.get(), OceanLOD::LOD_FAR);
    skirt_ = CreateElement(skirt_mesh_.get(), OceanLOD::LOD_FAR);
    rings_.clear();
    trims_.clear();
    rings_.reserve(clip_levels_);
    trims_.reserve(clip_levels_);
    for (int i = 0; i < clip_levels_; ++i)
    {
        rings_.push_back(CreateElement(ring_mesh_lods_[0].get(), OceanLOD::LOD_CLOSE));
        trims_.push_back(CreateElement(trim_mesh_.get(), OceanLOD::LOD_FAR));
    }
}

void OceanClipmap::WriteInstances(ID3D11DeviceContext* immediate_context, const std::vector<OceanElement>& elements,
                                  InstanceBatch& batch, int lod_filter)
{
    batch.instance_count = 0;
    if (!immediate_context || !batch.buffer || clip_levels_ <= 0)
        return;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = immediate_context->Map(batch.buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr))
        return;
    // 有効な要素のワールド行列とLODをインスタンスデータとして詰める。lod_filter指定時は該当LODのみ
    auto* dst = static_cast<OceanInstance*>(mapped.pData);
    uint32_t count = 0;
    const uint32_t capacity = static_cast<uint32_t>(clip_levels_);
    for (const auto& element : elements)
    {
        if (!element.active)
            continue;
        if (lod_filter >= 0 && LodIndex(element.lod) != lod_filter)
            continue;
        // インスタンスバッファの確保数を超えないようにする
        if (count >= capacity)
            break;
        dst[count].world = element.transform.GetWorld();
        dst[count].lod = static_cast<uint32_t>(element.lod);
        dst[count].padding = {};
        ++count;
    }

    immediate_context->Unmap(batch.buffer.Get(), 0);
    batch.instance_count = count;
}
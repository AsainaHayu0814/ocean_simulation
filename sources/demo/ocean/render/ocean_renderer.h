#ifndef OCEAN_RENDERER_H_
#define OCEAN_RENDERER_H_

#include <array>
#include <memory>

#include <d3d11.h>
#include <DirectXMath.h>

#include "demo/ocean/clipmap/ocean_clipmap.h"

// 前方宣言
struct RenderContext;

template <typename T> class ConstantBuffer;

// クリップマップの各メッシュを描画する。中心/スカートは単体描画、リング/トリムはLODごとのインスタンス描画
class OceanRenderer
{
  public:
    // 海面シェーダーへ渡すSRV一式。※現状は未使用で、描画時は RenderContext の resources.ocean を参照する
    struct OceanRenderResources
    {
        // VS
        std::array<ID3D11ShaderResourceView*, 3> displacement_srvs{};
        // PS
        std::array<ID3D11ShaderResourceView*, 3> derivative_srvs{};
        std::array<ID3D11ShaderResourceView*, 3> turbulence_srvs{};
        // 波紋
        ID3D11ShaderResourceView* ripple_derivative_srv = nullptr;
    };

    struct OceanObjectConstants
    {
        DirectX::XMFLOAT4X4 world;
        int lod_mode = -1; // メッシュのLOD種別(-1=未指定)
        int is_debug;      // 1: ワイヤーフレーム表示用
        DirectX::XMFLOAT2 padding;
    };

  public:
    OceanRenderer(ID3D11Device* device);
    ~OceanRenderer();
    // 通常描画
    void Render(const RenderContext& rc, const OceanClipmap& clipmap);
    // GBuffer描画
    void RenderGBuffer(const RenderContext& rc, const OceanClipmap& clipmap);
    void RenderWireframe(const RenderContext& rc, const OceanClipmap& clipmap);
    // デバッグGUI描画
    void DrawGUI();

  public:
    // リソース設定
    void SetResources(const OceanRenderResources& resources) { resources_ = resources; }

    // デバッグワイヤーフレーム描画設定
    void SetWireframe(bool enable) { debug_wire_ = enable; }

    bool IsWireframeEnabled() const { return debug_wire_; }

  private:
    // 描画処理
    void DrawElement(ID3D11DeviceContext* immediate_context, const OceanClipmap::OceanElement& element,
                     bool is_debug = false);
    // インスタンシング描画処理
    void DrawInstanced(ID3D11DeviceContext* immediate_context, const OceanClipmap::Mesh& mesh,
                       const OceanClipmap::InstanceBatch& batch);
    // シェーダーリソース設定
    void BindVSResources(ID3D11DeviceContext* immediate_context, const RenderContext& rc);
    void BindPSResources(ID3D11DeviceContext* immediate_context, const RenderContext& rc);

  private:
    // 定数バッファ
    std::unique_ptr<ConstantBuffer<OceanObjectConstants>> ocean_obj_cb_;
    OceanRenderResources resources_{};
    // デバッグ用
    // 以下は描画対象のON/OFF(デバッグ用)
    bool debug_wire_ = false;
    bool debug_draw_center_ = true;
    bool debug_draw_rings_ = true;
    bool debug_draw_trims_ = true;
    bool debug_draw_skirt_ = true;
};

#endif
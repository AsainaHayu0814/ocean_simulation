#ifndef BOAT_RENDER_COMPONENT_H_
#define BOAT_RENDER_COMPONENT_H_

#include "engine/component/component.h"
#include "engine/renderer/irenderable.h"
#include "engine/editor/editor_gui.h"

#include <DirectXMath.h>
#include <memory>

struct ID3D11Device;
struct RenderContext;

class ShapeRenderer;

namespace static_batch
{
class StaticBatchModel;
}

// ボートのモデル描画と水面マスクの管理を行うコンポーネント
class BoatRenderer : public Component, public IRenderable
{
  public:
    // Direct3D11デバイスを受け取って初期化する
    explicit BoatRenderer(ID3D11Device* device);
    ~BoatRenderer() override;

    // GameObjectのTransformをモデルに反映する
    void Update(float elapsed_time) override;

    // シャドウマップ用の描画を行う
    void RenderShadow(const RenderContext& rc) override;

    // GBuffer用の描画を行う
    void RenderGBuffer(const RenderContext& rc) override;

    // デバッグ用の形状を描画する
    void RenderDebug(const RenderContext& rc, ShapeRenderer* renderer) override;

    // インスペクターに表示する名前を取得する
    const char* GetInspectorName() const override { return "Boat Renderer"; }

    // インスペクターのGUIを表示する
    void DrawInspector() override;

    // ボートの基準位置を取得する
    DirectX::XMFLOAT3 GetBasePosition() const { return base_position_; }

    // ボートの基準位置を設定する
    void SetBasePosition(const DirectX::XMFLOAT3& position);

    // ボートの現在位置を取得する
    DirectX::XMFLOAT3 GetPosition() const;

    // ボートの回転を取得する
    DirectX::XMFLOAT4 GetRotation() const;

    // ボートのスケールを取得する
    DirectX::XMFLOAT3 GetScale() const;

    // ボートのスケール係数を取得する
    float GetScaleFactor() const;

    // ボートの位置を設定する
    void SetPosition(const DirectX::XMFLOAT3& position);

    // ボートの回転を設定する
    void SetRotation(const DirectX::XMFLOAT4& rotation);

    // ボートのTransformを水面マスクに反映する
    void SyncWaterMask();

  private:
    std::unique_ptr<static_batch::StaticBatchModel> model_;      // ボート本体のモデル
    std::unique_ptr<static_batch::StaticBatchModel> water_mask_; // 水面マスク用のモデル

    DirectX::XMFLOAT3 base_position_{};                         // ボートの基準位置
    DirectX::XMFLOAT3 water_query_center_ = {0.0f, 0.0f, 0.0f}; // 水面問い合わせ範囲の中心位置
    DirectX::XMFLOAT3 water_query_size_ = {13.0f, 4.0f, 4.0f};  // 水面問い合わせ範囲のサイズ

    bool debug_draw_ = false; // 水面問い合わせ範囲のデバッグ描画の有効・無効
};

#endif // !BOAT_RENDER_COMPONENT_H_
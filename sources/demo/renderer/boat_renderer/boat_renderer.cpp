#include "boat_renderer.h"

#include <d3d11.h>
#include <imgui.h>
#include "engine/editor/editor_gui.h"

#include "engine/core/graphics.h"
#include "engine/core/render_state.h"
#include "engine/system/shape_renderer/shape_renderer.h"
#include "engine/system/utility/imgui_helper.h"
#include "engine/object/game_object.h"

#include "engine/model/static_batch/static_batch_model.h"
#include "engine/renderer/render_context.h"

using namespace DirectX;
using namespace ImGuiHelper;

BoatRenderer::BoatRenderer(ID3D11Device* device)
{
    // ボート本体のモデルを生成
    model_ = std::make_unique<static_batch::StaticBatchModel>(
        device, "./resources/models/wooden_boat__lowpoly_free/scene.gltf", "boat_model");

    // 水面マスク用のモデルを生成
    water_mask_ = std::make_unique<static_batch::StaticBatchModel>(
        device, "./resources/models/wooden_boat__lowpoly_free/boat_dummy.gltf", "boat_water_mask");

    // モデルの初期位置を基準位置として保存
    base_position_ = model_->GetTransform().GetPosition();
}

BoatRenderer::~BoatRenderer() {}

void BoatRenderer::Update(float elapsed_time)
{
    // モデルまたはGameObjectが存在しない場合は処理しない
    if (!model_ || !GetGameObject())
        return;

    // GameObject側のTransformを取得
    const auto& source = GetGameObject()->GetTransform();
    auto& destination = model_->GetTransform();

    // GameObjectの位置・回転・スケールをモデルに反映
    destination.SetPosition(source.GetPosition());
    destination.SetRotation(source.GetRotation());
    destination.SetScale(source.GetScale());
    destination.SetScaleFactor(source.GetScaleFactor());

    // モデルのワールド変換行列を更新
    model_->UpdateTransform();

    // 水面マスクのTransformをボートに同期
    SyncWaterMask();
}

XMFLOAT3 BoatRenderer::GetPosition() const
{
    return model_->GetTransform().GetPosition();
}

XMFLOAT4 BoatRenderer::GetRotation() const
{
    return model_->GetTransform().GetRotation();
}

XMFLOAT3 BoatRenderer::GetScale() const
{
    return model_->GetTransform().GetScale();
}

float BoatRenderer::GetScaleFactor() const
{
    return model_->GetTransform().GetScaleFactor();
}

void BoatRenderer::SetPosition(const DirectX::XMFLOAT3& position)
{
    // モデルの位置とワールド変換行列を更新
    model_->GetTransform().SetPosition(position);
    model_->GetTransform().UpdateTransform();

    // GameObjectが存在する場合は位置を同期
    if (GetGameObject())
    {
        GetGameObject()->GetTransform().SetPosition(position);
    }

    // 水面マスクのTransformを同期
    SyncWaterMask();
}

void BoatRenderer::SetRotation(const DirectX::XMFLOAT4& rotation)
{
    // モデルの回転とワールド変換行列を更新
    model_->GetTransform().SetRotation(rotation);
    model_->GetTransform().UpdateTransform();

    // GameObjectが存在する場合は回転を同期
    if (GetGameObject())
    {
        GetGameObject()->GetTransform().SetRotation(rotation);
    }

    // 水面マスクのTransformを同期
    SyncWaterMask();
}


void BoatRenderer::SetBasePosition(const XMFLOAT3& position)
{
    // 基準位置を保存
    base_position_ = position;

    // モデルの位置とワールド変換行列を更新
    model_->GetTransform().SetPosition(position);
    model_->GetTransform().UpdateTransform();

    // GameObjectが存在する場合は位置を同期
    if (GetGameObject())
    {
        GetGameObject()->GetTransform().SetPosition(position);
    }

    // 水面マスクのTransformを同期
    SyncWaterMask();
}

// ボート本体のTransformを水面マスクに反映する
void BoatRenderer::SyncWaterMask()
{
    // モデルまたは水面マスクが存在しない場合は処理しない
    if (!model_ || !water_mask_)
        return;

    auto& ship = model_->GetTransform();
    auto& mask = water_mask_->GetTransform();

    // ボート本体の位置・回転・スケールを水面マスクに反映
    mask.SetPosition(ship.GetPosition());
    mask.SetRotation(ship.GetRotation());
    mask.SetScale(ship.GetScale());
    mask.SetScaleFactor(ship.GetScaleFactor());

    // 水面マスクのワールド変換行列を更新
    mask.UpdateTransform();
}

void BoatRenderer::RenderGBuffer(const RenderContext& rc)
{
    // コンポーネントが無効な場合は描画しない
    if (!IsEnabled())
        return;

    auto* rs = Graphics::Instance().GetRenderState();

    // 水面マスクを描画
    if (water_mask_)
    {
        // 表裏両面を描画し、ステンシルバッファに書き込む設定
        rs->SetRasterizerState(RenderState::RasterizerState::SOLID_CULL_NONE);
        rs->SetDepthStencilState(RenderState::DepthState::STENCIL_WRITE, 0);

        water_mask_->RenderDepth(rc);
    }

    // 通常の深度テストと深度書き込みを有効にする
    rs->SetDepthStencilState(RenderState::DepthState::TEST_WRITE, 0);

    // ボート本体をGBufferに描画
    model_->RenderGBuffer(rc);
}

void BoatRenderer::RenderDebug(const RenderContext& rc, ShapeRenderer* renderer)
{
    // コンポーネントが無効な場合は描画しない
    if (!IsEnabled())
        return;

    // 描画先、デバッグ描画設定、モデルのいずれかが無効なら処理しない
    if (!renderer || !debug_draw_ || !model_)
        return;

    using namespace DirectX;

    const auto& transform = model_->GetTransform();
    const XMFLOAT3 position = transform.GetPosition();
    const XMFLOAT4 rotation4 = transform.GetRotation();

    // ボートの回転から回転行列を生成
    const XMMATRIX rotation = XMMatrixRotationRollPitchYaw(rotation4.x, rotation4.y, rotation4.z);

    // 水面問い合わせ範囲の中心位置をボートの回転で変換
    XMVECTOR center = XMLoadFloat3(&water_query_center_);
    center = XMVector3TransformNormal(center, rotation);

    // 変換した中心位置にボートのワールド位置を加算
    center += XMLoadFloat3(&position);

    // 計算した中心位置をXMFLOAT3に変換
    XMFLOAT3 debug_position;
    XMStoreFloat3(&debug_position, center);

    // ボートの回転角度をデバッグ描画用に取得
    const XMFLOAT3 debug_rotation = {rotation4.x, rotation4.y, rotation4.z};

    // 水面問い合わせ範囲をボックスとして描画
    renderer->RenderBox(rc, debug_position, debug_rotation,
                        {water_query_size_.x * 0.5f, water_query_size_.y * 0.5f, water_query_size_.z * 0.5f},
                        {1.0f, 0.0f, 0.0f, 1.0f});
}

void BoatRenderer::RenderShadow(const RenderContext& rc)
{
    // コンポーネントが無効な場合は描画しない
    if (!IsEnabled())
        return;

    // モデルが存在する場合はシャドウを描画
    if (model_)
        model_->RenderShadow(rc);
}

void BoatRenderer::DrawInspector()
{
    // 水面問い合わせ範囲のデバッグ描画を切り替える
    // 位置・回転・スケールは GameObject の Transform で編集する
    ImGui::Checkbox(L("Debug Draw", "デバッグ描画"), &debug_draw_);
}
#include "box_water_query_component.h"

#include "demo/ocean/ocean_system.h"
#include "demo/ocean/query/water_query_handle.h"

#include "engine/object/game_object.h"
#include "engine/editor/editor_gui.h"
#include "engine/core/graphics.h"
#include "engine/system/shape_renderer/shape_renderer.h"
#include "engine/system/utility/imgui_helper.h"
#include "engine/renderer/render_context.h"

#include <DirectXMath.h>

using namespace DirectX;

BoxWaterQueryComponent::BoxWaterQueryComponent(OceanSystem* ocean_system) : ocean_system_(ocean_system) {}

BoxWaterQueryComponent::~BoxWaterQueryComponent()
{
    Finalize();
}

void BoxWaterQueryComponent::Initialize()
{
    // OceanSystemが存在しない場合、または既にクエリが作成されている場合は終了
    // 同じコンポーネントから重複してクエリを登録しないため
    if (!ocean_system_ || query_)
        return;

    // OceanSystemにクエリを登録し、水面情報を取得できるようにする
    query_ = ocean_system_->CreateQuery();

    if (query_)
    {
        // クエリの範囲を設定
        // 水面の一点だけでなく、一定の広さを持つ範囲の情報を取得するため
        query_->SetSize(size_.x, size_.z);

        // 現在のTransformなどを反映し、最初のクエリ位置を設定
        UpdateQuery();
    }
}

void BoxWaterQueryComponent::Update(float elapsed_time)
{
    // GameObjectの移動や回転に合わせて、毎フレームクエリの位置を更新するため
    UpdateQuery();
}

void BoxWaterQueryComponent::Finalize()
{
    if (ocean_system_ && query_)
    {
        // OceanSystemに登録したクエリを削除し、不要になったクエリが残らないようにする
        ocean_system_->RemoveQuery(query_);

        // 削除済みのクエリを誤って参照しないようにする
        query_ = nullptr;
    }
}

void BoxWaterQueryComponent::DrawInspector()
{
    using EditorGui::T;

    EditorGui::Header(T("Settings", "設定"));

    // SetSizeを通してサイズを変更し、値の制限とクエリの更新を行う
    XMFLOAT3 size = size_;
    if (EditorGui::Vec3(T("Size", "サイズ"), &size))
        SetSize(size);

    // SetCenterを通して中心位置を変更し、クエリを更新
    XMFLOAT2 center = center_;
    if (EditorGui::Vec2(T("Center", "中心"), &center))
        SetCenter(center);

    // 有効なクエリが存在しない場合は、サンプル結果を表示しない
    if (!IsValid())
        return;

    EditorGui::Header(T("Sample", "サンプル"));

    // 同じ名前のウィジェットが他の場所にあってもIDが重複しないようにする
    ImGui::PushID("Sample");

    // クエリから取得したサンプル結果を参照
    const auto& s = query_->GetSample();

    // クエリの中心位置
    EditorGui::ReadOnlyVec3("Center", s.center);

    EditorGui::Space(2.0f);

    // 水面の向きを確認できるよう、各方向のベクトルを表示
    EditorGui::ReadOnlyVec3("Forward", s.forward);
    EditorGui::ReadOnlyVec3("Right", s.right);
    EditorGui::ReadOnlyVec3("Up", s.up);

    EditorGui::Space(2.0f);

    // クエリ範囲の四隅の情報を表示し、範囲全体のサンプル状態を確認できるようにする
    EditorGui::ReadOnlyVec3("Front Left", s.front_left);
    EditorGui::ReadOnlyVec3("Front Right", s.front_right);
    EditorGui::ReadOnlyVec3("Back Left", s.back_left);
    EditorGui::ReadOnlyVec3("Back Right", s.back_right);

    ImGui::PopID();
}

// クエリの中心位置を設定 ----------------------------------------
// 中心位置を変更したときに、次の水面サンプリング位置にも反映する
// center : クエリの中心位置（XZ座標）
// -----------------------------------------------------------
void BoxWaterQueryComponent::SetCenter(const XMFLOAT2& center)
{
    center_ = center;
    UpdateQuery();
}

// クエリのサイズを設定 ------------------------------------------
// クエリ範囲が負の大きさにならないように制限し、水面クエリに反映
// size : クエリのサイズ（X・Y・Z方向）
// -----------------------------------------------------------
void BoxWaterQueryComponent::SetSize(DirectX::XMFLOAT3 size)
{
    // 負のサイズは範囲として不正になるため、各軸を0以上に制限
    size_ = {(std::max)(0.0f, size.x), (std::max)(0.0f, size.y), (std::max)(0.0f, size.z)};

    // クエリが作成済みの場合は、変更した範囲を反映
    if (query_)
    {
        query_->SetSize(size_.x, size_.z);
    }

    // サイズ変更後のクエリ位置を更新
    UpdateQuery();
}

// クエリの位置と範囲を更新 --------------------------------------
// GameObjectのTransformまたはワールドアンカーを基準に、クエリの位置を決定
// -----------------------------------------------------------
void BoxWaterQueryComponent::UpdateQuery()
{
    // クエリまたはGameObjectが存在しない場合は、位置を更新できないため終了
    if (!query_ || !GetGameObject())
        return;

    // ワールドアンカーが有効な場合は、Transformの位置や回転を使わずにクエリを更新する
    // 例えば、船の位置を水面クエリの結果から決める場合、
    // 船のTransformをクエリ位置に使うと、クエリ結果が船の位置に影響する循環関係が発生する
    // それを防ぐため、船のTransformとは独立した固定のワールド座標を基準にする
    if (use_world_anchor_)
    {
        // ワールドアンカーにクエリのローカル中心位置を加算して設定
        query_->SetCenter({world_anchor_.x + center_.x, world_anchor_.y + center_.y});

        // クエリの範囲を設定
        query_->SetSize(size_.x, size_.z);
        return;
    }

    const auto& transform = GetGameObject()->GetTransform();

    // GameObjectのワールド位置と回転を取得
    const XMFLOAT3 position = transform.GetPosition();
    const XMFLOAT4 rotation4 = transform.GetRotation();

    // GameObjectの回転を反映するため、オイラー角から回転行列を作成
    const XMMATRIX rotation = XMMatrixRotationRollPitchYaw(rotation4.x, rotation4.y, rotation4.z);

    // クエリ中心のローカル座標を作成
    // Y成分を0にすることで、XZ平面上の位置として扱う
    XMVECTOR local_center = XMVectorSet(center_.x, 0.0f, center_.y, 0.0f);

    // ローカル座標の中心位置にGameObjectの回転を適用
    // TransformNormalは平行移動を適用しないため、回転だけを反映できる
    local_center = XMVector3TransformNormal(local_center, rotation);

    // 回転後のローカル位置にGameObjectのワールド位置を加算し、ワールド座標に変換
    const XMVECTOR world_center = XMVectorAdd(XMLoadFloat3(&position), local_center);

    XMFLOAT3 world;
    XMStoreFloat3(&world, world_center);

    // 水面クエリではXZ座標を使用するため、ワールド座標のX・Z成分を設定
    query_->SetCenter({world.x, world.z});

    // クエリの範囲を設定
    query_->SetSize(size_.x, size_.z);
}
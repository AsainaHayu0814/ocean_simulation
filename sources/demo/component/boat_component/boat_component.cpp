#include "boat_component.h"

#include "demo/component/box_water_query_component/box_water_query_component.h"
#include "engine/object/game_object.h"
#include "demo/renderer/boat_renderer/boat_renderer.h"

#include "demo/ocean/query/water_query_handle.h"
#include "engine/editor/editor_gui.h"

#include <DirectXMath.h>

using namespace DirectX;

BoatComponent::BoatComponent(BoxWaterQueryComponent* water_query, BoatRenderer* boat_render)
    : water_query_(water_query), boat_render_(boat_render)
{
}

void BoatComponent::Initialize() {}

void BoatComponent::Update(float elapsed_time)
{
    // 必要なコンポーネントや水面クエリが有効でない場合は、船の姿勢を計算できないため終了
    if (!water_query_ || !boat_render_ || !water_query_->IsValid())
        return;

    // 水面クエリを取得
    const auto* query = water_query_->GetQuery();
    if (!query)
        return;

    // 船の基準位置を設定 -----------------------------------------
    // 初回のみGameObjectの位置を基準として保存する
    // 毎フレーム取得すると、水面の変位に追従した船の位置が基準位置に反映されてしまうため
    // -----------------------------------------------------------
    if (!base_set_ && GetGameObject())
    {
        const XMFLOAT3& start = GetGameObject()->GetTransform().GetPosition();

        // X・ZはGameObjectの初期位置、Yは船の基準高さとして設定
        base_position_ = {start.x, boat_render_->GetBasePosition().y, start.z};
        base_set_ = true;
    }

    // 水面クエリの中心を船の基準位置に固定
    // 船のTransformを基準にすると、水面の変位に追従した船の移動がクエリ位置にも反映される
    // その結果、クエリ位置と船の位置が互いに影響する循環を防ぐため
    water_query_->SetWorldAnchor({base_position_.x, base_position_.z});

    const auto sample = query->GetSample();

    XMVECTOR up = XMLoadFloat3(&sample.up);

    // 長さがほぼ0のベクトルは正規化できず、姿勢を正しく計算できないため終了
    if (XMVectorGetX(XMVector3LengthSq(up)) < 0.0001f)
        return;

    up = XMVector3Normalize(up);

    // 上方向のY成分が負の場合は、船が上下逆さまにならないように向きを反転
    if (XMVectorGetY(up) < 0.0f)
        up = XMVectorNegate(up);

    // 水面クエリの中心位置を取得
    // 波によるXZ方向の変位と水面の高さを船の位置に反映する
    XMFLOAT3 position = sample.center;

    // 船の基準高さを加算し、水面からの高さのオフセットを維持する
    position.y += base_position_.y;

    // 計算した位置を船の描画に反映
    boat_render_->SetPosition(position);

    // 水面サンプルから前方向のベクトルを取得
    XMVECTOR forward = XMLoadFloat3(&sample.forward);

    // 前方向ベクトルから上方向成分を取り除く
    // 水面が傾いている場合、そのままでは前方向に上下成分が含まれるため
    // 水面に沿った平面上の前方向に補正する
    forward = XMVectorSubtract(forward, XMVectorScale(up, XMVectorGetX(XMVector3Dot(forward, up))));

    if (XMVectorGetX(XMVector3LengthSq(forward)) < 0.0001f)
        return;

    forward = XMVector3Normalize(forward);

    // 上方向と前方向の外積から右方向を求める
    // 3方向を互いに直交する軸として揃え、船の姿勢を表現するため
    XMVECTOR right = XMVector3Normalize(XMVector3Cross(up, forward));

    // 単位行列を作成
    XMMATRIX rotation_matrix = XMMatrixIdentity();

    // 水面に沿った3方向のベクトルを回転行列に設定
    // これにより、波の傾きに合わせた船の向きを表現できる
    rotation_matrix.r[0] = right;
    rotation_matrix.r[1] = up;
    rotation_matrix.r[2] = forward;

    XMFLOAT4X4 m;
    XMStoreFloat4x4(&m, rotation_matrix);

    // 回転行列の各成分からピッチ・ヨー・ロールを計算
    // 描画側で扱う回転角に変換する
    const float pitch = asinf(-m._23);
    const float yaw = atan2f(m._13, m._33);
    const float roll = -atan2f(m._21, m._22);

    // 計算した回転を船の描画に反映
    boat_render_->SetRotation({pitch, yaw, roll, 1.0f});

    pitch_ = XMConvertToDegrees(pitch);
    roll_ = XMConvertToDegrees(roll);
}

void BoatComponent::DrawInspector()
{
    using EditorGui::T;

    // 水面クエリが有効かどうかを確認
    const bool valid = water_query_ && water_query_->IsValid();

    EditorGui::Header(T("Settings", "設定"));

    EditorGui::Vec3(T("Base Position", "基準位置"), &base_position_, 0.1f);

    EditorGui::Header(T("State", "状態"));
    EditorGui::ReadOnlyFloat(T("Pitch", "ピッチ"), pitch_, "%.1f°");
    EditorGui::ReadOnlyFloat(T("Roll", "ロール"), roll_, "%.1f°");
    EditorGui::Status(T("Water Query", "水面クエリ"), valid, T("Valid", "有効"), T("Invalid", "無効"));
}
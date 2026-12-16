#include "water_query_handle.h"

namespace
{
constexpr float kBasisEpsilon = 1e-4f;
constexpr DirectX::XMFLOAT3 kDefaultForward = {0.0f, 0.0f, 1.0f};
constexpr DirectX::XMFLOAT3 kDefauktRight = {1.0f, 0.0f, 0.0f};
constexpr DirectX::XMFLOAT3 kDefaultUp = {0.0f, 1.0f, 0.0f};
} // namespace

WaterQueryHandle::WaterSample WaterQueryHandle::GetSample() const
{
    WaterSample sample{};
    // 四隅の位置(読み戻しの結果。数フレーム遅れ)
    // サンプル点
    sample.front_left = {result_.front_left.x, result_.front_left.y, result_.front_left.z};
    sample.front_right = {result_.front_right.x, result_.front_right.y, result_.front_right.z};
    sample.back_left = {result_.back_left.x, result_.back_left.y, result_.back_left.z};
    sample.back_right = {result_.back_right.x, result_.back_right.y, result_.back_right.z};
    // 中心は四隅の平均
    // 中心位置
    sample.center = {(sample.front_left.x + sample.front_right.x + sample.back_left.x + sample.back_right.x) * 0.25f,
                     (sample.front_left.y + sample.front_right.y + sample.back_left.y + sample.back_right.y) * 0.25f,
                     (sample.front_left.z + sample.front_right.z + sample.back_left.z + sample.back_right.z) * 0.25f};
    BuildBasis(sample);
    return sample;
}

void WaterQueryHandle::BuildBasis(WaterSample& sample) const
{
    using namespace DirectX;

    // 取得したい4頂点を読み込む
    XMVECTOR fl = XMLoadFloat3(&sample.front_left);
    XMVECTOR fr = XMLoadFloat3(&sample.front_right);
    XMVECTOR bl = XMLoadFloat3(&sample.back_left);
    XMVECTOR br = XMLoadFloat3(&sample.back_right);

    // 四隅の中点を求める
    const XMVECTOR front = (fl + fr) * 0.5f;
    const XMVECTOR back = (bl + br) * 0.5f;
    const XMVECTOR left = (fl + bl) * 0.5f;
    const XMVECTOR right = (fr + br) * 0.5f;

    // 前後・左右の中点から前方/横方向を作り、外積で上方向(水面の傾き)を求める
    XMVECTOR forward = front - back; // 前後方向
    XMVECTOR side = right - left;    // 横方向

    // 四隅が重なるなど退化した場合は既定の軸を返す
    if (XMVectorGetX(XMVector3LengthSq(forward)) < kBasisEpsilon ||
        XMVectorGetX(XMVector3LengthSq(side)) < kBasisEpsilon)
    {
        sample.forward = kDefaultForward;
        sample.right = kDefauktRight;
        sample.up = kDefaultUp;
        return;
    }

    forward = XMVector3Normalize(forward);
    side = XMVector3Normalize(side);
    XMVECTOR up = XMVector3Normalize(XMVector3Cross(side, forward));

    // 上方向は常に+Y側に揃える
    if (XMVectorGetY(up) < 0.0f)
    {
        up = XMVectorNegate(up);
    }

    // Gram-Schmidt法で3軸を直交化する
    // 与えられたベクトル集合から直交基底を生成する方法
    
    // 上方向ベクトルと前方ベクトルの内積を用いて前方ベクトルを上方向に投影し、直交化する
    forward = XMVector3Normalize(forward - up * XMVectorGetX(XMVector3Dot(forward, up)));
    // 横方向ベクトルを上方向と前方方向の外積で求める
    side = XMVector3Normalize(XMVector3Cross(up, forward));
    // 上方向ベクトルを前方と横方向の外積で求める
    up = XMVector3Normalize(XMVector3Cross(forward, side));
    XMStoreFloat3(&sample.forward, forward);
    XMStoreFloat3(&sample.right, side);
    XMStoreFloat3(&sample.up, up);
}
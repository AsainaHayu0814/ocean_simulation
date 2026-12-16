#include "ripple_common.hlsli"

// 波紋の高さテクスチャを、offset_x / offset_y テクセル分ずらしてコピーするCS ----
// 波紋は「カメラを中心とした範囲」のテクスチャに記録している。
// カメラが動いて範囲の中心が移動したとき、テクスチャの内容も同じだけずらさないと、
// 波紋がカメラと一緒に流されてしまう。
// ずらすことで、波紋をワールド上の同じ場所に留めておける。
// 同じテクスチャを読みながら書くと、他のスレッドが書き換えた値を読んでしまうため、
// 別のテクスチャへ書き出し、C++側で入れ替えている。
// -------------------------------------------------------------------------

// ずらす前の高さテクスチャ
Texture2D<float> source_texture : register(t0);

// ずらした結果の出力先
RWTexture2D<float> destination_texture : register(u0);

[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID)
{
    uint width;
    uint height;

    destination_texture.GetDimensions(width, height);

    // テクスチャ範囲外のスレッドは処理しない
    if (id.x >= width || id.y >= height)
        return;

    // コピー元の座標 --------------------------------------
    // 出力ピクセルに対して、オフセット分だけ離れた位置を読む
    // --------------------------------------------------
    int2 src =
    {
        int(id.x) + offset_x,
        int(id.y) + offset_y
    };

    // コピー元がテクスチャの外になる場合は、波がない状態(0)にする
    // (範囲の外から新しく入ってきた領域に、古い波紋が残らないようにする)
    if (src.x < 0 ||
        src.y < 0 ||
        src.x >= int(width) ||
        src.y >= int(height))
    {
        destination_texture[id] = 0.0f;
        return;
    }

    destination_texture[id] =
        source_texture[src];
}

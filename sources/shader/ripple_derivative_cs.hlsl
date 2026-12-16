// 波紋の高さテクスチャから、高さの傾き(勾配)を計算するCS ----------------------
// 求めた勾配は、海面を描画するピクセルシェーダー(ocean_geometry_ps)が
// FFTで作った波の微分に加算し、法線を傾けるために使う。
// こうすることで、海面の形そのものは変えずに、ライティングや反射だけで
// 波紋の凹凸を表現できる。
// -------------------------------------------------------------------------

// 波紋の高さテクスチャ
Texture2D<float> ripple_state : register(t0);
RWTexture2D<float2> ripple_derivatives : register(u0);

[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID)
{
    uint width;
    uint height;
    ripple_state.GetDimensions(width, height);

    // テクスチャ範囲外のスレッドは処理しない
    if (id.x >= width || id.y >= height)
        return;

    int2 size = int2(width, height);
    int2 c = int2(id);

    // 中心ピクセルの上下左右を取得する。端ではテクスチャ範囲内に制限する
    int2 l = max(c + int2(-1, 0), int2(0, 0));
    int2 r = min(c + int2(1, 0), size - 1);
    int2 d = max(c + int2(0, -1), int2(0, 0));
    int2 u = min(c + int2(0, 1), size - 1);

    // 周囲4点の水面高さを取得する
    float hL = ripple_state[l].x;
    float hR = ripple_state[r].x;
    float hD = ripple_state[d].x;
    float hU = ripple_state[u].x;

    // 中心差分で水面高さの空間勾配を求める
    float dhdx = (hR - hL) * 0.5f;
    float dhdz = (hU - hD) * 0.5f;

    // X・Z方向の高さ勾配を格納する
    ripple_derivatives[id] = float2(dhdx, dhdz);
}
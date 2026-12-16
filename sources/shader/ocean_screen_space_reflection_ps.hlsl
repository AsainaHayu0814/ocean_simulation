// ============================================================================
//  海面 SSR (Screen Space Reflection) ピクセルシェーダー
//
//  やっていること:
//   1. 海面ピクセルのビュー空間位置と法線から反射ベクトルを求める
//   2. 反射レイを画面空間(ピクセル単位)で少しずつ進める
//   3. シーン深度とレイの深度が交差した所を「反射先」とみなす
//   4. 反射先の scene_color を拾い、画面端/距離でフェードして出力する
//
//  出力: rgb = 反射色 × intensity, a = フェード係数 (0 なら反射なし)
// ============================================================================
#include "fullscreen_quad.hlsli"

#include "scene_common.hlsli"

#include "utility.hlsli"
#include "gbuffer_functions.hlsli"

Texture2D<float4> scene_color : register(t0); // 反射先として拾うシーン色
Texture2D<float> scene_depth : register(t1); // シーン深度 (レイとの交差判定に使用)
Texture2D<float4> ocean_normal : register(t2); // 海面のワールド法線
Texture2D<float> ocean_depth : register(t3); // 海面の深度 (レイの始点を作る)

cbuffer SCREEN_SPACE_REFLECTION_CONSTANT_BUFFER : register(b5)
{
    int max_steps; // 最大ステップ数
    float stride; // 1ステップで進むピクセル数
    float thickness; // ヒット判定の厚み(ビュー空間の奥行き方向)
    float jitter; // スタート位置ノイズの強さ (0..1)
    float max_distance; // レイの最大長 (ビュー空間)

    float edge_power; // 画面端フェードの鋭さ
    float distance_power; // 距離フェードの鋭さ
    float intensity; // 反射の強さ
};

// バイナリサーチ回数 (ヒット位置の精度を上げる)
static const int REFINE_STEPS = 2;

// 海面が描かれていないピクセルの ocean_depth 生値 (クリア値)
// 通常の深度なら 1.0、Reversed-Z なら 0.0 に変えて、比較の向きも反転させる
static const float OCEAN_EMPTY_DEPTH = 0.0f;

// 早期終了の切り分け用スイッチ (反射が出ないときは 0 にして確認)
#define SSR_EARLY_OUT_EMPTY    1   // 海面なしピクセルをスキップ
#define SSR_EARLY_OUT_BACKWARD 1   // カメラ側に戻る反射をスキップ

struct SSRHit
{
    bool hit; // ヒットしたか
    float2 hit_pixel; // ヒットしたピクセル座標
    float3 hit_position; // ヒット位置 (ビュー空間)
};

struct SSR_OUTPUT
{
    float4 reflection : SV_Target0; // 反射色 + Fade
    float4 position : SV_Target1; // 海面ワールド座標 + 有効フラグ
};

// ピクセルごとに異なるノイズ (0..1)。ステップの段差をばらけさせる
float InterleavedGradientNoise(float2 p)
{
    return frac(52.9829189f * frac(dot(p, float2(0.06711056f, 0.00583715f))));
}

float ReconstructViewZ(float2 uv, float linear_depth)
{
    float projection_depth =
        ConvertLinearDepthToProjectionDepth(
            linear_depth,
            z_buffer_parameteres);

    float4 clip_position = float4(
        uv.x * 2.0f - 1.0f,
        1.0f - uv.y * 2.0f,
        projection_depth,
        1.0f);

    float4 view_position =
        mul(clip_position, inv_projection);

    return view_position.z / view_position.w;
}

// UV と線形深度からビュー空間位置を復元
float3 ReconstructPosition(float2 uv, float linear_depth)
{
    float4 clip_position = float4(
        uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f),
        ConvertLinearDepthToProjectionDepth(linear_depth, z_buffer_parameteres),
        1.0f);

    // Clip -> World
    float4 world_position = mul(clip_position, inv_view_projection);
    world_position /= world_position.w;

    // World -> View
    float4 view_position = mul(world_position, view);

    return view_position.xyz;
}

// 半解像度の1ピクセルがカバーする2x2を平均して法線のエイリアスを抑える
float3 GetNormalVS(float2 uv)
{
    float3 world_normal = ocean_normal.SampleLevel(sampler_states[POINT], uv, 0).xyz;
    return normalize(mul(float4(normalize(world_normal), 0.0f), view).xyz);
}

// 画面空間レイマーチ
//  レイを画面上の直線に投影し、X(または Y)方向に1ピクセルずつ進めながら
//  深度を比較する。(透視補正のため 1/w の k と Q = pos/w を線形補間する)
SSRHit TraceScreenSpaceRay(float3 ray_origin, float3 ray_dir, float noise)
{
    SSRHit result;
    result.hit = false;
    result.hit_pixel = float2(-1.0f, -1.0f);
    result.hit_position = 0.0f;

    // --- レイの始点・終点をビュー空間で決める ---
    const float near_plane_z = -0.1f;

    // 終点がカメラの後ろに回り込むなら、ニアプレーンで打ち切る
    float ray_length = ((ray_origin.z + ray_dir.z * max_distance) > near_plane_z) ? ((near_plane_z - ray_origin.z) / ray_dir.z) : max_distance;
    float3 ray_end = ray_origin + ray_dir * ray_length;

    // --- クリップ空間へ投影 ---
    float4 H0 = mul(float4(ray_origin, 1.0f), projection);
    float4 H1 = mul(float4(ray_end, 1.0f), projection);

    // k = 1/w (透視補正用)、Q = pos/w
    float k0 = rcp(H0.w);
    float k1 = rcp(H1.w);

    float3 Q0 = ray_origin * k0;
    float3 Q1 = ray_end * k1;

    // --- スクリーンのピクセル座標へ変換 ---
    float2 P0 = H0.xy * k0;
    float2 P1 = H1.xy * k1;

    P0 = float2((P0.x * 0.5f + 0.5f) * screen_size.x, (-P0.y * 0.5f + 0.5f) * screen_size.y);
    P1 = float2((P1.x * 0.5f + 0.5f) * screen_size.x, (-P1.y * 0.5f + 0.5f) * screen_size.y);

    float2 delta = P1 - P0;

    // 画面上でほぼ動かないレイは追跡しても意味がない
    if (dot(delta, delta) < 0.0001f)
        return result;

    // 長い軸を X 側にそろえる (1ピクセルずつ進めるため)
    bool permute = abs(delta.x) < abs(delta.y);

    if (permute)
    {
        P0 = P0.yx;
        P1 = P1.yx;
        delta = delta.yx;
    }

    // --- 1ピクセルあたりの変化量 ---
    float step_dir = delta.x >= 0.0f ? 1.0f : -1.0f;
    float invdx = step_dir / delta.x;

    float2 dP = float2(step_dir, delta.y * invdx);
    float3 dQ = (Q1 - Q0) * invdx;
    float dk = (k1 - k0) * invdx;

    // stride ピクセルずつ進める
    dP *= stride;
    dQ *= stride;
    dk *= stride;

    // ピクセルごとのノイズでスタート位置をずらす (jitter は強さ)
    float j = noise * jitter;
    P0 += dP * j;
    Q0 += dQ * j;
    k0 += dk * j;

    float3 Q = Q0;
    float k = k0;

    float prev_ray_z = ray_origin.z;
    float end = P1.x * step_dir;

    // 直前ステップの状態 (リファイン用)
    float2 prevP = P0;
    float3 prevQ = Q0;
    float prevK = k0;

    // ステップが粗いほど厚みを広げて、すり抜けを防ぐ
    float thick = thickness * max(stride, 1.0f);

    float step_count = 0.0f;

    // --- レイマーチ本体 ---
    [loop]
    for (float2 P = P0;
         (P.x * step_dir <= end) && (step_count < max_steps);
         P += dP, Q += dQ, k += dk, step_count += 1.0f)
    {
        // permute していたら X/Y を戻す
        float2 pixel = permute ? P.yx : P;

        // 画面外に出たら終了
        if (pixel.x < 0.0f ||
            pixel.y < 0.0f ||
            pixel.x >= screen_size.x ||
            pixel.y >= screen_size.y)
        {
            break;
        }

        int2 ipixel = int2(pixel);

        // そのピクセルのシーン位置 (ビュー空間)
        float depth = scene_depth.Load(int3(ipixel, 0)).r;

        // シーンが存在しないピクセルを除外
        if (depth <= 0.0f)
        {
            prevP = P;
            prevQ = Q;
            prevK = k;
            prev_ray_z = Q.z / k;
            continue;
        }

        float2 uv = (pixel + 0.5f) / screen_size;
        float scene_z = ReconstructViewZ(uv, depth);

        // 現在のレイの奥行き (ビュー空間 Z)
        float ray_z = Q.z / k;
        float ray_z_min = min(prev_ray_z, ray_z);
        float ray_z_max = max(prev_ray_z, ray_z);

        prev_ray_z = ray_z;

        // 前ステップ~今ステップの区間が、シーン面の厚み範囲と重なればヒット
        if (ray_z_max >= scene_z - thick &&
            ray_z_min <= scene_z + thick)
        {
            // 前ステップ(lo)と今ステップ(hi)の間を二分探索して交差点を詰める
            float2 lo = prevP;
            float2 hi = P;
            float3 loQ = prevQ;
            float3 hiQ = Q;
            float loK = prevK;
            float hiK = k;

            [unroll]
            for (int i = 0; i < REFINE_STEPS; ++i)
            {
                float2 mP = (lo + hi) * 0.5f;
                float3 mQ = (loQ + hiQ) * 0.5f;
                float mK = (loK + hiK) * 0.5f;

                float2 mpix = permute ? mP.yx : mP;
                float md = scene_depth.Load(int3(int2(mpix), 0)).r;
                float3 sp = ReconstructPosition((mpix + 0.5f) / screen_size, md);

                // ビュー空間は -Z が前方: ray_z < scene_z ならレイは面の奥
                if ((mQ.z / mK) < sp.z)
                {
                    hi = mP;
                    hiQ = mQ;
                    hiK = mK;
                }
                else
                {
                    lo = mP;
                    loQ = mQ;
                    loK = mK;
                }
            }

            result.hit = true;
            result.hit_pixel = permute ? hi.yx : hi;
            result.hit_position = hiQ / hiK;
            return result;
        }

        // 次のステップ用に現在の状態を保存
        prevP = P;
        prevQ = Q;
        prevK = k;
    }

    return result;
}

SSR_OUTPUT main(VS_OUT pin) : SV_Target
{
    SSR_OUTPUT output;
    output.reflection = float4(0.0f, 0.0f, 0.0f, 0.0f);
    output.position = float4(0.0f, 0.0f, 0.0f, 0.0f);
    
    // 海面が無いピクセルはトレースしない (軽量化)
#if SSR_EARLY_OUT_EMPTY
    float raw_ocean_depth = ocean_depth.SampleLevel(sampler_states[POINT], pin.texcoord, 0).r;

    // GBufferのクリア値は0。深度が0なら海面なし。
    if (raw_ocean_depth <= 0.0f)
        return output;
#endif

    // 海面ピクセルのビュー空間位置
    float ocean_linear_depth = DecodeLinearDepth(ocean_depth, sampler_states[POINT], pin.texcoord);
    float3 position = ReconstructPosition(pin.texcoord, ocean_linear_depth);
    
    // ビュー空間 → ワールド空間
    float4 world_position = mul(float4(position, 1.0f), inv_view);
    world_position /= world_position.w;

    // 海面位置を出力 (w = 1 は有効な海面)
    output.position = float4(world_position.xyz, 1.0f);

    // 海面法線 (ビュー空間)
    float3 normal = GetNormalVS(pin.texcoord);

    // 視線ベクトルを法線で反射 → 反射レイの方向
    float3 view_direction = normalize(position);
    float3 reflection_direction = normalize(reflect(view_direction, normal));

#if SSR_EARLY_OUT_BACKWARD
    // カメラ側に戻る反射は画面内に当たらない (軽量化)
    // 前方が +Z か -Z かに依存しないよう、視線とZ成分の符号が逆かで判定する
    if (reflection_direction.z * view_direction.z < 0.0f)
        return output;
#endif

    // フル解像度ピクセル座標基準のノイズ
    float noise = InterleavedGradientNoise(pin.texcoord * screen_size);

    // 反射レイを追跡
    SSRHit hit = TraceScreenSpaceRay(position, reflection_direction, noise);

    // ヒットしなければ反射なし (合成側でIBL/空にフォールバック)
    if (!hit.hit)
        return output;

    // ヒット位置のシーン色を反射色として取得 (ピクセル中心に合わせる)
    float2 hit_uv = (hit.hit_pixel + 0.5f) / screen_size;
    float3 reflection = scene_color.SampleLevel(sampler_states[LINEAR], hit_uv, 0).rgb;

    // 画面端に近いヒットほど弱める (画面外の情報がないため)
    float2 edge = abs(hit_uv * 2.0f - 1.0f);
    float edge_fade = pow(saturate(1.0f - max(edge.x, edge.y)), edge_power);

    // レイが遠くまで進んだヒットほど弱める
    float hit_distance = distance(position, hit.hit_position);
    float distance_fade = pow(saturate(1.0f - hit_distance / max_distance), distance_power);
    float fade = edge_fade * distance_fade;

    // rgb = 反射色, a = フェード (合成側で fallback とブレンドされる)
    output.reflection = float4(reflection * intensity, fade);
    return output;
}

#include "fullscreen_quad.hlsli"
#include "utility.hlsli"

#include "volumetric_cloud_common.hlsli"

struct PS_OUT
{
    float4 color : SV_Target0; // 雲と大気を合成した最終カラー
    float4 position : SV_Target1; // 雲のワールド座標
};

PS_OUT main(VS_OUT pin)
{
    PS_OUT output;

    // シーンの深度情報を取得 ---------------------------------
    // GatherRed : 指定したUV座標周辺の4ピクセル分の深度値を取得
    // d.x～d.w : 取得した4つの深度値
    // -------------------------------------------------------
    float4 d = scene_depth.GatherRed(sampler_states[POINT_CLAMP], pin.texcoord);

    // 4つの深度値から最大値を取得
    // 深度バッファの値を比較し、雲の描画判定に使用する
    float depth = max(max(d.x, d.y), max(d.z, d.w));

    // 射影空間の深度値を線形深度に変換
    // 線形深度にすることで、カメラからの実際の距離として扱える
    float linear_depth = ConvertProjectionDepthToLinearDepth(depth, z_buffer_parameteres);

    // シーン内の物体と雲の前後関係を判定 -----------------------
    // camera_param.y : 雲の描画距離に関係するパラメータ
    // 物体が一定距離より手前にある場合、雲を描画せずに終了する
    // -------------------------------------------------------
    if (linear_depth < camera_param.y - 1.0f)
    {
        output.color = float4(0, 0, 0, 0);
        output.position = float4(0, 0, 0, 0);
        return output;
    }

    // スクリーン座標からNDC座標へ変換 -------------------------
    // UV座標(0～1)をNDC座標(-1～1)に変換
    // Y軸はスクリーン座標とNDC座標で向きが逆になるため反転
    // Z = 0 : NDC上の深度
    // -------------------------------------------------------
    float4 ndc = float4(
        2.0f * pin.texcoord.x - 1.0f,
        1.0f - 2.0f * pin.texcoord.y,
        0.0f,
        1.0f);

    // NDC座標からワールド座標へ変換 ---------------------------
    // inv_view_projection : ビュープロジェクション行列の逆行列
    // pos.wで割ることで、同次座標から通常の座標に変換
    // -------------------------------------------------------
    float4 pos = mul(ndc, inv_view_projection);
    pos /= pos.w;

    // カメラからピクセル方向へのレイを計算 ---------------------
    // pos.xyz - camera_position.xyz : カメラからワールド座標への方向
    // normalize : 長さを1にして方向ベクトルにする
    // -------------------------------------------------------
    float3 ray_dir = normalize(pos.xyz - camera_position.xyz);

    // 雲の描画結果を初期化 ------------------------------------
    float3 color = 0.0f;
    float3 cloud_world_position = 0.0f;

    // 上方向を向いているレイのみ雲の描画処理を行う ------------
    // ray_dir.y > 0 : レイが上方向を向いている
    // 下方向を向いている場合は大気のみを描画する
    // -------------------------------------------------------
    if (ray_dir.y > 0.0f)
    {
        // カメラ位置を地球の中心基準の座標に変換 ---------------
        // 地球の中心を原点とした座標系で球体との交差を計算する
        // earth_radius : 地球の半径
        // -----------------------------------------------------
        float3 eye_pos = float3(0.0f, earth_radius, 0.0f) + camera_position.xyz;

        // レイと雲の下限高度の球体との交差位置を計算 ----------
        // cloud_altitudes_min_max.x : 雲領域の下限高度
        // intersect_sphere : レイと球体の交差距離を計算
        // ray_origin : 雲の領域に入る位置
        // -----------------------------------------------------
        float3 ray_origin = eye_pos + ray_dir
        * IntersectSphere(eye_pos, ray_dir, cloud_altitudes_min_max.x);

        // レイと雲の上限高度の球体との交差位置を計算 ----------
        // cloud_altitudes_min_max.y : 雲領域の上限高度
        // ray_endpoint : 雲の領域から出る位置
        // -----------------------------------------------------
        float3 ray_endpoint = eye_pos + ray_dir 
        * IntersectSphere(eye_pos, ray_dir, cloud_altitudes_min_max.y);

        // 雲の領域を通過するレイの距離を計算
        float shell_dist = length(ray_endpoint - ray_origin);

        // レイマーチングのステップ数を設定 ---------------------
        // ray_marching_steps : 基本となるサンプリング回数
        // -----------------------------------------------------
        float steps = ray_marching_steps;

        // レイの方向に応じてステップ数を調整 -------------------
        if (auto_ray_marching_steps)
        {
            const float attenuation = 0.5625f;

            // 上方向との内積を利用してステップ数を補間
            // dot(ray_dir, 上方向)
            // 真上を向く場合 : 1
            // 水平方向を向く場合 : 0
            //
            // 水平方向に近いほどステップ数を減らし、
            // 計算負荷を軽減する
            // -------------------------------------------------
            steps = lerp(ray_marching_steps * attenuation, ray_marching_steps,
                saturate(dot(ray_dir, float3(0.0f, 1.0f, 0.0f))));
        }

        // 1ステップあたりのレイの移動量を計算 ------------------
        // ray_dir : レイの方向
        // shell_dist : 雲の領域を通過する距離
        // steps : サンプリング回数
        //
        // 雲の領域を一定間隔でサンプリングするため、
        // 全体の距離をステップ数で割る
        // -----------------------------------------------------
        float3 ray_step = ray_dir * shell_dist / steps;

        // レイマーチングを実行 ---------------------------------
        // ray_origin : サンプリング開始位置
        // ray_step : 1回あたりの移動量
        // steps : サンプリング回数
        //
        // レイに沿って雲の密度などをサンプリングし、
        // 雲の色や不透明度に関係する値を積算する
        //
        // volume.xyz : 雲の色に関係する積算結果
        // volume.a   : 雲の不透明度・密度に関係する値
        // -----------------------------------------------------
        float4 volume = RayMarch(ray_origin, ray_step, int(steps));

        // 雲の不透明度に関係する値を0～1に制限
        float density_factor = saturate(volume.a);

        // 雲の密度に応じて色を補間 -----------------------------
        // cloud_light_color : 明るい雲の色
        // cloud_dark_color  : 暗い雲の色
        //
        // density_factorが小さい : 明るい色
        // density_factorが大きい : 暗い色
        // -----------------------------------------------------
        //float3 cloud_tint =
        //    lerp(sparse_cloud_color, dense_cloud_color, density_factor) * 0.1f;

        float3 cloud_tint = lerp(cloud_light_color.rgb, cloud_dark_color.rgb, density_factor);

        // 雲の色を計算 -----------------------------------------
        // volume.xyz : レイマーチングで積算した色
        // cloud_tint : 雲の色調
        // cloud_brightness : 雲の明るさ
        // -----------------------------------------------------
        float3 cloud_color = volume.xyz * cloud_tint * cloud_brightness;

        // 雲の吸収による色の減衰を適用
        // volume.aが大きいほど減衰が強くなる
        // exp(-x) : xが大きくなるほど値が0に近づく
        // -----------------------------------------------------
        cloud_color *= exp(-volume.a * cloud_absorption);

        // レイの方向に応じた大気の色を計算
        float3 background = Atmosphere(ray_dir);

        // 雲と大気の色を合成 -----------------------------------
        // volume.a : 雲の不透明度に関係する値
        //
        // 雲が薄い : 大気の色の割合が大きくなる
        // 雲が濃い : 雲の色の割合が大きくなる
        // -----------------------------------------------------
        color = background * (1.0f - volume.a) + cloud_color;

        // 地平線付近で大気の色に近づける -----------------------
        // 1.0 - ray_dir.y : 水平方向に近いほど大きくなる
        // smoothstep : 0.6～1.0の範囲で滑らかに補間
        //
        // 地平線付近で雲の色を大気の色に近づけ、
        // 雲と大気の境界を自然に見せる
        // -----------------------------------------------------
        color =
            lerp(
                max(color, 0.0f),
                max(background, 0.0f),
                smoothstep(0.6f, 1.0f, 1.0f - ray_dir.y));

        // 雲が一定以上存在する場合、ワールド座標を計算 ------
        if (volume.a > 0.001f)
        {
            // 雲の領域の中央付近をワールド座標として記録
            // ray_origin : 雲の領域に入る位置
            // ray_dir * shell_dist * 0.5 : 領域の半分の距離
            //
            // 実際に密度が最も高い位置ではなく、
            // 雲の領域の中間地点を使用している
            // -------------------------------------------------
            cloud_world_position =
                ray_origin +
                ray_dir * shell_dist * 0.5f;
        }
    }
    else
    {
        // 下方向を向いている場合は大気のみを描画
        color = Atmosphere(ray_dir);
    }

    // 最終出力 -----------------------------------------------
    // color : 雲と大気を合成したカラー
    // position : 雲のワールド座標
    // -------------------------------------------------------
    output.color = float4(color, 1.0f);
    output.position = float4(cloud_world_position, 1.0f);

    return output;
}
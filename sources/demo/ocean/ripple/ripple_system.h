#ifndef RIPPLE_SYSTEM_H_
#define RIPPLE_SYSTEM_H_

#include <cstdint>
#include <DirectXMath.h>
#include <memory>
#include <vector>

#include "engine/system/utility/d3d11_helper.h"

// 前方宣言
template <typename T> class ConstantBuffer;
class EnvironmentSystem;

// 雨などで生じる波紋の2D波動シミュレーション(1024x1024のテクスチャ上)。
// 高さを prev / curr / next の3枚で時間発展させ、法線用の微分テクスチャを海面シェーダーへ渡す
class RippleSystem
{
  private:
    // 波紋の発生源(ワールドXZ・半径・強さ)
    struct RippleSource
    {
        DirectX::XMFLOAT2 world_position;
        float radius;
        float strength;
    };

    // ripple_center: テクスチャ中心(ワールドXZ) / ripple_area: カバー範囲(m) / offset_x,y: スクロール量(texel)
    struct RippleConstants
    {
        DirectX::XMFLOAT2 ripple_center;
        float ripple_area;
        float wave_speed;
        float ripple_damping;
        float radius;
        float strength;
        uint32_t ripple_source_count;
        int offset_x;
        int offset_y;
        float pad__;
    };

  public:
    RippleSystem(ID3D11Device* device, ID3D11DeviceContext* immediate_context);
    ~RippleSystem();
    void Update(float elapsed_time, EnvironmentSystem* environment_system);
    void SimulateRipples(ID3D11DeviceContext* immediate_context);
    void SetRippleCenter(ID3D11DeviceContext* immediate_context, DirectX::XMFLOAT2 ripple_center);
    void ScrollTexture(ID3D11DeviceContext* immediate_context, D3D11Helper::Texture2DResource& texture);
    void AddRipple(DirectX::XMFLOAT2 world_position, float radius, float strength);
    void DrawGUI();
    ID3D11ShaderResourceView* GetDerivativeSRV() const { return ripple_derivatives_resources_.srv.Get(); }

  private:
    void SpawnRipples(ID3D11DeviceContext* immediate_context);
    void UpdateRipples(ID3D11DeviceContext* immediate_context);
    void GenerateDerivatives(ID3D11DeviceContext* immediate_context);

  private:
    std::unique_ptr<ConstantBuffer<RippleConstants>> ripple_cb_;
    // pending: 今フレームの発生待ち / upload: GPUバッファ全体と同じ大きさの転送用
    std::vector<RippleSource> pending_sources_;
    std::vector<RippleSource> upload_sources_;
    D3D11Helper::BufferResource ripple_source_resources_;
    D3D11Helper::Texture2DResource ripple_height_prev_resources_;
    D3D11Helper::Texture2DResource ripple_height_curr_resources_;
    D3D11Helper::Texture2DResource ripple_height_next_resources_;
    D3D11Helper::Texture2DResource ripple_derivatives_resources_;
    D3D11Helper::Texture2DResource ripple_scroll_temp_resources_;

  private:
    // 雨粒の発生数のうち、波紋にする割合
    float ripple_spawn_ratio_ = 0.2f;
    float ripple_accumulator_ = 0.0f; // 小数の発生数を持ち越す累積
    DirectX::XMFLOAT2 previous_center_{};
    bool first_center_update_ = true;
};

#endif
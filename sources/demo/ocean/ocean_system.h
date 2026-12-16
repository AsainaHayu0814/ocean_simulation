#ifndef OCEAN_SYSTEM_H_
#define OCEAN_SYSTEM_H_

#include <memory>
#include <DirectXMath.h>
#include <d3d11.h>

#include "demo/ocean/wave/wave_settings.h"
#include "demo/ocean/wave/wave_settings_gui.h"
#include "demo/ocean/wave/wave_generator.h"
#include "demo/ocean/ripple/ripple_system.h"
#include "demo/ocean/clipmap/ocean_clipmap.h"
#include "demo/ocean/render/ocean_renderer.h"
#include "demo/ocean/query/water_query_system.h"
#include "engine/editor/ieditor_inspectable.h"

class EnvironmentSystem;

struct RenderContext;
struct WaterQueryHandle;

// 海洋機能の窓口クラス。波・波紋・メッシュ・描画・水面クエリを束ね、シーンからは本クラスだけを触る。
class OceanSystem : public IEditorInspectable
{
  public:
    ~OceanSystem();
    OceanSystem(ID3D11Device* device, ID3D11DeviceContext* immediate_context, EnvironmentSystem* environment_system);

    // CPU側の更新（設定反映・メッシュ/波の再構築チェック・波紋の更新）
    void Update(float elapsed_time);
    // 描画前のGPU計算（FFT・水面クエリ・波紋）を実行し、結果のSRVをRenderContextへ登録する
    void PrepareRender(RenderContext& rc);
    // 海面の通常描画 / GBuffer描画 / ワイヤーフレーム描画
    void Render(const RenderContext& rc);
    void RenderGBuffer(const RenderContext& rc);
    void RenderWireframe(const RenderContext& rc);

    const char* GetInspectorName() const override { return "Ocean System"; }
    void DrawInspector() override;
    void DrawDemoGUI() override;

    bool IsWireframeEnabled() const { return ocean_renderer_->IsWireframeEnabled(); };

    // 指定位置の水面の高さ・変位（CPU側の読み戻し結果。ボートの浮力などに使用）
    float GetWaterHeight(const DirectX::XMFLOAT3& position);
    DirectX::XMFLOAT3 GetWaterDisplacement(const DirectX::XMFLOAT3& position);

    // GPUによる水面高さ取得の登録・解除
    WaterQueryHandle* CreateQuery();
    void RemoveQuery(WaterQueryHandle* query);

  private:
    std::unique_ptr<WaveSettings> wave_settings_;          // 波のパラメータと定数バッファ
    std::unique_ptr<WaveSettingsGUI> wave_settings_gui_;   // 波パラメータの編集UI
    std::unique_ptr<WaveGenerator> wave_generator_;        // FFTによる波の生成（複数カスケード）
    std::unique_ptr<RippleSystem> ripple_system_;          // 波紋シミュレーション
    std::unique_ptr<OceanClipmap> ocean_clipmap_;          // カメラ追従のクリップマップメッシュ
    std::unique_ptr<OceanRenderer> ocean_renderer_;        // 海面の描画
    std::unique_ptr<WaterQuerySystem> water_query_system_; // GPUでの水面高さ取得

    EnvironmentSystem* environment_system_ = nullptr; // 風・天候など環境の参照（所有しない）
};

#endif // OCEAN_SYSTEM_H_
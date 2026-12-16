#ifndef WATER_QUERY_HANDLE_H
#define WATER_QUERY_HANDLE_H

#include <DirectXMath.h>

// 船など1つの対象の水面問い合わせ。四隅(前後左右)の水面位置をGPUで求め、姿勢(前方/右/上)をCPUで組み立てる
class WaterQueryHandle
{
  public:
    // GPUが返す四隅の水面位置(WaterQueryGPUとCSの出力に対応)
    struct WaterQueryResult
    {
        DirectX::XMFLOAT4 front_left;
        DirectX::XMFLOAT4 front_right;
        DirectX::XMFLOAT4 back_left;
        DirectX::XMFLOAT4 back_right;
    };

    // GPUへ送る入力: 中心XZと対象の半分の長さ・幅
    struct WaterQueryGPU
    {
        DirectX::XMFLOAT2 center;
        float half_length;
        float half_width;
    };

    // 利用側向けの結果: 四隅・中心と、そこから求めた姿勢の基底ベクトル
    struct WaterSample
    {
        DirectX::XMFLOAT3 center;
        DirectX::XMFLOAT3 forward;
        DirectX::XMFLOAT3 right;
        DirectX::XMFLOAT3 up;
        DirectX::XMFLOAT3 front_left;
        DirectX::XMFLOAT3 front_right;
        DirectX::XMFLOAT3 back_left;
        DirectX::XMFLOAT3 back_right;
    };

  public:
    WaterQueryHandle() = default;
    ~WaterQueryHandle() = default;
    void SetCenter(const DirectX::XMFLOAT2& center) { center_ = center; }
    DirectX::XMFLOAT2 GetCenter() const { return center_; }
    void SetSize(float length, float width)
    {
        half_length_ = length * 0.5f;
        half_width_ = width * 0.5f;
    }

    float GetHalfLength() const { return half_length_; }
    float GetHalfWidth() const { return half_width_; }
    WaterQueryResult* GetResult() { return &result_; }
    const WaterQueryResult* GetResult() const { return &result_; }

    // 最新の読み戻し結果からWaterSampleを組み立てて返す
    WaterSample GetSample() const;
    // WaterSampleの姿勢基底ベクトルを組み立てる
    void BuildBasis(WaterSample& sample) const;

  private:
    DirectX::XMFLOAT2 center_{};
    float half_length_ = 0.0f;
    float half_width_ = 0.0f;
    WaterQueryResult result_{};
};

#endif
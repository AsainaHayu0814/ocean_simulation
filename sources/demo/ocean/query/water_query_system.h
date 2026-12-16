#ifndef WATER_QUERY_SYSTEM_H_
#define WATER_QUERY_SYSTEM_H_

#include <d3d11.h>
#include <DirectXMath.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "water_query_handle.h"

// ConstantBufferの前方宣言
template <typename T> class ConstantBuffer;

#include "engine/system/utility/d3d11_helper.h"

// 水面の高さや変位を取得するクエリを管理するクラス
class WaterQuerySystem
{
  private:
    static constexpr uint32_t kMaxQuery = 256;     // 同時に処理できるクエリの最大数
    static constexpr uint32_t kCascadeCount = 3;   // 波の計算に使用するカスケード数
    static constexpr uint32_t kReadbackFrames = 3; // 結果の読み戻しに使用するバッファ数

  public:
    WaterQuerySystem(ID3D11Device* device);
    ~WaterQuerySystem();

    // 水面の情報を取得するクエリを作成する
    WaterQueryHandle* CreateQuery();

    // 作成済みのクエリを削除する
    void RemoveQuery(WaterQueryHandle* query);

    // GPUでクエリを実行し、その結果を読み戻す
    // displacement_srvs : 各カスケードの水面変位テクスチャ
    void Execute(ID3D11DeviceContext* immediate_context,
                 const std::array<ID3D11ShaderResourceView*, kCascadeCount>& displacement_srvs);

  private:

    // クエリ処理に必要なGPUリソースを作成する
    void CreateResources(ID3D11Device* device);

    // 登録されているクエリの情報をGPUバッファに書き込む
    void UpdateQueryBuffer(ID3D11DeviceContext* immediate_context);

    // 水面の変位テクスチャを参照してクエリを実行する
    void Dispatch(ID3D11DeviceContext* immediate_context,
                  const std::array<ID3D11ShaderResourceView*, kCascadeCount>& displacement_srvs);

    // GPUで計算したクエリ結果をCPU側から読み取る
    void Readback(ID3D11DeviceContext* immediate_context);

  private:

    // クエリ処理に渡す定数データ
    struct QueryConstants
    {
        uint32_t query_count = 0;    // 今回処理するクエリの数
        DirectX::XMFLOAT3 padding{}; // 定数バッファの16バイト境界に合わせるための領域
    };

    std::unique_ptr<ConstantBuffer<QueryConstants>> query_cb_; // クエリ数をGPUに渡す定数バッファ

    D3D11Helper::BufferResource query_buffer_;  // GPUに渡すクエリの位置などを格納するバッファ
    D3D11Helper::BufferResource result_buffer_; // GPUで計算したクエリ結果を格納するバッファ

    // GPUからCPUへの読み戻し用バッファ
    // 複数フレーム分の読み戻しバッファを用意し、GPUとCPUの処理をずらして進める
    Microsoft::WRL::ComPtr<ID3D11Buffer> result_readback_[kReadbackFrames];

    uint32_t readback_write_index_ = 0; // 次に読み戻し先として使用するバッファの番号
    uint32_t readback_filled_ = 0;      // 読み戻し済みのバッファ数

    // 作成されたクエリを保持するコンテナ
    std::vector<std::unique_ptr<WaterQueryHandle>> queries_;
};

#endif
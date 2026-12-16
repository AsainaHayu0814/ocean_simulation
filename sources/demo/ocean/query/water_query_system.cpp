#include "water_query_system.h"

#include <algorithm>

#include "demo/ocean/wave/wave_generator.h"

#include "engine/core/graphics.h"
#include "engine/resource/buffer/constants_buffer.h"
#include "engine/resource/resource_manager.h"
#include "engine/resource/shader_manager.h"
#include "engine/system/utility/d3d11_helper.h"

namespace
{
// コンピュートシェーダーを実行するときの1グループあたりのスレッド数
constexpr uint32_t kThreadGroupSize = 64;
} // namespace

WaterQuerySystem::WaterQuerySystem(ID3D11Device* device)
{
    query_cb_ = std::make_unique<ConstantBuffer<QueryConstants>>(device);
    _ASSERT(queries_.size() < kMaxQuery);

    CreateResources(device);
}

WaterQuerySystem::~WaterQuerySystem() {}

WaterQueryHandle* WaterQuerySystem::CreateQuery()
{
    // 登録できるクエリ数の上限を確認
    _ASSERT(queries_.size() < kMaxQuery);

    auto query = std::make_unique<WaterQueryHandle>();

    // unique_ptrの所有権はリストに持たせ、外部から操作するためのポインタを取得
    WaterQueryHandle* handle = query.get();
    queries_.push_back(std::move(query));

    return handle;
}

void WaterQuerySystem::CreateResources(ID3D11Device* device)
{
    // クエリ入力バッファ -----------------------------------------
    // CPUからクエリ情報を書き込み、シェーダーから読み取るためのバッファ
    // -----------------------------------------------------------
    D3D11_BUFFER_DESC desc{};

    desc.ByteWidth = kMaxQuery * sizeof(WaterQueryHandle::WaterQueryGPU);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = sizeof(WaterQueryHandle::WaterQueryGPU);

    HRESULT hr = device->CreateBuffer(&desc, nullptr, query_buffer_.buffer.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // シェーダーからバッファを読み取るためのSRVを作成
    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};

    srv_desc.Format = DXGI_FORMAT_UNKNOWN;
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    srv_desc.Buffer.FirstElement = 0;
    srv_desc.Buffer.NumElements = kMaxQuery;

    hr = device->CreateShaderResourceView(query_buffer_.buffer.Get(), &srv_desc, query_buffer_.srv.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    // 計算結果バッファ -------------------------------------------
    // コンピュートシェーダーがクエリ結果を書き込むためのバッファ
    // -----------------------------------------------------------
    result_buffer_ =
        D3D11Helper::CreateStructuredBuffer<WaterQueryHandle::WaterQueryResult>(device, kMaxQuery, false, true);

    // CPU読み戻し用バッファ -------------------------------------
    // GPUの計算結果をCPUから読み取るためのステージングバッファ
    // 複数フレーム分を用意し、GPUの処理完了を待つ時間を減らす
    // -----------------------------------------------------------
    desc = {};
    desc.ByteWidth = sizeof(WaterQueryHandle::WaterQueryResult) * kMaxQuery;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = sizeof(WaterQueryHandle::WaterQueryResult);

    for (uint32_t i = 0; i < kReadbackFrames; ++i)
    {
        hr = device->CreateBuffer(&desc, nullptr, result_readback_[i].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    }
}

// クエリの削除 --------------------------------------------------
// 指定されたクエリを管理リストから削除
// query : 削除するクエリのハンドル
// -----------------------------------------------------------
void WaterQuerySystem::RemoveQuery(WaterQueryHandle* query)
{
    std::erase_if(queries_, [query](const auto& ptr) { return ptr.get() == query; });
}

// クエリの実行 --------------------------------------------------
// クエリ情報をGPUへ送り、水面の位置を計算して結果をCPUへ読み戻す
// immediate_context : GPUへの描画・計算命令を発行するコンテキスト
// displacement_srvs : 各カスケードの変位マップ
// -----------------------------------------------------------
void WaterQuerySystem::Execute(ID3D11DeviceContext* immediate_context,
                               const std::array<ID3D11ShaderResourceView*, kCascadeCount>& displacement_srvs)
{
    if (queries_.empty())
        return;

    // クエリの情報をGPU用バッファに書き込む
    UpdateQueryBuffer(immediate_context);
    // 結果をGPU側のバッファに書き込む
    Dispatch(immediate_context, displacement_srvs);
    // 結果をCPU側に読み戻す
    Readback(immediate_context);
}

// クエリ入力バッファの更新 --------------------------------------
// CPU側で保持しているクエリ情報をGPU側のバッファへ転送
// immediate_context : GPUへの命令を発行するコンテキスト
// -----------------------------------------------------------
void WaterQuerySystem::UpdateQueryBuffer(ID3D11DeviceContext* immediate_context)
{
    if (queries_.empty())
        return;

    D3D11_MAPPED_SUBRESOURCE mapped{};

    // バッファをCPUから書き込める状態にする
    // WRITE_DISCARD : 以前のデータを破棄して新しいデータを書き込む
    HRESULT hr = immediate_context->Map(query_buffer_.buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

    if (FAILED(hr))
        return;

    // GPU用のクエリ情報を書き込む領域を取得
    auto* gpu_queries = static_cast<WaterQueryHandle::WaterQueryGPU*>(mapped.pData);

    // 各クエリの中心位置と範囲をGPU用バッファにコピー
    for (size_t i = 0; i < queries_.size(); ++i)
    {
        gpu_queries[i].center = queries_[i]->GetCenter();
        gpu_queries[i].half_length = queries_[i]->GetHalfLength();
        gpu_queries[i].half_width = queries_[i]->GetHalfWidth();
    }

    // CPUからの書き込みを終了し、バッファをGPUから使用できる状態に戻す
    immediate_context->Unmap(query_buffer_.buffer.Get(), 0);
}

// コンピュートシェーダーの実行 ----------------------------------
// クエリ情報と海面の変位マップを渡し、水面上の位置や方向を計算
// immediate_context : GPUへの命令を発行するコンテキスト
// displacement_srvs : 各カスケードの変位マップ
// -----------------------------------------------------------
void WaterQuerySystem::Dispatch(ID3D11DeviceContext* immediate_context,
                                const std::array<ID3D11ShaderResourceView*, kCascadeCount>& displacement_srvs)
{
    auto& sm = Graphics::Instance().GetResourceManager().GetShaderManager();

    // 水面クエリ用のコンピュートシェーダーを設定
    sm.Bind("water_query_cs");

    // 定数バッファの更新
    QueryConstants* cb = query_cb_->GetData();
    cb->query_count = static_cast<uint32_t>(queries_.size());
    query_cb_->UpdateBuffer(immediate_context, WATER_QUERY_CB_SLOT);

    ID3D11ShaderResourceView* query_srv = query_buffer_.srv.Get();

    // クエリ情報をt0スロットに設定
    immediate_context->CSSetShaderResources(0, 1, &query_srv);

    // カスケードの変位マップは10番スロットから
    // 大波の一枚だけをサンプリングする
    immediate_context->CSSetShaderResources(10, 1, displacement_srvs.data());

    // クエリ数に応じて必要なスレッドグループ数を計算
    // 端数が出た場合も処理できるように切り上げる
    const uint32_t dispatch_count = static_cast<uint32_t>((queries_.size() + kThreadGroupSize - 1) / kThreadGroupSize);

    // コンピュートシェーダーを実行し、計算結果を結果バッファに書き込む
    D3D11Helper::DispatchStructuredBuffer(immediate_context, result_buffer_.uav.Get(), dispatch_count);

    // シェーダーリソースと出力リソースの設定を解除
    D3D11Helper::ReleaseCSSrvs(immediate_context);
    D3D11Helper::ReleaseUavs(immediate_context);

    // コンピュートシェーダーの設定を解除
    immediate_context->CSSetShader(nullptr, nullptr, 0);
}

// GPU計算結果の読み戻し ------------------------------------------
// GPUの計算結果をステージングバッファにコピーし、CPU側で取得
// immediate_context : GPUへの命令を発行するコンテキスト
// -----------------------------------------------------------
void WaterQuerySystem::Readback(ID3D11DeviceContext* immediate_context)
{
    if (queries_.empty())
        return;

    // 今フレームの結果を、読み戻し用のバッファへコピーする
    // この時点ではCPU側で結果を読み取らず、GPUの処理と並行して進める
    immediate_context->CopyResource(result_readback_[readback_write_index_].Get(), result_buffer_.buffer.Get());

    // 次に書き込むバッファのインデックスへ進める
    readback_write_index_ = (readback_write_index_ + 1) % kReadbackFrames;
    // 読み戻し用バッファに結果が何フレーム分蓄積されたかを記録
    readback_filled_ = (std::min)(readback_filled_ + 1, kReadbackFrames);

    // まだ古い結果が溜まっていない間は読まない
    if (readback_filled_ < kReadbackFrames)
        return;

    // 一番古い(=次に上書きされる)バッファが、2フレーム前の結果
    ID3D11Buffer* read_buffer = result_readback_[readback_write_index_].Get();

    D3D11_MAPPED_SUBRESOURCE mapped{};

    // バッファをCPUから読み取れる状態にする
    // ※現在のフラグ引数は0のため、DO_NOT_WAITは指定されていない
    HRESULT hr = immediate_context->Map(read_buffer, 0, D3D11_MAP_READ, 0, &mapped);

    if (hr == DXGI_ERROR_WAS_STILL_DRAWING)
        return;

    _ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
    if (FAILED(hr))
        return;

    // GPUが計算したクエリ結果を読み取る
    auto* results = reinterpret_cast<WaterQueryHandle::WaterQueryResult*>(mapped.pData);

    // 各クエリの結果をCPU側のクエリハンドルに反映
    for (size_t i = 0; i < queries_.size(); ++i)
    {
        *queries_[i]->GetResult() = results[i];
    }

    // CPUからの読み取りを終了
    immediate_context->Unmap(read_buffer, 0);
}
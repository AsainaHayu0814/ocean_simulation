#ifndef POST_EFFECT_MANAGER_H_
#define POST_EFFECT_MANAGER_H_

#include <memory>
#include <vector>
#include <utility>
#include <d3d11.h>

#include "posteffect.h"
#include "engine/renderer/render_context.h"

class FullscreenQuad;
class ColorBuffer;

// ポストエフェクトの登録・実行・管理を行うクラス
class PostEffectManager
{
  public:

    explicit PostEffectManager(ID3D11Device* device);
    ~PostEffectManager();

    // コピー・ムーブを禁止
    PostEffectManager(const PostEffectManager&) = delete;
    PostEffectManager& operator=(const PostEffectManager&) = delete;
    PostEffectManager(PostEffectManager&&) noexcept = delete;
    PostEffectManager& operator=(PostEffectManager&&) = delete;

    // ポストエフェクトを生成して登録する ------------------------
    //
    // args: ポストエフェクトのコンストラクタに渡す引数
    // 戻り値: 登録したポストエフェクトへのポインタ
    //----------------------------------------------------------
    template <class T, class... Args> T* AddEffect(Args&&... args)
    {
        // ポストエフェクトを生成
        auto effect = std::make_unique<T>(std::forward<Args>(args)...);

        // 登録したポストエフェクトへのポインタを取得
        T* ptr = effect.get();

        // 管理リストに追加
        effects_.push_back(std::move(effect));

        return ptr;
    }

    // 指定した型のポストエフェクトを実行する
    template <class T> void Execute(RenderContext& rc)
    {
        // 指定した型のポストエフェクトを取得
        auto* effect = GetEffect<T>();
        if (!effect)
            return;

        // Chain方式の場合、直前のポストエフェクトの出力を入力に設定
        if (effect->GetType() == PostEffect::PostEffectType::Chain)
            rc.resources.scene_color = current_chain_srv_;

        // ポストエフェクトを実行
        effect->Execute(rc, fullscreen_quad_.get());

        // 有効なChain方式のポストエフェクトの場合、出力を次の処理の入力として保存
        if (effect->IsEnable() && effect->GetType() == PostEffect::PostEffectType::Chain)
            current_chain_srv_ = effect->GetColorBuffer()->GetShaderResourceView();
    }


    // 指定した型のポストエフェクトの出力先カラーバッファを取得する
    template <class T> ColorBuffer* GetColorBuffer()
    {
        if (auto* effect = GetEffect<T>())
            return effect->GetColorBuffer();
        return nullptr;
    }


    // 指定した型のポストエフェクトを取得する
    template <class T> T* GetEffect()
    {
        // 登録されているポストエフェクトから指定した型を検索
        for (auto& effect : effects_)
            if (auto* ptr = dynamic_cast<T*>(effect.get()))
                return ptr;
        return nullptr;
    }

    // Chain方式の最初の入力テクスチャを設定する
    void BeginChain(ID3D11ShaderResourceView* first_srv) { current_chain_srv_ = first_srv; }

    // Chain方式で現在使用している入力テクスチャを取得する
    ID3D11ShaderResourceView* GetCurrentChainSRV() const { return current_chain_srv_; }

    // 登録されているポストエフェクトの設定GUIを表示する
    void DrawGUI();

    // ポストエフェクトで使用するフルスクリーンクアッドを取得する
    FullscreenQuad* GetFullscreenQuad() const { return fullscreen_quad_.get(); }

  private:
    ID3D11ShaderResourceView* current_chain_srv_ = nullptr; // Chain方式で次の処理に渡す入力テクスチャ
    std::unique_ptr<FullscreenQuad> fullscreen_quad_;       // 描画に使用するフルスクリーンクアッド
    std::vector<std::unique_ptr<PostEffect>> effects_;      // 登録されているポストエフェクト
};

#endif // POST_EFFECT_MANAGER_H_
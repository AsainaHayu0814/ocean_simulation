# ocean_simulation

DirectX 11 を使用して開発した、リアルタイム海洋シーンの描画デモです。

FFT による海面シミュレーションを中心に、海洋描画、ライティング、シャドウ、ポストエフェクトなど、さまざまなリアルタイムレンダリング機能を実装しています。

## ダウンロード

- [実行ファイル（Starlight_Demo.zip）をダウンロード](https://github.com/AsainaHayu0814/ocean_simulation/releases/latest)

## デモ動画

[Youtube](https://youtu.be/_qvHrVQTeeM?si=0xVCa-p_g2KTHNUD)

## スクリーンショット

![ocean scene](docs/screenshot.png)

## 開発環境

| 項目 | 内容 |
|---|---|
| OS | Windows 10 / 11 |
| IDE | Visual Studio 2022 |
| 言語 | C++20 |
| グラフィックス API | DirectX 11 |
| シェーダー | HLSL Shader Model 5.0 |
| GUI | Dear ImGui |

### 動作確認環境

- GPU：NVIDIA GeForce RTX 3050 Ti（VRAM 8GB）

## 使用技術

| 分類 | 技術・機能 |
|---|---|
| 海面シミュレーション | FFT、JONSWAP Spectrum、複数カスケード |
| 海面メッシュ | Ocean Clipmap、LOD |
| 水面情報取得 | GPU による水面高さ取得、非同期 GPU 読み戻し |
| 海洋描画 | Ocean GBuffer、Screen Space Reflection、Caustics |
| 環境描画 | Sky、Volumetric Clouds、Exponential Height Fog |
| シャドウ | Cascaded Shadow Maps、PCSS |
| ライティング | Deferred Rendering、Image Based Lighting、GTAO |
| ポストエフェクト | Depth of Field、Bloom、Tone Mapping、FXAA |
| エンジン機能 | GPU Compute Shader によるパーティクル、GPU Profiler、Shader Hot Reload |

## ディレクトリ構成

```text
ocean_simulation/
├── docs/                       # スクリーンショット・ドキュメント
│   ├── screenshot.png
│   └── REFACTORING_NOTES.md
├── external/                   # 外部ライブラリ
├── resources/                  # モデル・テクスチャなどのリソース
├── sources/
│   ├── engine/
│   │   ├── core/               # Graphics・SwapChain・Frameworkなど
│   │   ├── component/          # 汎用コンポーネント
│   │   ├── math/               # Transformなどの数学ユーティリティ
│   │   ├── model/              # glTFモデル読み込み・描画
│   │   ├── resource/           # リソース管理
│   │   ├── object/             # GameObject・GameObjectManager
│   │   ├── renderer/           # 描画基盤
│   │   ├── scene/              # シーン基底
│   │   ├── editor/             # エディタ機能（ImGui）
│   │   └── system/             # 入力・各種システム
│   ├── demo/
│   │   ├── ocean/              # 海洋システム
│   │   ├── posteffects/        # ポストエフェクト
│   │   ├── environment_system/ # 環境・天候
│   │   ├── environment_map/    # IBL用環境マップ
│   │   ├── cascaded_shadowmaps/# シャドウ
│   │   ├── compute_particle_system/ # GPUパーティクル
│   │   ├── component/          # デモ用コンポーネント
│   │   ├── renderer/           # デモ用レンダラー
│   │   └── scenes/             # シーン
│   ├── shader/                 # HLSLシェーダー
│   └── main.cpp
├── ocean_simulation.sln
└── THIRD_PARTY_NOTICES.md
```

## 描画処理の流れ

本プロジェクトでは、以下の順序で描画処理を実行しています。

```text
Ocean Prepare
    ↓
Shadow Pass
    ↓
Geometry Pass
    ├── Ocean GBuffer
    └── Scene GBuffer
    ↓
Deferred Pass
    ├── GTAO
    ├── Lighting
    │    ├── IBL
    │    └── Caustics
    └── Ocean SSR
    ↓
Depth Composite
    ↓
Volumetric Cloud
    ↓
Final Composite
    ├── Scene Lighting
    ├── Ocean Lighting
    ├── Cloud Blend
    ├── Transparent
    ├── Rain
    └── Debug Rendering
    ↓
Post Process
    ├── Exponential Height Fog
    ├── Depth of Field
    ├── Bloom
    ├── Tone Mapping
    └── FXAA
    ↓
Present
```

## ビルド方法

1. Visual Studio 2022 で `ocean_simulation.sln` を開きます。
2. 構成を `Release`、プラットフォームを `x64` に設定します。
3. ソリューションをビルドします。
4. ビルド後、生成された実行ファイルを起動します。

### 外部ライブラリ

本プロジェクトでは以下のライブラリを使用しています。

- Dear ImGui
- DirectX Tool Kit
- tinygltf

各ライブラリのライセンスおよび著作権情報については、`THIRD_PARTY_NOTICES.md` を参照してください。

## 実行時の注意

### 必要なファイル・ディレクトリ

実行時の作業ディレクトリは、`ocean_simulation.sln` と同じ階層に設定してください。

以下のディレクトリが必要です。

| ディレクトリ | 用途 |
|---|---|
| `resources/` | モデル・テクスチャ・環境マップ（DDS）など |
| `resources/shaders/` | コンパイル済みシェーダー（`.cso`） |
| `sources/shader/` | HLSL ソース（Shader Hot Reload で使用） |

※ `resources/shaders/` には、実行に必要なコンパイル済みシェーダーが配置されている必要があります。

### シェーダーの再読み込みについて

Shader Hot Reload は開発用機能です。
Release ビルドでは無効になっているため、使用できません。

シェーダーの変更を実行中に反映させる場合は、HLSL ソースが必要です。

### ファイルの文字コードについて

ソースファイルは UTF-8（BOM なし）で保存しています。日本語コメントを正しく扱うため、Visual Studio では `/utf-8` オプションの指定を推奨します。

## 操作方法

| 操作 | 内容 |
|---|---|
| W / A / S / D | カメラ移動 |
| Q / E | 上下移動 |
| Shift | 移動速度の変更 |
| マウス右クリック | 視点操作 |
| F1 | デバッグ表示切替 |
| Esc | 終了 |

### GUI・環境設定

- ImGui の操作中は、マウスによる視点操作が無効になります。
- GPU Profiler タブから FPS や Frame Time などを確認できます。
- 環境設定から風速を変更できます。風速に応じて海面の波の大きさが変化します。

## 外部由来のシェーダーコード

以下のシェーダーには、外部のコード・手法を参考または改変して使用している箇所があります。

| ファイル | 出典 |
|---|---|
| `atmosphere_common.hlsli` | three.js `Sky.js`（MIT）、Preetham の大気モデル |
| `volumetric_cloud_common.hlsli` | [Shadertoy（iq）](https://www.shadertoy.com/view/4sfgzs) |
| `perlin_worley_noise.hlsli` | [Shadertoy](https://www.shadertoy.com/view/3dVXDc)、David Hoskins のハッシュ、iq のグラディエントノイズ、Andrew Schneider の Real-Time Volumetric Cloudscapes（GPU Pro 7） |

## ライセンス

- 自作コード：All Rights Reserved
- 外部ライブラリ・外部アセット・外部由来のシェーダーコード：各ライセンスに従います。

詳細は `THIRD_PARTY_NOTICES.md` を参照してください。

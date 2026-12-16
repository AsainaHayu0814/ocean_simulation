# Third-Party Notices

本プロジェクトでは、外部ライブラリ、3Dモデル、テクスチャ、および技術資料を利用・参考にしています。各項目の配布元やライセンスを確認し、必要な著作権表示およびライセンス条件に従って使用しています。

本ドキュメントでは、外部ライブラリ、実装の参考資料、3Dモデル・テクスチャを分類して記載します。

## 1. 外部ライブラリ

本プロジェクトでは、以下の外部ライブラリを使用しています。

| 名称 | 用途 | ライセンス | 配布元 |
|---|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) | GUI・デバッグ画面 | MIT License | GitHub |
| [DirectX Tool Kit](https://github.com/microsoft/DirectXTK) | DirectX 11関連機能 | MIT License | GitHub |
| [tinygltf](https://github.com/syoyo/tinygltf) | glTFモデルの読み込み | MIT License | GitHub |

各ライブラリのライセンス本文および著作権表示については、各配布元の原典を参照してください。

再配布する場合は、各ライブラリに付属するライセンス文および著作権表示を保持してください。また、依存ライブラリや同梱ファイルがある場合は、それぞれのライセンス条件も確認してください。

## 2. アルゴリズム・実装の参考資料

本プロジェクトの描画処理やシミュレーションの実装にあたり、以下の資料を参考にしています。

### 2.1 海面シミュレーション・描画

| 参考元 | 使用箇所・参考内容 |
|---|---|
| [Catlike Coding - Looking Through Water](https://catlikecoding.com/unity/tutorials/flow/looking-through-water/) | Fake Refraction：深度差を利用した屈折UVの補正、テクセル位置の調整 |
| [YouTube - FFT Ocean Simulation](https://www.youtube.com/watch?v=kGEqaX4Y4bQ) | FFTによる海面シミュレーションの実装参考 |

### 2.2 大気・雲の描画

| 参考元 | 使用箇所・参考内容 |
|---|---|
| [three.js - Sky.js](https://github.com/mrdoob/three.js/blob/master/examples/jsm/objects/Sky.js) | `atmosphere_common.hlsli`：大気散乱表現 |
| [Shadertoy - 4sfgzs (iq)](https://www.shadertoy.com/view/4sfgzs) | `volumetric_cloud_common.hlsli`：ノイズ関数 |
| [Shadertoy - 3dVXDc](https://www.shadertoy.com/view/3dVXDc) | `perlin_worley_noise.hlsli`：Perlin-Worley Noise |
| Andrew Schneider - [The Real-time Volumetric Cloudscapes of Horizon Zero Dawn](https://d3d3g8mu99pzk9.cloudfront.net/AndrewSchneider/The-Real-time-Volumetric-Cloudscapes-of-Horizon-Zero-Dawn.pdf) | ボリューメトリッククラウドの生成・描画手法 |

### 2.3 植生アニメーション

| 参考元 | 使用箇所・参考内容 |
|---|---|
| GPU Gems 3 - [Chapter 16: Vegetation Procedural Animation and Shading in Crysis](https://developer.nvidia.com/gpugems/gpugems3/part-iii-rendering/chapter-16-vegetation-procedural-animation-and-shading-crysis) | `foliage_wind.hlsli`：植生の揺れに使用する波形関数、幹の曲げや変形量の制御方法 |
| GPU Gems 3 - [Chapter 6: GPU-Generated Procedural Wind Animations for Trees](https://developer.nvidia.com/gpugems/gpugems3/part-i-geometry/chapter-6-gpu-generated-procedural-wind-animations-trees) | `foliage_wind.hlsli`：幹と枝の揺れの分離、樹木の大きさに応じた揺れの調整方法 |

これらの資料は、描画アルゴリズムや実装方針を検討する際の参考として利用しています。資料に掲載されているコードや画像などを直接利用・転載している場合は、各資料のライセンスおよび利用条件に従います。

## 3. 3Dモデル・テクスチャ

本プロジェクトでは、外部配布の3Dモデル・環境テクスチャ、および自作テクスチャを使用しています。

| 使用パス | 素材名 | 作者・配布元 | ライセンス |
|---|---|---|---|
| `models/danbo_island_color/` | Danbo Island Color | Neberkenezer | CC BY |
| `models/wooden_boat/` | Wooden Boat \| Lowpoly Free | mezuna | CC BY |
| `environments/environment_map_textures/` | Kloofendal 48d Partly Cloudy Puresky | Poly Haven | CC0 |
| `textures/rain.png` ほか | 自作テクスチャ | 本プロジェクト制作者 | All Rights Reserved |

### 3.1 Danbo Island Color

- Author: Neberkenezer
- Source: [Sketchfab - Danbo Island Color](https://sketchfab.com/3d-models/danbo-island-color-787e3d2e2673400387f66dadf7967f8e)
- License: CC Attribution (CC BY)

Changes:
- 草木のメッシュに、風による揺れを制御するための頂点カラーを追加
- 不要なオブジェクトを削除

### 3.2 Wooden Boat | Lowpoly Free

- Author: mezuna
- Source: Sketchfab（正確なモデルページURLは要確認）
- License: CC Attribution (CC BY)

### 3.3 Kloofendal 48d Partly Cloudy Puresky

- Source: [Poly Haven - Kloofendal 48d Partly Cloudy Puresky](https://polyhaven.com/a/kloofendal_48d_partly_cloudy_puresky)
- License: CC0

### 3.4 自作テクスチャ

`textures/rain.png` など、本プロジェクト内で独自に作成したテクスチャを使用しています。これらの著作権は本プロジェクト制作者に帰属します。

外部配布の素材については、作者名・作品名・配布元URL・ライセンスを確認し、各ライセンスの条件に従って使用します。

## 4. ライセンス・著作権について

本プロジェクトで独自に作成したソースコードおよび素材の著作権は、原則として制作者に帰属します。

外部ライブラリ、3Dモデル、テクスチャ、技術資料などの第三者著作物については、それぞれの権利者および適用されるライセンスの条件に従います。

特に、以下の点に留意します。

- MIT Licenseのライブラリを再配布する場合は、ライセンス本文および著作権表示を含めます。
- CC BYの素材を利用・再配布する場合は、作者名、作品名、出典URL、ライセンスへのリンクを表示します。改変した場合は、その旨も明記します。
- CC0の素材は原則としてクレジット表記を必須としませんが、出典情報を記載する場合があります。
- 技術資料やサンプルコードを利用する場合は、各配布元の利用条件およびライセンスを確認します。

本プロジェクトのソースコードや実行ファイルを再配布する場合は、使用している各ライブラリ・素材のライセンス、著作権表示、再配布条件を確認し、必要なライセンス文やクレジットを含めるものとします。
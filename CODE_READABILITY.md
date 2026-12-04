# コードの構成と確認方法

2026-12-04の整理。外部ライブラリ・生成物・素材を除く自作C++/HLSL 286ファイルを監査した。
ゲームの仕様と既存のState/Command/Observer等の設計を保ち、役割の混在、重複計算、編集時の停止を修正した。
作業ブランチは `rotation`。既存の未コミット変更を引き継いでおり、masterやRefactoringタグは変更していない。

## 読む順番

1. `project/src/app/main.cpp` → `project/Game/Scene/MyGame.cpp`：アプリの寿命とメインループ。
2. `project/Game/Scene/GameRuntimeLifecycle.cpp`：基盤、ワールド状態、描画、UIの順に初期化。
3. `project/Game/Scene/SceneManager.cpp` と各Scene：シーン更新と遷移の責任。
4. `project/Game/Player/PlayerActionFlow.cpp` と `Player.cpp`：行動状態と衝突・移動。
5. `project/Engine/Graphics/Particle/ParticleManager.cpp`：粒子更新の順序。発生表現は `ParticleEffects.cpp`、天候は `ParticleWeather.cpp`、描画は `ParticleRendering.cpp`。
6. `project/Engine/Graphics/3D/GltfLoader.cpp`：画像参照、骨格、頂点、モーションの変換。姿勢補間は `MotionSampler.h`、再生・編集は `SkinnedModelAnimation.cpp`。
7. `project/Game/Scene/GameRuntimeEditor.cpp`：編集画面の組み立て。各パネルは `GameRuntimeEditorPanels.cpp`。モデル編集は `SkinningEditorPanels.cpp` と `SkinningAssetBrowser.cpp`。

Visual Studioのフィルターも物理フォルダに対応させた。
現在使っていない `SkinnedObjectCommon` は削除せず、Legacyに分類して非ビルド項目として明記した。
現在のプレイヤーは `Object3dCommon` とCompute Shaderによるスキニングを使用する。

## 今回の設計整理

- 撮影構成と自動検証を分離。撮影は用途別ファイル、検証は `GameRuntimeVerification.cpp` に置く。
- 長い入口関数を責務ごとの処理へ分割した。起動368→33行、編集UI654→69行、モデル編集492→12行、glTF読込533→41行。
- パーティクル更新557行を、射出時刻・通常天候・雲・嵐・物理・描画データ構築へ分割した。
- EngineはStageMapを参照せず、`IParticleCollisionWorld` へ問い合わせる。Game側の `StageParticleCollisionWorld` が地形の問い合わせを仲介する。参照は同期更新中だけ利用し、マップを所有しない。
- 通常モーションとブレンドで同じ補間を使う。キーの区間は二分探索し、ブレンド中の全関節用一時配列2本をなくした。
- 粒子のViewProjection乗算はフレームごとに1回。描画順の奥行きも粒子ごとに1回だけ計算し、作業領域を使い回す。同じ奥行きでは元の順番を保つ。
- 固定falseの古いエフェクトUIと、APIを言い換えるだけのコメントを除去。節ごとの目的と所有・寿命に関する理由を残した。
- テクスチャ管理の128枚という別上限を廃止し、共通SRVヒープの実容量を使用する。満杯時は白画像を返し、既存ハンドルを維持する。パスの表記違いによる二重読込も防ぐ。
- 素材の走査時にはサムネイルのパスだけ記録する。表示対象を1フレーム2枚まで読み込んで、編集画面へ入る際の一括転送を避ける。

## 確認結果

- Debug / Development / Release、各x64のビルド成功。
- 3種類のCPUテスト、既存のネイティブ検証8種類が成功。
- テクスチャ512枠への登録、満杯時の保護、パス表記違いでの再利用をGPUリソース付きで確認。
- ステージ・モデル・素材一覧・エフェクトの編集画面を実画面で確認。
- Release版は描画付きで600フレーム動作し、終了コード0で自動終了。
- 全ステージの手動通しプレイではなく、コード監査・自動検証と編集画面の確認を組み合わせた結果。

## 継続用チェック

リポジトリ直下で実行する。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File project/Tools/VerifyCodeQuality.ps1 -BuildGame
```

- 波括弧・処理コメント、カプセル化、Engine→Gameの直接参照、プロジェクト登録漏れを監査する。
- StageEditorTests、FogExplorerTests、CodeQualityTestsをビルドして実行する。
- `-BuildGame` はDevelopment/x64の本体もビルドする。`-Configuration Release` または `Debug` を指定できる。
- 監査用Pythonは `.venv/Scripts/python.exe` を利用する。既存の tree-sitter / tree-sitter-cpp が必要。ゲームの実行には不要。
- EventSignal::Connectionの非公開コンストラクタを発行元だけに許可するfriendは、理由を記載したレビュー済み例外として報告に残す。その他のfriend/protectedは検出対象。
- 監査はソースパターンと構文木による補助であり、所有権・GPU同期・仕様の正しさはテストと実画面で別途確認する。

結果と変更前のソースは `generated/code-review/` に置く（Git対象外）。
`optimization.json` は4,096粒子・300回のCPU比較であり、ゲーム全体のFPSではない。
キー補間は旧処理との姿勢一致、粒子の衝突問い合わせは6,000ケース、描画順は旧安定ソートとの一致で確認する。

---

# 以前の波括弧・コメント整理

対象は project 内の自作C++・ヘッダー・HLSL 212ファイルと制作スクリプト。
externalsなどの外部ライブラリ、自動生成バイナリ、素材、既存提出ZIPは対象外。

- if / else / for / 範囲for / while / do の本体に波括弧を付けた。else ifの連鎖は維持。
- 省略の検出数は整理前296件、整理後0件。
- 条件分岐を1行へ詰めず、4スペースのインデントへ統一。
- 説明のなかった629関数とGPU計算の入口へ、処理の目的を表す日本語コメントを追加。
- 単純な取得関数まで逐語的に説明せず、関数・重要な処理のまとまりを中心に記載。
- 制作スクリプト48ファイルへ実行目的と43件の処理コメントを補足。Pythonの構文木一致、PowerShellの構文エラー0件を確認。
- 古い英字クリア演出を説明していたコメントなど、現在の挙動に合わない記述を修正。

変更前の作業内容は generated/style-review 配下の snapshot-* / comments-* / tools-* に退避。
退避した207ソースと現在のコードを照合し、波括弧・空白・コメントを除くトークンの不一致は0件。
条件、呼び出し、値、文字列、SDK・ツールセットの指定は変更していない。

検証結果:

- Release/x64、Debug/x64、Development/x64 のビルド成功。
- StageEditorTests、FogExplorerTests 成功。
- 実際のPlayer更新を使う27項目、本編4ステージのクリア条件・画面復帰を自動検証して成功。
- Release版を描画付きで起動し、720フレームの自動終了まで正常動作。
- git diff --check 成功。今回の確認は自動検証であり、人の手による全ステージ通しプレイではない。

継続用設定は .clang-format。省略検出は以下で再実行できる。

```powershell
.venv\Scripts\python.exe project\Tools\AuditSourceStyle.py --check --report generated/style-review/final.json
```

監査用のPython環境に tree-sitter 0.26.1 / tree-sitter-cpp 0.23.4、
整形用に clang-format 23.1.5 を導入。ゲームの実行には不要。

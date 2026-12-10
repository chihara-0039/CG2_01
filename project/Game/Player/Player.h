#pragma once
#include "MathConstants.h"
#include "Object3d.h"
#include "PlayerActionFlow.h"
#include "PlayerTuning.h"
#include "Input.h"
#include "StageMap.h"
#include "SkinnedObject.h"
#include "../Collision/WorldCollisionBox.h"
#include <memory>
#include <string>
#include <vector>

namespace Engine {
class DirectXCommon;
}

// ==============================================================
//  Player
//
//  プレイヤーキャラクターの物理・入力・描画を管理するクラス。
//
//  ─── 内部コンポーネント ───────────────────────────────────
//  object_       : 通常 OBJ モデル用の Object3d (静的モデル)
//  skinnedObject_: glTF スキニングモデル用 (アニメーションあり)
//  isSkinned_    : どちらを使っているかのフラグ
//
//  Initialize() か InitializeWithSkinnedGltf() のどちらかで初期化し、
//  後から ApplyModelToPlayer() 経由で切り替えることもできる。
//
//  ─── 物理シミュレーション ────────────────────────────────
//  簡易的な AABB (軸平行バウンディングボックス) を使ったブロック衝突判定。
//  velocity_.y に重力を毎フレーム加算し、ブロックに接触したらゼロにする。
//  ジャンプは velocity_.y = tuning_.jumpSpeed を代入するだけのシンプルな実装。
//
//  ─── 座標系 ───────────────────────────────────────────────
//  position_ : キャラクターの足元 (AABB の下端) を基準とした世界座標。
//  radius_   : AABB の半径 (x,y,z)。モデルのサイズに合わせて調整すること。
//
//  ─── 操作キー ─────────────────────────────────────────────
//  A / D キー    : 左右移動 (カメラ方向 cameraRotY に合わせて向きを変える)
//  SPACE キー    : ジャンプ / 移動中のShift+SPACEでロングジャンプ
//  X キー        : 空中ダッシュ (着地まで一度だけ)
//  B キー        : インベントリ開閉 (GamePlay_BlockPlace モードへ移行)
// ==============================================================
class Player : private IPlayerActionBody {
  public:
    Player() = default;
    void ApplyTuning(const PlayerTuning &tuning) { tuning_ = tuning; }
    float GroundInputScale(bool running) const override { return running ? tuning_.runScale : tuning_.walkScale; }
    ~Player();

    // -------------------------------------------------------
    //  Initialize : OBJ モデルを使って初期化する (スキニングなし)。
    //  軽量でシンプル。プロトタイプや OBJ モデルのテストに使用。
    // -------------------------------------------------------
    void Initialize(Engine::Object3dCommon *common, Engine::Model *model);

    // -------------------------------------------------------
    //  InitializeWithSkinnedGltf : glTF モデルを使って初期化する。
    //  gltfPath に .gltf/.glb ファイルのパスを渡す。
    //  内部で SkinnedObject を生成し、isSkinned_ = true になる。
    // -------------------------------------------------------
    void InitializeWithSkinnedGltf(Engine::Object3dCommon *common, Engine::DirectXCommon *dxCommon,
                                   const std::string &gltfPath, Engine::TextureManager *textureManager);

    // -------------------------------------------------------
    //  InitializeWithDefaultSkinned : 組み込みヒューマノイドで初期化する。
    //  Blender モデルが用意できていない段階でのテスト用。
    // -------------------------------------------------------
    void InitializeWithDefaultSkinned(Engine::Object3dCommon *common, Engine::DirectXCommon *dxCommon,
                                      Engine::TextureManager *textureManager);

    // -------------------------------------------------------
    //  Update : 毎フレームの入力処理・物理演算・当たり判定を実行する。
    //
    //  処理順:
    //    1. 入力から速度 (velocity_) を決定
    //    2. velocity_ に重力を加算
    //    3. 速度を position_ に加算して新しい位置を仮決定
    //    4. CheckCollision() でブロックと衝突しているか確認
    //    5. 衝突していたら押し戻し・速度をゼロに
    //    6. UpdateTransform() で Object3d の行列を確定
    //
    //  cameraRotY : カメラの Y 軸回転角 (ラジアン)。
    //               プレイヤーの移動方向をカメラ相対にするために使用。
    // -------------------------------------------------------
    void Update(const Engine::Input *input, StageMap &map, float cameraRotY, const Engine::Matrix4x4 &lightVP,
                Engine::DirectXCommon *dxCommon, bool deferFailure = false, bool deferTransform = false);

    // -------------------------------------------------------
    //  UpdateTransform : Object3d の行列のみを更新する (物理計算なし)。
    //  GamePlay 以外のモード (StageEditor など) で位置だけ反映したい場合に使う。
    // -------------------------------------------------------
    void UpdateTransform(const Engine::Matrix4x4 &lightVP, Engine::DirectXCommon *dxCommon);

    // -------------------------------------------------------
    //  CrumbleUpdate : 崩れる足場ブロック (Crumble) の更新処理。
    //  プレイヤーが乗っているブロックに崩れるタイマーをセットする。
    // -------------------------------------------------------
    void CrumbleUpdate(StageMap &map);

    // -------------------------------------------------------
    //  Draw / DrawShadow / DrawHighlight
    //  Draw         : 通常描画 (OBJ または SkinnedObject)
    //  DrawShadow   : シャドウマップへの影描画
    //  DrawHighlight: 壁越し表示用シルエット描画
    //                 (Object3dCommon::PreDrawPlayerHighlight() 後に呼ぶ)
    // -------------------------------------------------------
    void Draw();
    void DrawShadow(const Engine::Matrix4x4 &lightViewProjection);
    void DrawHighlight();

    // ── 座標・回転 ────────────────────────────────────────

    float GetVisualScale() const { return tuning_.visualScale * presentationScale_; }
    void SetPresentationScale(float scale) { presentationScale_ = scale; }
    void SetPosition(const Engine::Vector3 &pos) { position_ = pos; }
    const Engine::Vector3 &GetPosition() const { return position_; }
    bool IsGrounded() const { return isGrounded_; }
    bool CanAirDash() const { return !airDashUsed_ && !isGrounded_ && !isOnLadder_; }
    // 接地の衝撃を演出側へ一度だけ渡す。
    bool ConsumePoundLanding() {
        const bool landed = poundLandingPending_;
        poundLandingPending_ = false;
        return landed;
    }
    const char *GetActionName() const { return actionFlow_.Current().Name(); }

    void SetRotation(const Engine::Vector3 &rot) { rotation_ = rot; }
    const Engine::Vector3 &GetRotation() const { return rotation_; }
    float GetFacingYaw() const { return rotation_.y - Engine::Math::kPi; }

    // -------------------------------------------------------
    //  SetCamera : 保持している Object3d / SkinnedObject 両方に
    //  View / Projection 行列を渡す。毎フレーム Update() より前に呼ぶ。
    // -------------------------------------------------------
    void SetCamera(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &projection) {
        if (object_) {
            object_->SetCamera(view, projection);
        }
        if (skinnedObject_) {
            skinnedObject_->SetCamera(view, projection);
        }
    }

    // ── コライダー ────────────────────────────────────────

    /// <summary>AABB の半径 (x:左右 / y:上下 / z:奥行き)。衝突判定の大きさ。</summary>
    const Engine::Vector3 &GetRadius() const { return radius_; }
    /// <summary>
    /// StageMap外に存在するワールドAABB一覧を設定する。
    /// ポインタ先はPlayerより長く生存し、ゲーム実行中は有効である必要がある。
    /// </summary>
    void SetExternalCollisionBoxes(const std::vector<WorldCollisionBox> *boxes) { externalCollisionBoxes_ = boxes; }

    // ── ドアワープ ────────────────────────────────────────

    /// <summary>ドアブロックに隣接している場合にワープ先にテレポートする</summary>
    void DoorWarp(StageMap &map);

    // ── リスポーン ────────────────────────────────────────

    /// <summary>リスポーン地点をセット (スタートブロックの位置から計算して渡す)</summary>
    void SetRespawnPosition(const Engine::Vector3 &pos) { respawnPosition_ = pos; }

    const Engine::Vector3 &GetRespawnPosition() const { return respawnPosition_; }

    /// <summary>プレイヤーをリスポーン地点に戻し、速度をリセットする</summary>
    void Respawn(bool preserveKey = false);
    // GamePlayのみ失敗を演出側へ渡す。ポーリングで一度だけ消費する。
    bool ConsumeFailure() {
        const bool result = failurePending_;
        failurePending_ = false;
        return result;
    }

    // ── ゲーム特殊ブロック処理 ────────────────────────────

    /// <summary>P スイッチ (コイン⇔ブロック変換) の更新処理</summary>
    void PSwitchUpdate(StageMap &map);

    void OnOffSwitchUpdate(StageMap &map);

    /// <summary>鍵ブロックの取得判定と所持フラグの更新</summary>
    void KeyUpdate(StageMap &map);

    void KeyBlockUIUpdate(StageMap &map);

    // ── 状態フラグゲッター ────────────────────────────────

    /// <summary>ドアの近くにいるか (UI 表示用)</summary>
    bool IsNearDoor() const { return isNearDoor_; }

    // Pスイッチの近くにいるか
    bool IsNearPSwitch() const { return isNearPSwitch_; }
    const Engine::Vector3 &GetNearPSwitchWorldPos() const { return nearPSwitchWorldPos_; }

    // 鍵の近くにいるか
    bool IsNearKey() const { return isNearKey_; }
    const Engine::Vector3 &GetNearKeyWorldPos() const { return nearKeyWorldPos_; }

    // 鍵ブロックの近くにいるか
    bool IsNearKeyBlock() const { return isNearKeyBlock_; }
    const Engine::Vector3 &GetNearKeyBlockWorldPos() const { return nearKeyBlockWorldPos_; }

    /// <summary>ドアのワールド座標 (UI のワールド→スクリーン変換に使用)</summary>
    const Engine::Vector3 &GetNearDoorWorldPos() const { return nearDoorWorldPos_; }

    /// <summary>はしごに掴まっているか</summary>
    bool IsOnLadder() const { return isOnLadder_; }

    /// <summary>はしごのワールド座標 (UI 表示用)</summary>
    const Engine::Vector3 &GetLadderWorldPos() const { return ladderWorldPos_; }

    /// <summary>鍵を持っているか (鍵ブロックで扉を開くために必要)</summary>
    int GetCollectedLevelKeys() const { return collectedLevelKeys_; }
    bool HasKey() const { return hasKey_; }
    void SetHasKey(bool hasKey) { hasKey_ = hasKey; }
    // プレイヤーの発光設定を、使用中の描画モデルへ反映する。
    void SetGlow(float glow) {
        if (object_) {
            object_->SetEmissive(glow);
        }
        if (skinnedObject_ && skinnedObject_->GetObject3d()) {
            skinnedObject_->GetObject3d()->SetEmissive(glow);
        }
    }
    // 環境反射の強さを、使用中の描画モデルへ反映する。
    void SetEnvironmentCoefficient(float coefficient) {
        if (object_) {
            object_->SetEnvironmentCoefficient(coefficient);
        }
        if (skinnedObject_ && skinnedObject_->GetObject3d()) {
            skinnedObject_->GetObject3d()->SetEnvironmentCoefficient(coefficient);
        }
    }

    Engine::SkinnedObject *GetSkinnedObject() const { return skinnedObject_.get(); }
    bool IsSkinned() const { return isSkinned_; }
    /// <summary>
    /// ステージグリッドとの衝突を有効化する。
    /// DebugView では表示物と StageMap が一致しないため無効化して使用する。
    /// </summary>
    void SetStageCollisionEnabled(bool enabled) { stageCollisionEnabled_ = enabled; }

  private:
    struct MovementFrame;
    MovementFrame *movementFrame_ = nullptr;
    PlayerActionFlow actionFlow_;
    PlayerActionFacts ActionFacts() const override;
    void MoveGround(float inputScale, bool jumpRequested) override;
    void MoveLadder() override;
    void MoveDash() override;
    void MoveWallJump() override;
    void MoveGroundPound() override;
    Engine::Vector3 FindWallNormal();
    void MoveVertical(StageMap &map);
    void MoveHorizontal(StageMap &map);
    void ResetAirActions();

    // -------------------------------------------------------
    //  CheckCollision : pos でブロックと衝突しているか判定する。
    //  radius_ の AABB と StageMap の各ブロックを比較する。
    //  isSolid フラグが true のブロックと衝突とみなす。
    // -------------------------------------------------------
    bool CheckCollision(const Engine::Vector3 &pos, StageMap &map, bool allowKeyUse = true);
    /// <summary>指定位置のプレイヤーAABBが外部ワールドAABBと重なるか判定する。</summary>
    bool CheckExternalCollision(const Engine::Vector3 &pos) const;
    bool IsJumpTriggered() const;
    bool IsInteractTriggered() const;
    bool IsRunInputActive() const;
    void ApplySkinnedAnimation(const IPlayerState &state);
    void ApplyDedicatedAnimation(const IPlayerState &state);

  private:
    // ── 描画コンポーネント ────────────────────────────────
    std::unique_ptr<Engine::Object3d> object_;             // OBJ モデル用 (通常)
    std::unique_ptr<Engine::SkinnedObject> skinnedObject_; // glTF スキニング用
    bool hasDedicatedMotions_ = false;
    Engine::Vector3 animationDisplacement_{};
    bool isSkinned_ = false;                       // スキニングモードかどうか
    bool stageCollisionEnabled_ = true;            // StageMap による壁・床判定を使うか
    const IPlayerState *animationState_ = nullptr; // 最後に適用した不変の状態

    // ── トランスフォーム ──────────────────────────────────
    Engine::Vector3 position_ = {0, 0, 0}; // 足元基準のワールド座標
    Engine::Vector3 rotation_ = {0, 0, 0}; // 回転 (主に Y 軸: 向き)
    Engine::Vector3 velocity_ = {0, 0, 0}; // 速度 (重力・ジャンプ・移動の合算)
    const std::vector<WorldCollisionBox> *externalCollisionBoxes_ =
        nullptr; ///< Blender配置物などの外部当たり判定。所有しない。
    float presentationScale_ = 1;
    bool failurePending_ = false;
    Engine::Vector3 respawnPosition_ = {0.0f, 1.5f, 0.0f}; // リスポーン地点

    // ── コライダー ────────────────────────────────────────
    // モデルのサイズに合わせて調整すること
    Engine::Vector3 radius_ = {0.35f, 0.8f, 0.35f}; // AABB 半径 (左右 / 上下 / 奥行き)

    // ── 物理パラメータ ────────────────────────────────────
    PlayerTuning tuning_;
    bool isGrounded_ = false; // 地面 or ブロックに接地しているか
    // 物理は60Hz。標準の猶予は6フレーム（0.10秒）で、外部設定から変更できる。
    int coyoteFramesRemaining_ = 0;
    // 60Hzの短い空中アクション。再使用権は着地・梯子・再挑戦でのみ回復する。
    int airDashFramesRemaining_ = 0;
    bool airDashUsed_ = false;
    bool longJumpActive_ = false;
    int wallKickFramesRemaining_ = 0;
    int wallKickCooldown_ = 0;
    bool groundPoundActive_ = false;
    bool poundLandingPending_ = false;
    Engine::Vector3 wallNormal_{};
    Engine::Vector3 airDashDirection_{};

    // ── ドア・はしご状態 ──────────────────────────────────
    Engine::Vector3 nearDoorWorldPos_ = {0, 0, 0}; // 近くのドアのワールド座標 (UI 追従用)
    bool isNearDoor_ = false;              // ドアの近くにいるか

    // PスイッチUI
    Engine::Vector3 nearPSwitchWorldPos_ = {0, 0, 0};
    bool isNearPSwitch_ = false;

    // 鍵UI
    Engine::Vector3 nearKeyWorldPos_ = {0, 0, 0};
    bool isNearKey_ = false;

    // 鍵ブロックUI
    Engine::Vector3 nearKeyBlockWorldPos_ = {0, 0, 0};
    bool isNearKeyBlock_ = false;

    bool ladderBottomExitUntilRelease_ = false; // 移動入力を離すまで上端の自動再捕捉を抑止
    bool isOnLadder_ = false;                   // はしごに掴まっているか
    Engine::Vector3 ladderWorldPos_ = {0, 0, 0}; // はしごのワールド座標 (UI 追従用)

    // ── アイテム所持 ──────────────────────────────────────
    int collectedLevelKeys_ = 0;
    bool hasKey_ = false;        // 鍵を持っているか (鍵→扉を開く)
    bool hasJustWarped_ = false; // ドアワープ直後フラグ (連続ワープ防止)

    const Engine::Input *input_ = nullptr; // 入力ポインタ (Update() で毎フレーム受け取る)
};

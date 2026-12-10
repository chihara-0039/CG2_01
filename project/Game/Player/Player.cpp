#include "Player.h"
#include "MathConstants.h"
#include "../Collision/StageCellBounds.h"
#include "LadderTraversal.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace {
constexpr float kLadderTopSeparation = .001f;
constexpr float kLadderAnimationMotionEpsilon = .0001f;
constexpr float kHazardHalfWidth = .4f;
constexpr float kSpikeTopBelowCellCenter = .2f;
constexpr int kHazardSearchAboveCells = 2;
constexpr float kPlayerShininess = .6f;
constexpr float kPlayerMetallic = .15f;
constexpr float kPlayerModelForwardYawOffset = Engine::Math::kPi;

// 名前比較の表記揺れを減らすため、英字を小文字へそろえる。
std::string ToLower(const std::string_view &text) {
    std::string lowered(text);
    std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lowered;
}

// 名前に候補語のいずれかが含まれるかを、大文字小文字を無視して調べる。
bool ContainsAnyNameHint(const std::string &text, const std::vector<std::string> &hints) {
    const std::string lowerText = ToLower(text);
    for (const auto &hint : hints) {
        if (lowerText.find(hint) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// 候補名を順に照合し、プレイヤーの状態に合うモーションを探す。
int FindMotionIndexByName(const std::vector<Engine::MotionData> &motions, const std::vector<std::string> &hints) {
    for (size_t i = 0; i < motions.size(); ++i) {
        if (ContainsAnyNameHint(motions[i].name, hints)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}
}

Player::~Player() = default;

// 初期化：描画用コンポーネントとモデルを設定
void Player::Initialize(Engine::Object3dCommon *common, Engine::Model *model) {
    object_ = Engine::Object3d::Create(common, model);
    // キノピオ隊長のように、モデルを直立させるための初期回転
    object_->SetRotation({0.0f, 0.0f, 0.0f});

    // 自機キャラクターの微小光沢・高級メタル反射設定
    object_->SetShininess(kPlayerShininess);
    object_->SetMetallic(kPlayerMetallic);
    object_->SetEmissive(0.0f);

    skinnedObject_.reset();
    isSkinned_ = false;
    hasDedicatedMotions_ = false;
    actionFlow_.Reset();
    animationState_ = nullptr;
}

// glTFプレイヤーを読み込み、モーションと描画設定を準備する。
void Player::InitializeWithSkinnedGltf(Engine::Object3dCommon *common, Engine::DirectXCommon *dxCommon,
                                       const std::string &gltfPath, Engine::TextureManager *textureManager) {
    hasDedicatedMotions_ =
        gltfPath.ends_with("/Explorer/explorer.gltf") || gltfPath.ends_with("\\Explorer\\explorer.gltf");
    skinnedObject_ = std::make_unique<Engine::SkinnedObject>();
    char legacy[sizeof("enabled")]{};
    GetEnvironmentVariableA("CG2_LEGACY_MODEL", legacy, sizeof(legacy));
    const bool isPlayerMesh = gltfPath.ends_with("/human/walk.gltf") || gltfPath.ends_with("\\human\\walk.gltf");
    skinnedObject_->InitializeFromGltf(common, dxCommon, gltfPath, textureManager, isPlayerMesh && legacy[0] != '1');
    if (auto *model = skinnedObject_->GetModel()) {
        model->EnsureDefaultPlayerMotions();
    }
    // カスタムモーション再生モードにして、再生時間とインデックスをプログラム側で制御する
    skinnedObject_->SetPlayAnimation(false);
    skinnedObject_->SetPlayCustomAnimation(true);
    skinnedObject_->SetAnimationSpeed(1.0f);

    object_.reset();
    isSkinned_ = true;
    actionFlow_.Reset();
    animationState_ = nullptr;
}

// 標準の人型モデルを用意し、スキニング付きプレイヤーとして初期化する。
void Player::InitializeWithDefaultSkinned(Engine::Object3dCommon *common, Engine::DirectXCommon *dxCommon,
                                          Engine::TextureManager *textureManager) {
    hasDedicatedMotions_ = false;
    skinnedObject_ = std::make_unique<Engine::SkinnedObject>();
    skinnedObject_->Initialize(common, dxCommon, textureManager);
    if (auto *model = skinnedObject_->GetModel()) {
        model->EnsureDefaultPlayerMotions();
    }
    skinnedObject_->SetPlayAnimation(false);
    skinnedObject_->SetPlayCustomAnimation(true);
    skinnedObject_->SetAnimationSpeed(1.0f);

    object_.reset();
    isSkinned_ = true;
    actionFlow_.Reset();
    animationState_ = nullptr;
}

struct Player::MovementFrame {
    StageMap *map;
    float cameraYaw;
    int gx, ladderY, gz;
    float ladderX, ladderZ;
};
// 入力と衝突の事実だけを状態へ渡す。センサーの真偽値は状態の代用にしない。
PlayerActionFacts Player::ActionFacts() const {
    Engine::Vector3 dir{};
    if (input_) {
        dir.x = input_->GetGamePadState().leftStickX + (input_->PushKey(DIK_D) ? 1.f : 0.f) -
                (input_->PushKey(DIK_A) ? 1.f : 0.f);
        dir.z = input_->GetGamePadState().leftStickY + (input_->PushKey(DIK_W) ? 1.f : 0.f) -
                (input_->PushKey(DIK_S) ? 1.f : 0.f);
    }
    const float length = std::hypot(dir.x, dir.z);
    if (length > 1) {
        dir.x /= length;
        dir.z /= length;
    }
    return {isOnLadder_,
            isGrounded_,
            length > 0 || std::abs(velocity_.x) > tuning_.movementThreshold ||
                std::abs(velocity_.z) > tuning_.movementThreshold,
            length > 0 && IsRunInputActive(),
            IsJumpTriggered(),
            longJumpActive_,
            CanAirDash() && input_ &&
                (input_->TriggerKey(DIK_X) || input_->TriggerControllerButton(XINPUT_GAMEPAD_RIGHT_THUMB)),
            airDashFramesRemaining_ > 0,
            !isGrounded_ && !isOnLadder_ && coyoteFramesRemaining_ == 0 && wallKickCooldown_ == 0 &&
                IsJumpTriggered() && std::hypot(wallNormal_.x, wallNormal_.z) > tuning_.directionThreshold,
            wallKickFramesRemaining_ > 0,
            !isGrounded_ && !isOnLadder_ && input_ &&
                (input_->TriggerKey(DIK_LCONTROL) || input_->TriggerControllerButton(XINPUT_GAMEPAD_B)),
            groundPoundActive_};
}
// 梯子状態から呼ばれる衝突付きの登攀処理。出口判定は従来の手順を維持する。
void Player::MoveLadder() {
    auto &map = *movementFrame_->map;
    const auto collision = [&](const Engine::Vector3 &pos) { return CheckCollision(pos, map, false); };
    const float cameraRotY = movementFrame_->cameraYaw;
    const int gx = movementFrame_->gx, ladderY = movementFrame_->ladderY, gz = movementFrame_->gz;
    const float ladderInputX = movementFrame_->ladderX, ladderInputZ = movementFrame_->ladderZ;

#pragma region はしご

    velocity_ = {0, 0, 0}; // 登攀前の慣性を持ち越さない

    // カメラから見て梯子へ向かう入力で登り、反対方向で降りる。
    const auto ladderMove =
        LadderTraversal::ResolveMovement(map, gx, ladderY, gz, cameraRotY, ladderInputX, ladderInputZ);
    const float moveVertical = ladderMove.vertical;
    const float moveSide = std::hypot(ladderMove.side.x, ladderMove.side.z);

    // 1. 登る・下りる入力がある時だけ上下移動と吸い寄せを行う
    if (moveVertical != 0.0f) {
        Engine::Vector3 nextPos = position_;
        nextPos.y += moveVertical * tuning_.ladderSpeed;
        if (moveVertical > 0.0f) {
            int topY = ladderY;
            while (LadderTraversal::IsLadder(map, gx, topY + 1, gz)) {
                ++topY;
            }
            nextPos.y = (std::min)(nextPos.y, topY + StageGrid::kHalfCell - kLadderTopSeparation);
        }
        // 下端でも、実際に押しているワールド方向の出口を優先する。
        const float exitYaw = std::atan2(-ladderMove.world.x, -ladderMove.world.z);
        Engine::Vector3 exit{};
        if (moveVertical > 0.0f && LadderTraversal::TryExit(map, gx, ladderY, gz, position_, collision, exit)) {
            position_ = exit;
            isOnLadder_ = false;
        } else if (moveVertical < 0.0f &&
                   LadderTraversal::TryBottomExit(map, gx, ladderY, gz, position_, exitYaw, collision, exit)) {
            position_ = exit;
            isOnLadder_ = false;
            ladderBottomExitUntilRelease_ = true;
        } else if (!CheckCollision(nextPos, map)) {
            position_.y = nextPos.y;

            // ★修正：ハシゴの芯に吸い寄せる際にも壁判定を行う！
            // これで横からハシゴに触れてもブロックにめり込みません
            Engine::Vector3 targetPosX = position_;
            targetPosX.x += (static_cast<float>(gx) - position_.x) * tuning_.ladderSnap;
            if (!CheckCollision(targetPosX, map)) {
                position_.x = targetPosX.x;
            }

            Engine::Vector3 targetPosZ = position_;
            targetPosZ.z += (static_cast<float>(gz) - position_.z) * tuning_.ladderSnap;
            if (!CheckCollision(targetPosZ, map)) {
                position_.z = targetPosZ.z;
            }
        }

    } else if (moveSide != 0.0f) {
        // 梯子に沿う横方向の入力は、通常歩行と同じ向きへ移動する。
        const Engine::Vector3 side{ladderMove.side.x * tuning_.ladderSpeed, 0, ladderMove.side.z * tuning_.ladderSpeed};
        Engine::Vector3 nextPos = position_;
        nextPos.x += side.x;
        if (!CheckCollision(nextPos, map)) {
            position_.x = nextPos.x;
        }
        nextPos = position_;
        nextPos.z += side.z;
        if (!CheckCollision(nextPos, map)) {
            position_.z = nextPos.z;
        }
    }

    // ハシゴ中は接地扱いにしてジャンプなどを可能にする
    isGrounded_ = true;

#pragma endregion
}
// 地上・空中状態で共有する積分と衝突判定。状態が入力速度の係数を決める。
void Player::MoveGround(float inputScale, bool jumpRequested) {
    auto &map = *movementFrame_->map;
    const auto *input = input_;
    const float cameraRotY = movementFrame_->cameraYaw;
    Engine::Vector3 move{};

    // --- 【通常移動モード】（ここが消えていたのでフリーズしていました） ---

    // 入力方向をカメラの水平向きに合わせてワールド移動へ変換する。
    Engine::Vector3 inputDir = {0, 0, 0};
    if (input->PushKey(DIK_W)) {
        inputDir.z += 1.0f;
    }
    if (input->PushKey(DIK_S)) {
        inputDir.z -= 1.0f;
    }
    if (input->PushKey(DIK_A)) {
        inputDir.x -= 1.0f;
    }
    if (input->PushKey(DIK_D)) {
        inputDir.x += 1.0f;
    }
    inputDir.x += input->GetGamePadState().leftStickX;
    inputDir.z += input->GetGamePadState().leftStickY;

    if (inputDir.x != 0 || inputDir.z != 0) {
        float inputLength = std::sqrt(inputDir.x * inputDir.x + inputDir.z * inputDir.z);
        if (inputLength > 1.0f) {
            inputDir.x /= inputLength;
            inputDir.z /= inputLength;
        }
        const float movementScale = inputScale;
        inputDir.x *= movementScale;
        inputDir.z *= movementScale;

        move.x = inputDir.x * std::cos(cameraRotY) + inputDir.z * std::sin(cameraRotY);
        move.z = -inputDir.x * std::sin(cameraRotY) + inputDir.z * std::cos(cameraRotY);
        rotation_.y = std::atan2f(move.x, move.z) + kPlayerModelForwardYawOffset;
    }

#pragma region 滑る足場

    // 1. 足元のブロックを特定
    int gx = static_cast<int>(std::floor(position_.x + StageGrid::kHalfCell));
    int gyBelow = static_cast<int>(std::floor(position_.y - tuning_.groundProbeDepth)); // 足の少し下
    int gz = static_cast<int>(std::floor(position_.z + StageGrid::kHalfCell));

    const MapCell *cellBelow = map.GetCell(gx, gyBelow, gz);
    bool isOnIce = (cellBelow && cellBelow->type == BlockType::IceBlock);

    // 2. 加速度と摩擦係数を決定
    float acceleration = isOnIce ? tuning_.iceAcceleration : tuning_.groundAcceleration; // 氷なら加速が鈍い
    float friction = isOnIce ? tuning_.iceFriction : tuning_.groundFriction;      // 氷なら速度が減りにくい（1.0に近いほど滑る）

    // 大跳び中は踏み切りの勢いを保ち、空中では小さな方向修正だけを受け付ける。
    if (longJumpActive_ && !isGrounded_) {
        acceleration = tuning_.longJumpAcceleration;
        friction = tuning_.longJumpFriction;
    }
    if (wallKickFramesRemaining_ > 0 && !isGrounded_) {
        acceleration = tuning_.wallAcceleration;
        friction = tuning_.wallFriction;
        --wallKickFramesRemaining_;
    }
    // 加速
    velocity_.x += move.x * acceleration;
    velocity_.z += move.z * acceleration;

    // 摩擦（減速）
    velocity_.x *= friction;
    velocity_.z *= friction;

#pragma endregion

#pragma region 動く足場

    // ▼ ▼ 追加：動く足場への追従処理 ▼ ▼
    // 足元より少し下の位置をチェック
    Engine::Vector3 footCheckPos = position_;
    // プレイヤーの足元よりほんの少し低い位置を判定するための座標
    float footCheckY = position_.y - tuning_.footProbeDepth;
    // 左右の判定半径を少しだけ小さく（0.8倍に）することで、ギリギリの端っこに乗ったときのガタつきを防ぐ
    float footRadiusX = radius_.x * tuning_.footProbeWidthScale;
    float footRadiusZ = radius_.z * tuning_.footProbeWidthScale;
    float footRadiusY = tuning_.footProbeHalfHeight; // 足元チェック用の薄い判定ボックスの高さ

    const MapCell *ridingFloor =
        map.GetIntersectingMovingFloor(position_.x, footCheckY, position_.z, footRadiusX, footRadiusY, footRadiusZ);
    if (ridingFloor) {
        // 足場が動いた分（deltaOffset）だけ、プレイヤーの座標も強制的に動かす
        position_.x += ridingFloor->deltaOffsetX;
        position_.y += ridingFloor->deltaOffsetY;
        position_.z += ridingFloor->deltaOffsetZ;

        // 足場の上に乗っているので、接地フラグを立てて重力による落下速度をリセット
        isGrounded_ = true;
        velocity_.y = 0.0f;
    }
    // ▲ ▲ ここまで ▲ ▲

#pragma endregion

#pragma region 中間地点

    // 🌟 追加：中間地点の判定
    // プレイヤーの現在位置のブロック座標を計算
    int px = static_cast<int>(std::floor(position_.x + StageGrid::kHalfCell));
    int py = static_cast<int>(std::floor(position_.y + StageGrid::kHalfCell)); // キャラクターの中心あたりの高さ
    int pz = static_cast<int>(std::floor(position_.z + StageGrid::kHalfCell));

    const MapCell *cell = map.GetCell(px, py, pz);
    if (cell && cell->type == BlockType::Checkpoint) {
        // 中間地点に触れたらリスポーン地点を更新する
        const Engine::Vector3 checkpointPos = position_; // The current foot position is already collision-safe.
        SetRespawnPosition(checkpointPos);

        // ※必要に応じて「触れた瞬間に旗が上がる」ような演出を入れたり、
        // 何度も判定されないように cell->variant = 1; のようにして
        // 状態をフラグ管理するとより本格的になります！
    }

#pragma endregion

    // ジャンプ
    if ((isGrounded_ || coyoteFramesRemaining_ > 0) && jumpRequested) {
        const bool longJumpInput = input->PushKey(DIK_LSHIFT) || input->PushKey(DIK_RSHIFT) ||
                                   input->GetGamePadState().rightTrigger > tuning_.runTriggerThreshold;
        longJumpActive_ = longJumpInput && std::hypot(move.x, move.z) > tuning_.directionThreshold;
        if (longJumpActive_) {
            const float length = std::hypot(move.x, move.z);
            velocity_.x = move.x / length * tuning_.longJumpSpeed;
            velocity_.z = move.z / length * tuning_.longJumpSpeed;
        }
        velocity_.y = tuning_.jumpSpeed;
        isGrounded_ = false;
        coyoteFramesRemaining_ = 0;
    }

    // 重力適用
    velocity_.y += tuning_.gravity;

    MoveHorizontal(map);

    // Y軸衝突判定
    Engine::Vector3 nextPosY = position_;
    nextPosY.y += velocity_.y;
    if (CheckCollision(nextPosY, map)) {
        if (velocity_.y < 0) {
            isGrounded_ = true;
        }
        velocity_.y = 0;
    } else {
        position_.y = nextPosY.y;
        isGrounded_ = false;
    }
}

// 高速移動でも薄い壁を抜けないよう、水平移動を小刻みに判定する。
void Player::MoveHorizontal(StageMap &map) {
    const int steps =
        (std::max)(1, static_cast<int>(std::ceil((std::max)(std::abs(velocity_.x), std::abs(velocity_.z)) /
                                                 tuning_.horizontalCollisionStep)));
    const float dx = velocity_.x / steps, dz = velocity_.z / steps;
    for (int step = 0; step < steps; ++step) {
        Engine::Vector3 next = position_;
        next.x += dx;
        if (!CheckCollision(next, map)) {
            position_.x = next.x;
        } else {
            velocity_.x = 0;
        }
        next = position_;
        next.z += dz;
        if (!CheckCollision(next, map)) {
            position_.z = next.z;
        } else {
            velocity_.z = 0;
        }
    }
}
// 発動方向はカメラ相対の入力を優先し、無入力ならキャラクターの正面へ進む。
void Player::MoveDash() {
    if (airDashFramesRemaining_ == 0) {
        airDashUsed_ = true;
        wallKickFramesRemaining_ = 0;
        longJumpActive_ = false;
        airDashFramesRemaining_ = static_cast<int>(tuning_.dashFrames);
        const float x = movementFrame_->ladderX, z = movementFrame_->ladderZ;
        const float length = std::hypot(x, z);
        const float yaw = movementFrame_->cameraYaw;
        airDashDirection_ = length > tuning_.directionThreshold
                                ? Engine::Vector3{(x * std::cos(yaw) + z * std::sin(yaw)) / length, 0,
                                                  (-x * std::sin(yaw) + z * std::cos(yaw)) / length}
                                : Engine::Vector3{std::sin(GetFacingYaw()), 0, std::cos(GetFacingYaw())};
        rotation_.y = std::atan2(airDashDirection_.x, airDashDirection_.z) + kPlayerModelForwardYawOffset;
    }
    velocity_ = {airDashDirection_.x * tuning_.dashSpeed, tuning_.dashFallSpeed, airDashDirection_.z * tuning_.dashSpeed};
    MoveHorizontal(*movementFrame_->map);
    Engine::Vector3 next = position_;
    next.y += velocity_.y;
    if (!CheckCollision(next, *movementFrame_->map)) {
        position_.y = next.y;
        isGrounded_ = false;
    } else {
        isGrounded_ = true;
        velocity_.y = 0;
    }
    --airDashFramesRemaining_;
}
// 着地と再挑戦で空中アクションの使用権と残り時間をまとめて初期化する。
void Player::ResetAirActions() {
    airDashFramesRemaining_ = 0;
    airDashUsed_ = false;
    longJumpActive_ = false;
    wallKickFramesRemaining_ = 0;
    wallKickCooldown_ = 0;
    groundPoundActive_ = false;
}

// 壁の鍵を消費せず、四方向の短い探査から蹴り返す方向を求める。
Engine::Vector3 Player::FindWallNormal() {
    if (isGrounded_ || isOnLadder_ || !stageCollisionEnabled_) {
        return {};
    }
    const float probeDistance = tuning_.wallProbeDistance;
    const Engine::Vector3 offsets[] = {
        {probeDistance, 0, 0}, {-probeDistance, 0, 0}, {0, 0, probeDistance}, {0, 0, -probeDistance}};
    for (const auto &offset : offsets) {
        Engine::Vector3 probe{position_.x + offset.x, position_.y, position_.z + offset.z};
        if (CheckCollision(probe, *movementFrame_->map, false)) {
            return {-offset.x / probeDistance, 0, -offset.z / probeDistance};
        }
    }
    return {};
}

// 踏み切り時だけ反発を加え、以降は既存の空中移動と衝突処理へ戻す。
void Player::MoveWallJump() {
    if (ActionFacts().wallKickRequested) {
        velocity_ = {wallNormal_.x * tuning_.wallJumpSpeed, tuning_.wallJumpRise, wallNormal_.z * tuning_.wallJumpSpeed};
        rotation_.y = std::atan2(wallNormal_.x, wallNormal_.z) + kPlayerModelForwardYawOffset;
        wallKickCooldown_ = static_cast<int>(tuning_.wallKickCooldown);
        wallKickFramesRemaining_ = static_cast<int>(tuning_.wallKickFrames);
        airDashFramesRemaining_ = 0;
        longJumpActive_ = false;
    }
    MoveGround(GroundInputScale(ActionFacts().running), false);
}

// 高速な縦移動も分割し、厚さ一マスの床や動く足場を飛び越えない。
void Player::MoveVertical(StageMap &map) {
    const int steps = (std::max)(1, static_cast<int>(std::ceil(std::abs(velocity_.y) / tuning_.verticalCollisionStep)));
    const float dy = velocity_.y / steps;
    isGrounded_ = false;
    for (int i = 0; i < steps; ++i) {
        Engine::Vector3 next = position_;
        next.y += dy;
        if (CheckCollision(next, map)) {
            isGrounded_ = dy < 0;
            velocity_.y = 0;
            break;
        }
        position_.y = next.y;
    }
}

// 空中で姿勢をまとめて真下へ降りる。着地イベントは次の描画更新まで保持する。
void Player::MoveGroundPound() {
    if (!groundPoundActive_) {
        groundPoundActive_ = true;
        airDashFramesRemaining_ = 0;
        wallKickFramesRemaining_ = 0;
        longJumpActive_ = false;
        velocity_ = {0, -tuning_.poundStartSpeed, 0};
    }
    velocity_.y = (std::max)(velocity_.y - tuning_.poundAcceleration, -tuning_.poundMaxSpeed);
    MoveVertical(*movementFrame_->map);
    if (isGrounded_) {
        groundPoundActive_ = false;
        poundLandingPending_ = true;
    }
}

// 更新：移動・重力・当たり判定の処理
void Player::Update(const Engine::Input *input, StageMap &map, float cameraRotY, const Engine::Matrix4x4 &lightVP,
                    Engine::DirectXCommon *dxCommon, bool deferFailure, bool deferTransform) {
    input_ = input;
    const Engine::Vector3 movementStart = position_;

    // UI表示フラグを毎フレームリセット
    isNearPSwitch_ = false;
    isNearKey_ = false;
    isNearKeyBlock_ = false;

    // 歩行と同じカメラ基準の入力で、足場の縁にある梯子へ降り始める。
    const auto collision = [&](const Engine::Vector3 &pos) { return CheckCollision(pos, map, false); };
    float ladderInputX = input->GetGamePadState().leftStickX;
    float ladderInputZ = input->GetGamePadState().leftStickY;
    if (input->PushKey(DIK_D)) {
        ladderInputX += 1;
    }
    if (input->PushKey(DIK_A)) {
        ladderInputX -= 1;
    }
    if (input->PushKey(DIK_W)) {
        ladderInputZ += 1;
    }
    if (input->PushKey(DIK_S)) {
        ladderInputZ -= 1;
    }
    ladderInputX = std::clamp(ladderInputX, -1.0f, 1.0f);
    ladderInputZ = std::clamp(ladderInputZ, -1.0f, 1.0f);
    const float ladderInputLength = std::hypot(ladderInputX, ladderInputZ);
    if (ladderInputLength < tuning_.ladderInputDeadZone) {
        ladderBottomExitUntilRelease_ = false;
    }
    Engine::Vector3 entry{};
    if (stageCollisionEnabled_ && !isOnLadder_ && !ladderBottomExitUntilRelease_ &&
        LadderTraversal::TryEnterFromTop(map, position_, collision, entry, cameraRotY, ladderInputX, ladderInputZ)) {
        position_ = entry;
        velocity_ = {0, 0, 0};
    }
    int gx = static_cast<int>(std::floor(position_.x + StageGrid::kHalfCell));
    int gz = static_cast<int>(std::floor(position_.z + StageGrid::kHalfCell));
    const int gyBottom = static_cast<int>(std::floor(position_.y + StageGrid::kHalfCell));
    const int gyWaist = static_cast<int>(std::floor(position_.y + tuning_.waistProbeHeight + StageGrid::kHalfCell));
    const MapCell *cellBottom = map.GetCell(gx, gyBottom, gz);
    const MapCell *cellWaist = map.GetCell(gx, gyWaist, gz);
    const MapCell *ladderCell = nullptr;
    int ladderY = gyBottom;
    if (cellBottom && cellBottom->type == BlockType::Ladder) {
        ladderCell = cellBottom;
    } else if (cellWaist && cellWaist->type == BlockType::Ladder) {
        ladderCell = cellWaist;
        ladderY = gyWaist;
    }
    const bool isOnLadder = stageCollisionEnabled_ && ladderCell;
    isOnLadder_ = isOnLadder;
    if (isOnLadder_) {
        ladderWorldPos_ = {static_cast<float>(gx), ladderY + tuning_.ladderGripHeight, static_cast<float>(gz)};
    }

    MovementFrame frame{&map, cameraRotY, gx, ladderY, gz, ladderInputX, ladderInputZ};
    movementFrame_ = &frame;
    if (wallKickCooldown_ > 0) {
        --wallKickCooldown_;
    }
    wallNormal_ = FindWallNormal();
    actionFlow_.Update(*this);
    movementFrame_ = nullptr;
    if (isGrounded_ || isOnLadder_) {
        ResetAirActions();
    }

    if (isOnLadder_) {
        coyoteFramesRemaining_ = 0;
    } else if (isGrounded_) {
        coyoteFramesRemaining_ = static_cast<int>(tuning_.coyoteFrames);
    } else if (coyoteFramesRemaining_ > 0) {
        --coyoteFramesRemaining_;
    }
    CrumbleUpdate(map);
    PSwitchUpdate(map);
    DoorWarp(map);
    OnOffSwitchUpdate(map);

    // ▼ 追加：鍵の取得チェック
    KeyUpdate(map);

    //鍵を持った状態で触れているかチェック
    KeyBlockUIUpdate(map);

    // --- 敵やトゲとの接触判定 ---
    {
        int px = static_cast<int>(std::floor(position_.x + StageGrid::kHalfCell));
        int py = static_cast<int>(std::floor(position_.y + StageGrid::kHalfCell));
        int pz = static_cast<int>(std::floor(position_.z + StageGrid::kHalfCell));

        float pMinX = position_.x - radius_.x;
        float pMaxX = position_.x + radius_.x;
        float pMinY = position_.y;
        float pMaxY = position_.y + radius_.y * 2.0f;
        float pMinZ = position_.z - radius_.z;
        float pMaxZ = position_.z + radius_.z;

        // ① トゲとの接触判定（静的ブロックのためプレイヤーの周囲のみを高速探索）
        for (int dy = -1; dy <= kHazardSearchAboveCells; ++dy) {
            for (int dz = -1; dz <= 1; ++dz) {
                for (int dx = -1; dx <= 1; ++dx) {
                    int cx = px + dx;
                    int cy = py + dy;
                    int cz = pz + dz;

                    const MapCell *cell = map.GetCell(cx, cy, cz);
                    if (cell && !cell->isHidden) {
                        if (cell->type == BlockType::Spike) {
                            float eX = static_cast<float>(cx) + cell->currentOffsetX;
                            float eY = static_cast<float>(cy) + cell->currentOffsetY;
                            float eZ = static_cast<float>(cz) + cell->currentOffsetZ;

                            float eMinX = eX - kHazardHalfWidth;
                            float eMaxX = eX + kHazardHalfWidth;
                            float eMinY = eY - StageGrid::kHalfCell;
                            float eMaxY = eY - kSpikeTopBelowCellCenter; // トゲ床は低い
                            float eMinZ = eZ - kHazardHalfWidth;
                            float eMaxZ = eZ + kHazardHalfWidth;

                            if (pMinX <= eMaxX && pMaxX >= eMinX && pMinY <= eMaxY && pMaxY >= eMinY &&
                                pMinZ <= eMaxZ && pMaxZ >= eMinZ) {
                                if (deferFailure) {
                                    failurePending_ = true;
                                } else {
                                    Respawn();
                                }
                                goto collision_end;
                            }
                        }
                    }
                }
            }
        }

        // ② 敵キャラクターとの接触判定（動いている敵の現在座標との正確な判定）
        for (const auto &enemyRef : map.GetEnemies()) {
            const MapCell *cell = map.GetCell(enemyRef.x, enemyRef.y, enemyRef.z);
            if (cell && !cell->isHidden) {
                float eX = static_cast<float>(enemyRef.x) + cell->currentOffsetX;
                float eY = static_cast<float>(enemyRef.y) + cell->currentOffsetY;
                float eZ = static_cast<float>(enemyRef.z) + cell->currentOffsetZ;

                float eMinX = eX - kHazardHalfWidth;
                float eMaxX = eX + kHazardHalfWidth;
                float eMinY = eY - kHazardHalfWidth;
                float eMaxY = eY + kHazardHalfWidth;
                float eMinZ = eZ - kHazardHalfWidth;
                float eMaxZ = eZ + kHazardHalfWidth;

                if (pMinX <= eMaxX && pMaxX >= eMinX && pMinY <= eMaxY && pMaxY >= eMinY && pMinZ <= eMaxZ &&
                    pMaxZ >= eMinZ) {
                    if (deferFailure) {
                        failurePending_ = true;
                    } else {
                        Respawn();
                    }
                    goto collision_end;
                }
            }
        }
    }
collision_end:

    animationDisplacement_ = Engine::Math::Subtract(position_, movementStart);

    // --- 表示更新 ---
    if (isSkinned_ && skinnedObject_) {
        skinnedObject_->SetPosition(position_);
        skinnedObject_->SetRotation(rotation_);
        skinnedObject_->SetScale({GetVisualScale(), GetVisualScale(), GetVisualScale()});

        ApplySkinnedAnimation(actionFlow_.Current());

        if (!deferTransform) {
            skinnedObject_->Update(dxCommon, lightVP);
        }
    } else if (object_) {
        object_->SetScale({GetVisualScale(), GetVisualScale(), GetVisualScale()});
        object_->SetPosition(position_);
        object_->SetRotation(rotation_);
        if (!deferTransform) {
            object_->Update(lightVP);
        }
    }
}

// Object3d の行列を更新する（ライトカメラの行列も渡す）
void Player::UpdateTransform(const Engine::Matrix4x4 &lightVP, Engine::DirectXCommon *dxCommon) {
    if (isSkinned_ && skinnedObject_) {
        skinnedObject_->SetPosition(position_);
        skinnedObject_->SetRotation(rotation_);
        skinnedObject_->SetScale({GetVisualScale(), GetVisualScale(), GetVisualScale()});
        // 演出中もGPUスキニング頂点を生成する。nullptrでは着地まで未生成になる。
        skinnedObject_->Update(dxCommon, lightVP);
    } else if (object_) {
        // 物理更新を止めた到着演出でも、外部指定の座標を描画へ反映する。
        object_->SetPosition(position_);
        object_->SetRotation(rotation_);
        object_->SetScale({GetVisualScale(), GetVisualScale(), GetVisualScale()});
        object_->Update(lightVP);
    }
}

// ドアに触れているか判定して、触れていてかつFキーがトリガーされたらワープする
void Player::DoorWarp(StageMap &map) {
    // 1. プレイヤーの足元のグリッド座標（整数）を計算
    int gx = static_cast<int>(std::floor(position_.x + StageGrid::kHalfCell));
    int gyBottom = static_cast<int>(std::floor(position_.y + tuning_.groundProbeDepth));
    int gz = static_cast<int>(std::floor(position_.z + StageGrid::kHalfCell));

    // 現在足元にあるセルを取得
    int doorY = static_cast<int>(std::floor(position_.y + StageGrid::kHalfCell));
    const MapCell *cell = map.GetCell(gx, doorY, gz);
    if (!cell || cell->type != BlockType::Door) {
        doorY = gyBottom;
        cell = map.GetCell(gx, doorY, gz);
    }

    // 毎フレーム一度falseに戻す
    isNearDoor_ = false;

    // 足元がドアブロックだった場合
    if (cell && cell->type == BlockType::Door) {
        isNearDoor_ = true;

        // ドアの上に「Fキー」などのUIを出すワールド座標を設定
        nearDoorWorldPos_ = {static_cast<float>(gx), static_cast<float>(doorY) + 1.0f, static_cast<float>(gz)};

        // 【ワープ実行処理】
        // ドアの中にいて、Fキーが押され、かつ「ワープ直後フラグ」が立っていない場合のみ実行
        if (IsInteractTriggered() && !hasJustWarped_) {
            // 2. マップ全体から、自分（gx, gyBottom, gz）と同じドア番号(variant)を持つ相方の座標を検索
            // ※前回 StageMap に追加した関数を呼び出します
            Int3 destination = map.FindPairedDoor(gx, doorY, gz);

            // 3. 相方のドアが見つかった場合（検索結果が現在の座標と異なる場合）
            if (destination.x != gx || destination.y != doorY || destination.z != gz) {
                // ワープ先の座標を設定
                // ※ destination.y（ブロックの底面）にプレイヤーの足元がぴったり乗るよう、
                //    キノピオ隊長の着地位置として少しだけ高さを浮かせます（+0.1fなど環境に合わせて調整）
                const Engine::Vector3 exitPosition = {static_cast<float>(destination.x),
                                                      static_cast<float>(destination.y) + tuning_.doorExitLift,
                                                      static_cast<float>(destination.z)};
                // Inspect the exit without opening gates or consuming the held key.
                if (CheckCollision(exitPosition, map, false)) {
                    return;
                }
                position_ = exitPosition;
                coyoteFramesRemaining_ = 0;
                isGrounded_ = false;

                // ワープした衝撃で物理移動がバグらないよう、落下速度や移動慣性を完全にゼロにリセット
                velocity_ = {0.0f, 0.0f, 0.0f};

                // ワープ直後フラグを立てる（これでこのフレームや次フレームでの連続誤作動を防ぐ）
                hasJustWarped_ = true;
            }
        }
    } else {
        // 4. ドアから完全に離れたら、再ワープ防止フラグをリセットする
        // これにより、別のドア（または一度離れて入り直した時）で再びワープができるようになります
        hasJustWarped_ = false;
    }
}

// 接触回収の鍵と操作で拾う扉用の鍵を判定し、回収数と所持状態を更新する。
void Player::KeyUpdate(StageMap &map) {
    // プレイヤーの中心付近（足元〜腰）のマスを取得
    int gx = static_cast<int>(std::floor(position_.x + StageGrid::kHalfCell));
    int gy = static_cast<int>(std::floor(position_.y + StageGrid::kHalfCell));
    int gz = static_cast<int>(std::floor(position_.z + StageGrid::kHalfCell));

    const MapCell *cell = map.GetCell(gx, gy, gz);

    if (cell && cell->type == BlockType::Key && cell->variant == 1) {
        ++collectedLevelKeys_;
        map.RemoveBlock(gx, gy, gz);
        map.RequestRebuild();
        return;
    }
    if (cell && cell->type == BlockType::Key && !hasKey_) {
        isNearKey_ = true;
        nearKeyWorldPos_ = {static_cast<float>(gx), static_cast<float>(gy) + 1.0f, static_cast<float>(gz)};

        if (IsInteractTriggered()) {
            hasKey_ = true;
            ++collectedLevelKeys_;
            map.RemoveBlock(gx, gy, gz);
            map.RequestRebuild();
        }
    }
}

//鍵ブロックUI判定関数

void Player::KeyBlockUIUpdate(StageMap &map) {
    if (!hasKey_) {
        return;
    }

    int px = static_cast<int>(std::floor(position_.x + StageGrid::kHalfCell));
    int py = static_cast<int>(std::floor(position_.y + StageGrid::kHalfCell));
    int pz = static_cast<int>(std::floor(position_.z + StageGrid::kHalfCell));

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dz = -1; dz <= 1; ++dz) {
                const MapCell *cell = map.GetCell(px + dx, py + dy, pz + dz);

                if (cell && cell->type == BlockType::KeyBlock) {
                    isNearKeyBlock_ = true;
                    nearKeyBlockWorldPos_ = {static_cast<float>(px + dx), static_cast<float>(py + dy) + 1.0f,
                                             static_cast<float>(pz + dz)};
                    return;
                }
            }
        }
    }
}

bool Player::IsJumpTriggered() const {
    return input_ && (input_->TriggerKey(DIK_SPACE) || input_->TriggerControllerButton(XINPUT_GAMEPAD_A));
}

bool Player::IsInteractTriggered() const {
    return input_ && (input_->TriggerKey(DIK_F) || input_->TriggerControllerButton(XINPUT_GAMEPAD_X));
}

// キーやスティックの強さから、走行入力が有効かを判定する。
bool Player::IsRunInputActive() const {
    if (!input_) {
        return false;
    }

    if (input_->PushKey(DIK_LSHIFT) || input_->PushKey(DIK_RSHIFT)) {
        return true;
    }

    const Engine::GamePadState &gamePad = input_->GetGamePadState();
    const float stickPower = std::hypot(gamePad.leftStickX, gamePad.leftStickY);
    return input_->IsGamePadConnected() &&
           (stickPower > tuning_.runStickThreshold || gamePad.rightTrigger > tuning_.runTriggerThreshold);
}

// プレイヤーの状態に合うモーションを選び、切り替えと再生時刻を反映する。
void Player::ApplySkinnedAnimation(const IPlayerState &state) {
    if (!skinnedObject_) {
        return;
    }

    auto *model = skinnedObject_->GetModel();
    if (!model) {
        return;
    }

    const auto &motions = model->GetMotions();
    if (motions.empty()) {
        return;
    }

    if (hasDedicatedMotions_) {
        ApplyDedicatedAnimation(state);
        return;
    }

    const bool stateChanged = animationState_ != &state;

    // 自動生成される Idle はバインドポーズなので、停止時に選ぶとTポーズへ戻ってしまう。
    // 待機専用モーションがないモデルでは、直前のGPUスキニング結果を速度0で保持する。
    if (state.HoldPose()) {
        const int activeMotionIndex = model->GetActiveMotionIndex();
        if (activeMotionIndex >= 0 && activeMotionIndex < static_cast<int>(motions.size())) {
            const std::string &activeMotionName = motions[static_cast<size_t>(activeMotionIndex)].name;
            const bool activeMotionIsGeneratedIdle = ToLower(activeMotionName) == "idle";

            // 通常の移動停止では直前の姿勢を保持する。
            // Jump/Ladderから戻った直後は空中・登攀姿勢を固定せず、
            // 下の処理で歩行モーション由来の待機姿勢へ明示的に戻す。
            const bool canHoldCurrentPose = !animationState_ || animationState_->CanHoldAfter();
            if (!activeMotionIsGeneratedIdle && canHoldCurrentPose) {
                animationState_ = &state;
                skinnedObject_->SetAnimationSpeed(0.0f);
                skinnedObject_->SetPlayCustomAnimation(true);
                return;
            }
        }

        // 起動直後など、既に生成Idleが選ばれている場合は歩行モーションの
        // 自然なフレームへ切り替えて停止姿勢として保持する。
        int holdMotionIndex = FindMotionIndexByName(motions, {"walk", "run", "sprint"});
        if (holdMotionIndex < 0) {
            holdMotionIndex = 0;
        }
        model->SetActiveMotionIndex(holdMotionIndex);
        if (stateChanged || skinnedObject_->GetCurrentKeyframeTime() <= 0.0f) {
            const float holdTime =
                (std::max)(0.0f, motions[static_cast<size_t>(holdMotionIndex)].duration * tuning_.holdMotionFraction);
            skinnedObject_->SetCurrentKeyframeTime(holdTime);
        }
        animationState_ = &state;
        skinnedObject_->SetAnimationSpeed(0.0f);
        skinnedObject_->SetPlayCustomAnimation(true);
        return;
    }

    int targetMotionIndex = FindMotionIndexByName(motions, state.MotionHints());
    if (targetMotionIndex < 0) {
        targetMotionIndex = FindMotionIndexByName(motions, state.FallbackHints());
    }
    if (targetMotionIndex < 0) {
        targetMotionIndex = state.FallbackMotion(static_cast<int>(motions.size()));
    }

    model->SetActiveMotionIndex(targetMotionIndex);

    animationState_ = &state;

    if (stateChanged) {
        skinnedObject_->SetCurrentKeyframeTime(0.0f);
    }

    // モーションが1本しかないモデルでも再生を止めない。
    // 停止時にカスタムアニメーションを無効化すると、GPUスキニングへ
    // バインドポーズ（Tポーズ）が渡るため、待機中も有効な姿勢を維持する。
    skinnedObject_->SetAnimationSpeed(state.AnimationSpeed());
    skinnedObject_->SetPlayCustomAnimation(true);
}

// 行動ごとの専用クリップを選び、短い補間で滑らかに切り替える。
void Player::ApplyDedicatedAnimation(const IPlayerState &state) {
    auto *model = skinnedObject_->GetModel();
    std::string_view name = state.Name();
    if (name == "Jump" && velocity_.y < 0) {
        name = "Fall";
    }
    const int target = FindMotionIndexByName(model->GetMotions(), {ToLower(name)});
    if (target < 0) {
        return;
    }
    const int selected = skinnedObject_->IsMotionBlending() ? skinnedObject_->GetBlendTargetMotionIndex()
                                                            : model->GetActiveMotionIndex();
    if (selected != target) {
        // 短い空中アクションは、着地する前に専用姿勢へ切り替える。
        const float blend = name == "GroundPound" ? tuning_.poundBlendSeconds
                            : name == "WallJump"  ? tuning_.wallJumpBlendSeconds
                            : name == "AirDash"   ? tuning_.dashBlendSeconds
                                                  : tuning_.defaultBlendSeconds;
        skinnedObject_->StartMotionBlend(target, blend);
        skinnedObject_->SetCurrentKeyframeTime(0);
    }
    skinnedObject_->SetLoopCustomAnimation(name != "Jump" && name != "LongJump" && name != "AirDash" &&
                                          name != "WallJump" && name != "GroundPound");
    float speed = 1;
    if (name == "Ladder") {
        const float distance = std::abs(animationDisplacement_.x) + std::abs(animationDisplacement_.y) +
                               std::abs(animationDisplacement_.z);
        speed = distance < kLadderAnimationMotionEpsilon ? 0.f : animationDisplacement_.y < 0 ? -1.f : 1.f;
    }
    skinnedObject_->SetAnimationSpeed(speed);
    skinnedObject_->SetPlayCustomAnimation(true);
    animationState_ = &state;
}

// 衝突判定ロジック
bool Player::CheckCollision(const Engine::Vector3 &pos, StageMap &map, bool allowKeyUse) {
    // DebugView は表示中の地形と StageMap が別物なので、グリッドの壁判定を使わない。
    // 足元だけは簡易床として残し、自由移動中に落下し続けないようにする。
    if (!stageCollisionEnabled_) {
        if (pos.y < 0.0f) {
            return true;
        }
        return CheckExternalCollision(pos);
    }

    // 描画と同じく整数座標をセル中心として扱い、プレイヤーAABBが重なる
    // 全セルを調べる。旧処理だけY座標に+0.5がなく、床から約半マス浮いていた。
    const auto [minX, maxX, minY, maxY, minZ, maxZ] = StageCollision::PlayerCells(pos, radius_);

    for (int gy = minY; gy <= maxY; ++gy) {
        for (int gz = minZ; gz <= maxZ; ++gz) {
            for (int gx = minX; gx <= maxX; ++gx) {

                // 指定した座標のセル情報を取得
                const MapCell *cell = map.GetCell(gx, gy, gz);

                // ▼ 追加：鍵ブロックの判定と破壊 ▼
                if (cell && cell->type == BlockType::KeyBlock) {
                    if (hasKey_ && allowKeyUse) {
                        // 鍵を持っている場合は開ける（消費する）
                        hasKey_ = false;
                        // ★ 変更：1マスだけではなく、繋がっている塊をすべて消す
                        map.RemoveConnectedKeyBlocks(gx, gy, gz);
                        map.RequestRebuild(); // ステージの見た目を再構築

                        // ブロックが消えたので、ここには壁が無いこととして判定を続ける
                        continue;
                    } else {
                        // 鍵を持っていない場合は普通の壁として扱う
                        return true;
                    }
                }
                // ▲ ここまで ▲

                // ★ 変更：動く足場は固定グリッド判定から除外する
                if (cell && cell->isSolid && cell->type != BlockType::MovingFloor) {
                    return true;
                }

                // Switches maintain each cell's solidity. An opened gate must not
                // return early and skip another wall intersecting the same player AABB.
            }
        }
    }

    // ★ 追加：動いている足場のワールド座標判定（floatにバラして渡す）
    if (map.GetIntersectingMovingFloor(pos.x, pos.y, pos.z, radius_.x, radius_.y, radius_.z)) {
        return true;
    }

    if (CheckExternalCollision(pos)) {
        return true;
    }

    return false;
}

// Blender側から取り込んだ当たり判定と、プレイヤーの重なりを検査する。
bool Player::CheckExternalCollision(const Engine::Vector3 &pos) const {
    // 外部レベルを使わない従来ステージでは、追加判定を行わず即座に終了する。
    if (!externalCollisionBoxes_) {
        return false;
    }

    // position_は足元基準なので、Y方向だけ上へプレイヤー身長を伸ばす。
    const Engine::Vector3 playerMin = {pos.x - radius_.x, pos.y, pos.z - radius_.z};
    const Engine::Vector3 playerMax = {pos.x + radius_.x, pos.y + radius_.y * 2.0f, pos.z + radius_.z};

    // 辺同士が触れているだけの状態は「重なり」に含めない。
    // これにより床の上へ静止しているプレイヤーが常時衝突状態になるのを防ぐ。
    for (const WorldCollisionBox &box : *externalCollisionBoxes_) {
        if (playerMin.x < box.maximum.x && playerMax.x > box.minimum.x && playerMin.y < box.maximum.y &&
            playerMax.y > box.minimum.y && playerMin.z < box.maximum.z && playerMax.z > box.minimum.z) {
            return true;
        }
    }
    return false;
}

// リスポーン処理：座標をリスポーンポイントに戻し、速度と回転をリセット
void Player::Respawn(bool preserveKey) {
    actionFlow_.Reset();
    animationState_ = nullptr;
    failurePending_ = false;
    presentationScale_ = 1;
    position_ = respawnPosition_;
    velocity_ = {0.0f, 0.0f, 0.0f};
    rotation_ = {0.0f, 0.0f, 0.0f};

    // A retry keeps the already-collected world state; losing its removed key would soft-lock the gate.
    if (!preserveKey) {
        hasKey_ = false;
        collectedLevelKeys_ = 0;
    }
    isGrounded_ = false;
    isOnLadder_ = false;
    ladderBottomExitUntilRelease_ = false;
    hasJustWarped_ = false;
    coyoteFramesRemaining_ = 0;
    ResetAirActions();
    poundLandingPending_ = false;
    wallNormal_ = {};
}

// Pスイッチの更新：足元のセルをチェックして、Pスイッチがあればマップに状態変更を通知
void Player::PSwitchUpdate(StageMap &map) {
    // プレイヤーの中心座標から足元のインデックスを計算
    int gx = static_cast<int>(std::floor(position_.x + StageGrid::kHalfCell));
    // 0.1fだと浮いている判定になりやすいので、少し余裕を持たせるか
    // 現在の座標(position_.y)の真下を正確に狙います
    int gyBottom = static_cast<int>(std::floor(position_.y + tuning_.groundProbeDepth));
    int gz = static_cast<int>(std::floor(position_.z + StageGrid::kHalfCell));

    const MapCell *cellBelow = map.GetCell(gx, static_cast<int>(std::floor(position_.y + StageGrid::kHalfCell)), gz);
    if (!cellBelow || cellBelow->type != BlockType::PSwitch) {
        cellBelow = map.GetCell(gx, gyBottom, gz);
    }

    if (cellBelow && cellBelow->type == BlockType::PSwitch) {
        isNearPSwitch_ = true;
        nearPSwitchWorldPos_ = {static_cast<float>(gx), static_cast<float>(gyBottom) + 1.0f, static_cast<float>(gz)};

        if (IsInteractTriggered()) {
            map.SetPSwitchActive(cellBelow->variant);
        }
    }
}

// 操作範囲のON/OFFスイッチを確認し、入力時にステージ状態を反転する。
void Player::OnOffSwitchUpdate(StageMap &map) {
    if (IsInteractTriggered()) {
        // プレイヤーの現在位置（マス目）
        int px = static_cast<int>(std::floor(position_.x + StageGrid::kHalfCell));
        int py = static_cast<int>(std::floor(position_.y + StageGrid::kHalfCell));
        int pz = static_cast<int>(std::floor(position_.z + StageGrid::kHalfCell));

        bool switchFound = false;

        // プレイヤーの周囲（上下左右前後 3x3x3マス）をチェック
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dz = -1; dz <= 1; ++dz) {
                    const MapCell *cell = map.GetCell(px + dx, py + dy, pz + dz);
                    // 近くにスイッチがあればフラグを立てる
                    if (cell && cell->type == BlockType::OnOffSwitch) {
                        switchFound = true;
                    }
                }
            }
        }

        // スイッチが見つかっていればON/OFFを切り替える
        if (switchFound) {
            map.ToggleOnState();
            // （効果音を鳴らす処理をここに入れると気持ちいいです！）
        }
    }
}

// 描画：内部で持っている Object3d を描画
void Player::Draw() {
    if (isSkinned_ && skinnedObject_) {
        skinnedObject_->Draw();
    } else if (object_) {
        object_->Draw();
    }
}

// 影の描画：ライトカメラの行列を渡して影を描く
void Player::DrawShadow(const Engine::Matrix4x4 &lightViewProjection) {
    if (isSkinned_ && skinnedObject_) {
        skinnedObject_->DrawShadow(lightViewProjection);
    } else if (object_) {
        object_->DrawShadow(lightViewProjection);
    }
}

// プレイヤーの位置を壁越しにも示すため、専用設定で形状を描く。
void Player::DrawHighlight() {
    // Reuse the current GPU-skinned vertices and unchanged transform/material buffers.
    if (isSkinned_ && skinnedObject_) {
        skinnedObject_->Draw(true);
    } else if (object_) {
        object_->Draw();
    }
}

// 足元の崩れる床を検出し、崩壊の進行を開始する。
void Player::CrumbleUpdate(StageMap &map) {
    int gx = static_cast<int>(std::floor(position_.x));
    int gyBottom = static_cast<int>(std::floor(position_.y - tuning_.footProbeDepth));
    int gz = static_cast<int>(std::floor(position_.z));

    const MapCell *cellBelow = map.GetCell(gx, gyBottom, gz);

    if (cellBelow && cellBelow->type == BlockType::CrumblingFloor && !cellBelow->isHidden) {
        map.StartCrumbling({gx, gyBottom, gz});
    }
}

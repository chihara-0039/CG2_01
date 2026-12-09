#pragma once
// 外部ファイルがない場合も、従来と同じ動作を保つ初期値。
struct PlayerTuning {
    float walkScale = 0.5f; // 歩行の入力倍率（倍率）
    float runScale = 0.8f; // 走行の入力倍率（倍率）
    float ladderSpeed = 0.12f; // 梯子の移動速度（m/frame）
    float ladderSnap = 0.6f; // 梯子への吸着率（倍率）
    float gravity = -0.015f; // 重力（m/frame^2）
    float jumpSpeed = 0.2f; // ジャンプの初速度（m/frame）
    float coyoteFrames = 6.0f; // コヨーテジャンプ猶予（frame）
    float groundAcceleration = 0.08f; // 通常地形の加速（m/frame^2）
    float iceAcceleration = 0.01f; // 氷の加速（m/frame^2）
    float groundFriction = 0.7f; // 通常地形の速度維持率（倍率）
    float iceFriction = 0.98f; // 氷の速度維持率（倍率）
    float longJumpSpeed = 0.19f; // ロングジャンプ水平速度（m/frame）
    float longJumpAcceleration = 0.002f; // ロングジャンプ空中加速（m/frame^2）
    float longJumpFriction = 0.99f; // ロングジャンプ速度維持率（倍率）
    float dashFrames = 10.0f; // 空中ダッシュの持続（frame）
    float dashSpeed = 0.24f; // 空中ダッシュ水平速度（m/frame）
    float dashFallSpeed = -0.015f; // 空中ダッシュ落下速度（m/frame）
    float wallJumpSpeed = 0.21f; // 壁蹴り水平速度（m/frame）
    float wallJumpRise = 0.26f; // 壁蹴り上昇速度（m/frame）
    float wallKickFrames = 12.0f; // 壁蹴り慣性の持続（frame）
    float wallKickCooldown = 14.0f; // 壁蹴り再入力の間隔（frame）
    float wallAcceleration = 0.003f; // 壁蹴り空中加速（m/frame^2）
    float wallFriction = 0.97f; // 壁蹴り速度維持率（倍率）
    float poundStartSpeed = 0.38f; // ヒップドロップ初速（m/frame）
    float poundAcceleration = 0.025f; // ヒップドロップ加速（m/frame^2）
    float poundMaxSpeed = 0.58f; // ヒップドロップ上限速度（m/frame）
};

#include "GameAdjustments.h"
#include <cmath>

// 登録時だけ値の参照先を保持し、毎フレームの文字列検索やファイルI/Oを避ける。
void GameAdjustments::Bind(const char *group, const char *key, const char *label, const char *unit,
                           float &target, float minimum, float maximum, bool integer) {
    const auto number = [](float value) { return std::round(static_cast<double>(value) * 1000000) / 1000000; };
    store_.Add({group, key, label, unit, number(target), number(minimum), number(maximum), integer});
    targets_.push_back(&target);
}
// RGBAも通常の数値項目として編集・検証・保存する。
void GameAdjustments::BindColor(const std::string &group, const char *prefix, Vector4 &color) {
    const std::pair<const char *, float *> channels[] = {{"r", &color.x}, {"g", &color.y}, {"b", &color.z}, {"a", &color.w}};
    for (const auto &[channel, value] : channels) {
        const auto key = std::string(prefix) + "_" + channel;
        Bind(group.c_str(), key.c_str(), key.c_str(), "0-1", *value, 0, 1);
    }
}
// 調整可能な値のみ登録し、描画形式やブロック種別などの構造定義はコードに残す。
GameAdjustments::GameAdjustments() {
    Bind("player", "walkScale", "歩行の入力倍率", "倍率", player_.walkScale, 0.05f, 2.0f, false);
    Bind("player", "runScale", "走行の入力倍率", "倍率", player_.runScale, 0.05f, 3.0f, false);
    Bind("player", "ladderSpeed", "梯子の移動速度", "m/frame", player_.ladderSpeed, 0.01f, 0.5f, false);
    Bind("player", "ladderSnap", "梯子への吸着率", "倍率", player_.ladderSnap, 0.0f, 1.0f, false);
    Bind("player", "gravity", "重力", "m/frame^2", player_.gravity, -0.1f, -0.001f, false);
    Bind("player", "jumpSpeed", "ジャンプの初速度", "m/frame", player_.jumpSpeed, 0.05f, 0.5f, false);
    Bind("player", "coyoteFrames", "コヨーテジャンプ猶予", "frame", player_.coyoteFrames, 0.0f, 30.0f, true);
    Bind("player", "groundAcceleration", "通常地形の加速", "m/frame^2", player_.groundAcceleration, 0.001f, 0.3f, false);
    Bind("player", "iceAcceleration", "氷の加速", "m/frame^2", player_.iceAcceleration, 0.001f, 0.2f, false);
    Bind("player", "groundFriction", "通常地形の速度維持率", "倍率", player_.groundFriction, 0.1f, 0.999f, false);
    Bind("player", "iceFriction", "氷の速度維持率", "倍率", player_.iceFriction, 0.1f, 0.999f, false);
    Bind("player", "longJumpSpeed", "ロングジャンプ水平速度", "m/frame", player_.longJumpSpeed, 0.05f, 0.5f, false);
    Bind("player", "longJumpAcceleration", "ロングジャンプ空中加速", "m/frame^2", player_.longJumpAcceleration, 0.0f, 0.05f, false);
    Bind("player", "longJumpFriction", "ロングジャンプ速度維持率", "倍率", player_.longJumpFriction, 0.1f, 1.0f, false);
    Bind("player", "dashFrames", "空中ダッシュの持続", "frame", player_.dashFrames, 1.0f, 60.0f, true);
    Bind("player", "dashSpeed", "空中ダッシュ水平速度", "m/frame", player_.dashSpeed, 0.05f, 0.7f, false);
    Bind("player", "dashFallSpeed", "空中ダッシュ落下速度", "m/frame", player_.dashFallSpeed, -0.2f, 0.0f, false);
    Bind("player", "wallJumpSpeed", "壁蹴り水平速度", "m/frame", player_.wallJumpSpeed, 0.05f, 0.5f, false);
    Bind("player", "wallJumpRise", "壁蹴り上昇速度", "m/frame", player_.wallJumpRise, 0.05f, 0.5f, false);
    Bind("player", "wallKickFrames", "壁蹴り慣性の持続", "frame", player_.wallKickFrames, 1.0f, 60.0f, true);
    Bind("player", "wallKickCooldown", "壁蹴り再入力の間隔", "frame", player_.wallKickCooldown, 1.0f, 60.0f, true);
    Bind("player", "wallAcceleration", "壁蹴り空中加速", "m/frame^2", player_.wallAcceleration, 0.0f, 0.05f, false);
    Bind("player", "wallFriction", "壁蹴り速度維持率", "倍率", player_.wallFriction, 0.1f, 1.0f, false);
    Bind("player", "poundStartSpeed", "ヒップドロップ初速", "m/frame", player_.poundStartSpeed, 0.1f, 0.8f, false);
    Bind("player", "poundAcceleration", "ヒップドロップ加速", "m/frame^2", player_.poundAcceleration, 0.001f, 0.1f, false);
    Bind("player", "poundMaxSpeed", "ヒップドロップ上限速度", "m/frame", player_.poundMaxSpeed, 0.1f, 1.0f, false);
    Bind("camera_controls", "mouseSpeed", "マウス感度", "rad/pixel", camera_.mouseSpeed, 0.0001f, 0.03f, false);
    Bind("camera_controls", "keySpeed", "矢印キー・画面端の回転速度", "rad/frame", camera_.keySpeed, 0.001f, 0.15f, false);
    Bind("camera_controls", "stickSpeed", "スティック回転速度", "rad/frame", camera_.stickSpeed, 0.001f, 0.2f, false);
    Bind("camera_controls", "keyboardZoom", "Q/Eズーム速度", "rad/frame", camera_.keyboardZoom, 0.001f, 0.05f, false);
    Bind("camera_controls", "triggerZoom", "トリガーズーム速度", "rad/frame", camera_.triggerZoom, 0.001f, 0.08f, false);
    Bind("camera_controls", "targetHeight", "注視点の高さ", "m", camera_.targetHeight, 0.1f, 3.0f, false);
    Bind("island_rotation", "baseDuration", "小さな島の回転時間", "秒", rotation_.baseDuration, 0.1f, 5.0f, false);
    Bind("island_rotation", "sizeThreshold", "延長し始める島の幅", "マス", rotation_.sizeThreshold, 1.0f, 100.0f, true);
    Bind("island_rotation", "extraPerCell", "1マスごとの延長", "秒/マス", rotation_.extraPerCell, 0.0f, 0.3f, false);
    Bind("island_rotation", "maxExtra", "延長の上限", "秒", rotation_.maxExtra, 0.0f, 5.0f, false);
    // 各ステージの画角。距離単位と対象ステージの識別子はプリセットの構造を保つ。
    const auto cameraPreset = [&](const std::string &group, GameplayCameraPresets::Preset &p) {
        Bind(group.c_str(), "angle", "開始時の水平角", "rad", p.angle, -6.284f, 6.284f);
        Bind(group.c_str(), "pitch", "開始時の見下ろし角", "rad", p.pitch, .1f, 1.5f);
        Bind(group.c_str(), "distance", "開始時の距離", "stage-size / m", p.distance, .1f, 100.f);
        Bind(group.c_str(), "height", "開始時の高さ", "stage-size / m", p.height, .1f, 100.f);
        Bind(group.c_str(), "fov", "開始時の画角", "rad", p.fov, .25f, 1.2f);
        Bind(group.c_str(), "wallAlpha", "壁の透過率", "0-1", p.wallAlpha, 0, 1);
    };
    cameraPreset("camera_default", defaultCamera_);
    for (auto &preset : cameraPresets_) {
        cameraPreset("camera_stage_" + std::to_string(preset.stage), preset);
    }
    for (size_t i = 0; i < particles_.fireworks.size(); ++i) {
        const auto group = "firework_palette_" + std::to_string(i);
        BindColor(group, "primary", particles_.fireworks[i].primary);
        BindColor(group, "secondary", particles_.fireworks[i].secondary);
    }
    const char *surfaces[] = {"dirt", "stone", "snow", "ice", "wet"};
    for (size_t i = 0; i < particles_.surfaces.size(); ++i) {
        auto &dust = particles_.surfaces[i];
        const auto group = "footstep_" + std::string(surfaces[i]);
        BindColor(group, "dust", dust.color);
        Bind(group.c_str(), "lift", "埃の浮き上がり倍率", "倍率", dust.lift, .1f, 5);
        if (dust.chip) {
            auto &chip = *dust.chip;
            BindColor(group, "chip", chip.color);
            Bind(group.c_str(), "size", "破片の基本サイズ", "m", chip.size, .001f, 1);
            Bind(group.c_str(), "sizeSpread", "破片サイズのばらつき", "m", chip.sizeSpread, 0, 1);
            Bind(group.c_str(), "stretch", "破片の縦倍率", "倍率", chip.stretch, .1f, 10);
            Bind(group.c_str(), "life", "破片の基本寿命", "秒", chip.life, .01f, 5);
            Bind(group.c_str(), "lifeSpread", "寿命のばらつき", "秒", chip.lifeSpread, 0, 5);
        }
    }
}
// 既知のキーをすべて検証できた時だけ、利用側へ新しい値を渡す。
bool GameAdjustments::Load(const std::filesystem::path &path) {
    if (!store_.Load(path)) {
        return false;
    }
    Sync();
    return true;
}
// UIからの入力もJSONと同じ許容範囲で検証する。
bool GameAdjustments::Set(size_t index, double value) {
    if (!store_.Set(index, std::round(value * 1000000) / 1000000)) {
        return false;
    }
    Sync();
    return true;
}
// 初期設定への復元はメモリ内に留め、明示的な保存を待つ。
void GameAdjustments::Reset() {
    store_.Reset();
    Sync();
}
// 更新成功後だけスナップショットを作り直し、プレイ中の参照コストを一定にする。
void GameAdjustments::Sync() {
    for (size_t i = 0; i < targets_.size(); ++i) {
        *targets_[i] = static_cast<float>(store_.Value(i));
    }
}

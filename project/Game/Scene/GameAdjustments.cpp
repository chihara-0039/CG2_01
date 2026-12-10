#include "GameAdjustments.h"
#include <cmath>

namespace {
constexpr double kStoredDecimalPrecision = 1000000.0;
}

// 登録時だけ値の参照先を保持し、毎フレームの文字列検索やファイルI/Oを避ける。
void GameAdjustments::Bind(const char *group, const char *key, const char *label, const char *unit,
                           float &target, float minimum, float maximum, bool integer) {
    const auto number = [](float value) {
        return std::round(static_cast<double>(value) * kStoredDecimalPrecision) / kStoredDecimalPrecision;
    };
    store_.Add({group, key, label, unit, number(target), number(minimum), number(maximum), integer});
    targets_.push_back(&target);
}
// RGBAも通常の数値項目として編集・検証・保存する。
void GameAdjustments::BindColor(const std::string &group, const char *prefix, Engine::Vector4 &color) {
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
    // 入力しきい値・衝突探査・姿勢補間も、調整用UIとJSONから編集する。
    Bind("player", "movementThreshold", "移動状態とみなす最低速度", "m/frame", player_.movementThreshold, 0.001f,
         0.05f);
    Bind("player", "directionThreshold", "方向を採用する最低入力", "0-1", player_.directionThreshold, 0.01f, 0.5f);
    Bind("player", "runStickThreshold", "走行へ切り替えるスティック入力", "0-1", player_.runStickThreshold, 0.1f, 1.0f);
    Bind("player", "runTriggerThreshold", "走行・大跳びトリガー入力", "0-1", player_.runTriggerThreshold, 0.05f, 1.0f);
    Bind("player", "ladderInputDeadZone", "梯子操作の入力しきい値", "0-1", player_.ladderInputDeadZone, 0.01f, 0.5f);
    Bind("player", "horizontalCollisionStep", "水平衝突の最大分割幅", "m", player_.horizontalCollisionStep, 0.01f,
         0.1f);
    Bind("player", "verticalCollisionStep", "落下衝突の最大分割幅", "m", player_.verticalCollisionStep, 0.01f, 0.1f);
    Bind("player", "wallProbeDistance", "壁蹴りの探査距離", "m", player_.wallProbeDistance, 0.02f, 0.2f);
    Bind("player", "groundProbeDepth", "足元セルの探査距離", "m", player_.groundProbeDepth, 0.01f, 0.2f);
    Bind("player", "footProbeDepth", "動く足場の探査深さ", "m", player_.footProbeDepth, 0.01f, 0.1f);
    Bind("player", "footProbeWidthScale", "足場探査の幅倍率", "倍率", player_.footProbeWidthScale, 0.5f, 1.0f);
    Bind("player", "footProbeHalfHeight", "足場探査の縦半径", "m", player_.footProbeHalfHeight, 0.01f, 0.1f);
    Bind("player", "waistProbeHeight", "梯子を検出する腰の高さ", "m", player_.waistProbeHeight, 0.2f, 1.5f);
    Bind("player", "ladderGripHeight", "梯子姿勢の基準高さ", "m", player_.ladderGripHeight, 0.5f, 2.0f);
    Bind("player", "doorExitLift", "扉の出口で浮かせる高さ", "m", player_.doorExitLift, 0.01f, 0.2f);
    Bind("player", "holdMotionFraction", "静止ポーズの再生位置", "0-1", player_.holdMotionFraction, 0.0f, 1.0f);
    Bind("player", "poundBlendSeconds", "ヒップドロップの姿勢補間時間", "秒", player_.poundBlendSeconds, 0.01f, 0.3f);
    Bind("player", "wallJumpBlendSeconds", "壁蹴りの姿勢補間時間", "秒", player_.wallJumpBlendSeconds, 0.01f, 0.3f);
    Bind("player", "dashBlendSeconds", "ダッシュの姿勢補間時間", "秒", player_.dashBlendSeconds, 0.01f, 0.3f);
    Bind("player", "defaultBlendSeconds", "通常の姿勢補間時間", "秒", player_.defaultBlendSeconds, 0.01f, 0.5f);
    Bind("player", "visualScale", "モデルの表示倍率", "倍率", player_.visualScale, 0.2f, 1.5f);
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
    // 編集カメラもプレイ用カメラとは別に調整できる。
    Bind("editor_camera", "wheelZoom", "ホイールのズーム速度", "m/notch", editorCamera_.wheelZoom, 0.0001f, 0.1f);
    Bind("editor_camera", "padOrbit", "パッドの周回速度", "rad/frame", editorCamera_.padOrbit, 0.001f, 0.2f);
    Bind("editor_camera", "padPan", "パッドの平行移動速度", "m/frame", editorCamera_.padPan, 0.001f, 1.0f);
    Bind("editor_camera", "padZoom", "パッドのズーム速度", "m/frame", editorCamera_.padZoom, 0.001f, 1.0f);
    Bind("editor_camera", "mouseOrbit", "マウスの周回速度", "rad/pixel", editorCamera_.mouseOrbit, 0.0001f, 0.05f);
    Bind("editor_camera", "mousePan", "マウスの平行移動速度", "m/pixel", editorCamera_.mousePan, 0.0001f, 0.2f);
    Bind("editor_camera", "minimumDistance", "最小のカメラ距離", "m", editorCamera_.minimumDistance, 0.1f, 10.0f);
    // 粒子の動きを管理するエンジン側にも、同じ外部設定と編集UIを渡す。
    Bind("particle_motion", "accentGravity", "演出粒の落下係数", "m/s^2", particleMotion_.accentGravity, 0.0f, 5.0f);
    Bind("particle_motion", "accentBaseScale", "演出粒の基本拡縮", "倍率", particleMotion_.accentBaseScale, 0.0f, 3.0f);
    Bind("particle_motion", "accentPulseScale", "演出粒の膨らみ", "倍率", particleMotion_.accentPulseScale, 0.0f, 3.0f);
    Bind("particle_motion", "accentShrink", "演出粒の縮小率", "倍率", particleMotion_.accentShrink, 0.0f, 1.0f);
    Bind("particle_motion", "accentSpin", "演出粒の回転速度", "rad/s", particleMotion_.accentSpin, -10.0f, 10.0f);
    Bind("particle_motion", "dustDrag", "土煙の速度減衰", "1/s", particleMotion_.dustDrag, 0.1f, 20.0f);
    Bind("particle_motion", "dustRise", "土煙の浮上速度", "m/s", particleMotion_.dustRise, 0.0f, 2.0f);
    Bind("particle_motion", "dustBaseScale", "土煙の初期拡縮", "倍率", particleMotion_.dustBaseScale, 0.1f, 3.0f);
    Bind("particle_motion", "dustScaleGrowth", "土煙の拡大幅", "倍率", particleMotion_.dustScaleGrowth, 0.0f, 5.0f);
    Bind("particle_motion", "dustSpin", "土煙の回転速度", "rad/s", particleMotion_.dustSpin, -5.0f, 5.0f);
    Bind("particle_motion", "adventureGravity", "回収・配置粒の落下係数", "m/s^2", particleMotion_.adventureGravity,
         0.0f, 5.0f);
    Bind("particle_motion", "adventureBaseScale", "回収・配置粒の基本拡縮", "倍率", particleMotion_.adventureBaseScale,
         0.0f, 3.0f);
    Bind("particle_motion", "adventurePulseScale", "回収・配置粒の膨らみ", "倍率", particleMotion_.adventurePulseScale,
         0.0f, 3.0f);
    Bind("particle_motion", "inwardRingScale", "吸込リングの開始倍率", "倍率", particleMotion_.inwardRingScale, 1.0f,
         3.0f);
    Bind("particle_motion", "outwardRingScale", "展開リングの開始倍率", "倍率", particleMotion_.outwardRingScale, 0.0f,
         3.0f);
    Bind("particle_motion", "outwardRingGrowth", "展開リングの拡大幅", "倍率", particleMotion_.outwardRingGrowth, 0.0f,
         5.0f);
    Bind("particle_motion", "bubbleRingScale", "泡リングの開始倍率", "倍率", particleMotion_.bubbleRingScale, 0.0f,
         3.0f);
    Bind("particle_motion", "bubbleRingGrowth", "泡リングの拡大幅", "倍率", particleMotion_.bubbleRingGrowth, 0.0f,
         5.0f);
    Bind("particle_motion", "adventureShrink", "回収粒の消滅時縮小率", "倍率", particleMotion_.adventureShrink, 0.0f,
         1.0f);
    Bind("particle_motion", "pillarRiseFraction", "光柱の立上がり時間割合", "0-1", particleMotion_.pillarRiseFraction,
         0.01f, 1.0f);
    Bind("particle_motion", "pillarBaseHeight", "光柱の初期高さ倍率", "倍率", particleMotion_.pillarBaseHeight, 0.0f,
         1.0f);
    Bind("particle_motion", "adventureSpin", "回収・配置粒の回転速度", "rad/s", particleMotion_.adventureSpin, -10.0f,
         10.0f);
    Bind("particle_motion", "debrisGravity", "石片の落下係数", "m/s^2", particleMotion_.debrisGravity, 0.0f, 20.0f);
    Bind("particle_motion", "debrisSpinSpread", "石片の回転ばらつき", "rad/s", particleMotion_.debrisSpinSpread, 0.0f,
         15.0f);
    Bind("particle_motion", "debrisBaseSpin", "石片の基本回転速度", "rad/s", particleMotion_.debrisBaseSpin, 0.0f,
         10.0f);
    Bind("particle_motion", "debrisMinimumScale", "石片の終端拡縮", "倍率", particleMotion_.debrisMinimumScale, 0.0f,
         2.0f);
    Bind("particle_motion", "debrisRemainingScale", "石片の寿命に応じた拡縮", "倍率",
         particleMotion_.debrisRemainingScale, 0.0f, 2.0f);
    Bind("particle_motion", "fireworkGravity", "花火の落下加速", "m/frame^2", particleMotion_.fireworkGravity, 0.0f,
         0.02f);
    Bind("particle_motion", "fireworkMinimumSize", "花火の終端サイズ", "m", particleMotion_.fireworkMinimumSize, 0.001f,
         0.2f);
    Bind("particle_motion", "fireworkRemainingSize", "花火の寿命に応じたサイズ", "m",
         particleMotion_.fireworkRemainingSize, 0.0f, 0.5f);
    // 地形ギミックと敵の挙動は、型ごとの共通設定として外部化する。
    Bind("stage_cells", "timedAppearDelay", "時間差ブロックの出現間隔", "秒", stageCells_.timedAppearDelay, 0.1f,
         10.0f);
    Bind("stage_cells", "timedActiveSeconds", "時間差ブロックの表示時間", "秒", stageCells_.timedActiveSeconds, 0.1f,
         20.0f);
    Bind("stage_cells", "timedRestSeconds", "時間差ブロックの休止時間", "秒", stageCells_.timedRestSeconds, 0.1f,
         20.0f);
    Bind("stage_cells", "crumbleSeconds", "足場が崩れるまでの時間", "秒", stageCells_.crumbleSeconds, 0.1f, 10.0f);
    Bind("stage_cells", "respawnSeconds", "崩れた足場の復活時間", "秒", stageCells_.respawnSeconds, 0.1f, 30.0f);
    Bind("stage_cells", "movingFloorSpeed", "動く足場の往復速度", "rad/s", stageCells_.movingFloorSpeed, 0.1f, 5.0f);
    Bind("stage_cells", "walkerSpeed", "歩く敵の往復速度", "rad/s", stageCells_.walkerSpeed, 0.1f, 5.0f);
    Bind("stage_cells", "walkerRange", "歩く敵の移動幅", "m", stageCells_.walkerRange, 0.1f, 10.0f);
    Bind("stage_cells", "flyerSpeed", "飛ぶ敵の往復速度", "rad/s", stageCells_.flyerSpeed, 0.1f, 5.0f);
    Bind("stage_cells", "flyerRange", "飛ぶ敵の移動幅", "m", stageCells_.flyerRange, 0.1f, 10.0f);
    Bind("stage_cells", "chaserRange", "追尾する敵の活動範囲", "m", stageCells_.chaserRange, 1.0f, 20.0f);
    Bind("stage_cells", "chaserSpeed", "追尾する敵の速度", "m/s", stageCells_.chaserSpeed, 0.1f, 5.0f);
    Bind("stage_cells", "chaserReturnSpeed", "追尾する敵の帰還速度", "m/s", stageCells_.chaserReturnSpeed, 0.1f, 5.0f);
    Bind("stage_cells", "chaserArrivalDistance", "追尾する敵の到着許容距離", "m", stageCells_.chaserArrivalDistance,
         0.01f, 0.2f);
    // 発生量・サイズ・速度のばらつきは、演出ごとに独立して編集する。
    Bind("particle_landing_dust", "landingCount", "着地の煙の粒数", "個", particleEmission_.landingCount, 1.0f, 32.0f,
         true);
    Bind("particle_landing_dust", "landingRadius", "着地の煙の半径", "m", particleEmission_.landingRadius, 0.05f, 1.0f,
         false);
    Bind("particle_landing_dust", "landingHeight", "着地の煙の発生高さ", "m", particleEmission_.landingHeight, 0.0f,
         0.5f, false);
    Bind("particle_landing_dust", "landingWidth", "着地の煙の横幅", "m", particleEmission_.landingWidth, 0.05f, 2.0f,
         false);
    Bind("particle_landing_dust", "landingThickness", "着地の煙の縦幅", "m", particleEmission_.landingThickness, 0.01f,
         1.0f, false);
    Bind("particle_landing_dust", "landingSpeed", "着地の煙の水平速度", "m/frame", particleEmission_.landingSpeed,
         0.001f, 0.1f, false);
    Bind("particle_landing_dust", "landingRise", "着地の煙の上昇速度", "m/frame", particleEmission_.landingRise, 0.0f,
         0.05f, false);
    Bind("particle_landing_dust", "landingLife", "着地の煙の寿命", "秒", particleEmission_.landingLife, 0.05f, 2.0f,
         false);
    Bind("particle_storm_rain_splash", "rainDropCount", "雨しぶきの粒数", "個", particleEmission_.rainDropCount, 1.0f,
         12.0f, true);
    Bind("particle_storm_rain_splash", "rainSplashWidth", "雨しぶきの横幅", "m", particleEmission_.rainSplashWidth,
         0.005f, 0.2f, false);
    Bind("particle_storm_rain_splash", "rainSplashHeight", "雨しぶきの縦幅", "m", particleEmission_.rainSplashHeight,
         0.005f, 0.3f, false);
    Bind("particle_storm_rain_splash", "rainSplashRise", "雨しぶきの上昇速度", "m/frame",
         particleEmission_.rainSplashRise, 0.0f, 0.1f, false);
    Bind("particle_storm_rain_splash", "rainSplashSpeedLift", "雨しぶき速度の上方向倍率", "倍率",
         particleEmission_.rainSplashSpeedLift, 0.0f, 2.0f, false);
    Bind("particle_storm_rain_splash", "rainSplashColorGain", "雨しぶきの明るさ", "倍率",
         particleEmission_.rainSplashColorGain, 0.1f, 3.0f, false);
    Bind("particle_storm_rain_splash", "rainSplashMinimumAlpha", "雨しぶきの最小不透明度", "0-1",
         particleEmission_.rainSplashMinimumAlpha, 0.0f, 1.0f, false);
    Bind("particle_snow_impact", "snowPuffLift", "雪煙の発生高さ", "m", particleEmission_.snowPuffLift, 0.0f, 0.3f,
         false);
    Bind("particle_snow_impact", "snowPuffWidth", "雪煙の横幅", "m", particleEmission_.snowPuffWidth, 0.01f, 0.5f,
         false);
    Bind("particle_snow_impact", "snowPuffHeight", "雪煙の縦幅", "m", particleEmission_.snowPuffHeight, 0.005f, 0.3f,
         false);
    Bind("particle_snow_impact", "snowPuffAlpha", "雪煙の不透明度", "0-1", particleEmission_.snowPuffAlpha, 0.0f, 1.0f,
         false);
    Bind("particle_snow_impact", "snowPuffLife", "雪煙の寿命", "秒", particleEmission_.snowPuffLife, 0.05f, 2.0f,
         false);
    Bind("particle_snow_impact", "snowFlakeCount", "跳ねる雪片の粒数", "個", particleEmission_.snowFlakeCount, 1.0f,
         12.0f, true);
    Bind("particle_snow_impact", "snowFlakeLift", "雪片の発生高さ", "m", particleEmission_.snowFlakeLift, 0.0f, 0.3f,
         false);
    Bind("particle_snow_impact", "snowFlakeSize", "雪片の大きさ", "m", particleEmission_.snowFlakeSize, 0.005f, 0.2f,
         false);
    Bind("particle_snow_impact", "snowFlakeSpeed", "雪片の初速度", "m/frame", particleEmission_.snowFlakeSpeed, 0.001f,
         0.05f, false);
    Bind("particle_snow_impact", "snowFlakeMinimumAlpha", "雪片の最小不透明度", "0-1",
         particleEmission_.snowFlakeMinimumAlpha, 0.0f, 1.0f, false);
    Bind("particle_surface_contact", "contactCountBase", "足元粒子の基本数", "個", particleEmission_.contactCountBase,
         1.0f, 16.0f, true);
    Bind("particle_surface_contact", "contactCountGain", "強さに対する足元粒子の増加", "個/倍率",
         particleEmission_.contactCountGain, 0.0f, 16.0f, false);
    Bind("particle_surface_contact", "contactRadiusBase", "足元粒子の基本半径", "m",
         particleEmission_.contactRadiusBase, 0.0f, 0.5f, false);
    Bind("particle_surface_contact", "contactRadiusSpread", "足元粒子の半径ばらつき", "m",
         particleEmission_.contactRadiusSpread, 0.0f, 0.5f, false);
    Bind("particle_surface_contact", "contactSizeBase", "足元粒子の基本サイズ", "m", particleEmission_.contactSizeBase,
         0.01f, 0.8f, false);
    Bind("particle_surface_contact", "contactSizeSpread", "足元粒子のサイズばらつき", "m",
         particleEmission_.contactSizeSpread, 0.0f, 0.8f, false);
    Bind("particle_surface_contact", "contactHeight", "足元粒子の発生高さ", "m", particleEmission_.contactHeight, 0.0f,
         0.5f, false);
    Bind("particle_surface_contact", "contactHeightSpread", "足元粒子の高さばらつき", "m",
         particleEmission_.contactHeightSpread, 0.0f, 0.5f, false);
    Bind("particle_surface_contact", "contactWidthSpread", "足元粒子の幅ばらつき", "倍率",
         particleEmission_.contactWidthSpread, 0.0f, 1.0f, false);
    Bind("particle_surface_contact", "contactRadialSpeed", "足元粒子の放射速度", "m/s",
         particleEmission_.contactRadialSpeed, 0.0f, 2.0f, false);
    Bind("particle_surface_contact", "contactBackSpeed", "足元粒子の後方速度", "m/s",
         particleEmission_.contactBackSpeed, 0.0f, 2.0f, false);
    Bind("particle_surface_contact", "contactRiseBase", "足元粒子の基本浮上速度", "m/s",
         particleEmission_.contactRiseBase, 0.0f, 2.0f, false);
    Bind("particle_surface_contact", "contactRiseSpread", "足元粒子の浮上速度ばらつき", "m/s",
         particleEmission_.contactRiseSpread, 0.0f, 2.0f, false);
    Bind("particle_surface_contact", "contactShadeBase", "足元粒子の基本明るさ", "倍率",
         particleEmission_.contactShadeBase, 0.1f, 1.0f, false);
    Bind("particle_surface_contact", "contactShadeSpread", "足元粒子の明るさばらつき", "倍率",
         particleEmission_.contactShadeSpread, 0.0f, 1.0f, false);
    Bind("particle_surface_contact", "contactLifeBase", "足元粒子の基本寿命", "秒", particleEmission_.contactLifeBase,
         0.05f, 2.0f, false);
    Bind("particle_surface_contact", "contactLifeSpread", "足元粒子の寿命ばらつき", "秒",
         particleEmission_.contactLifeSpread, 0.0f, 2.0f, false);
    Bind("particle_surface_contact", "contactChipRise", "足元の欠片の基本浮上速度", "m/s",
         particleEmission_.contactChipRise, 0.0f, 3.0f, false);
    Bind("particle_surface_contact", "contactChipRiseSpread", "足元の欠片の浮上速度ばらつき", "m/s",
         particleEmission_.contactChipRiseSpread, 0.0f, 3.0f, false);
    Bind("particle_stone_debris", "turnDustThreshold", "回転の煙が増える強さ", "倍率",
         particleEmission_.turnDustThreshold, 0.5f, 1.5f, false);
    Bind("particle_stone_debris", "turnDustSpread", "回転の煙の発生ばらつき", "m", particleEmission_.turnDustSpread,
         0.0f, 1.0f, false);
    Bind("particle_stone_debris", "turnDustHeight", "回転の煙の発生高さ", "m", particleEmission_.turnDustHeight, 0.0f,
         1.0f, false);
    Bind("particle_stone_debris", "turnDustSize", "回転の煙の基本サイズ", "m", particleEmission_.turnDustSize, 0.05f,
         1.0f, false);
    Bind("particle_stone_debris", "turnDustSizeSpread", "回転の煙のサイズばらつき", "m",
         particleEmission_.turnDustSizeSpread, 0.0f, 1.0f, false);
    Bind("particle_stone_debris", "turnDustStretch", "回転の煙の横倍率", "倍率", particleEmission_.turnDustStretch,
         0.2f, 3.0f, false);
    Bind("particle_stone_debris", "turnDustFollow", "回転の煙への移動速度の影響", "倍率",
         particleEmission_.turnDustFollow, 0.0f, 2.0f, false);
    Bind("particle_stone_debris", "turnDustRise", "回転の煙の基本浮上速度", "m/s", particleEmission_.turnDustRise, 0.0f,
         3.0f, false);
    Bind("particle_stone_debris", "turnDustRiseSpread", "回転の煙の浮上速度ばらつき", "m/s",
         particleEmission_.turnDustRiseSpread, 0.0f, 3.0f, false);
    Bind("particle_stone_debris", "turnDustShade", "回転の煙の基本明るさ", "倍率", particleEmission_.turnDustShade,
         0.1f, 1.0f, false);
    Bind("particle_stone_debris", "turnDustShadeSpread", "回転の煙の明るさばらつき", "倍率",
         particleEmission_.turnDustShadeSpread, 0.0f, 1.0f, false);
    Bind("particle_stone_debris", "turnDustLife", "回転の煙の基本寿命", "秒", particleEmission_.turnDustLife, 0.1f,
         3.0f, false);
    Bind("particle_stone_debris", "turnDustLifeSpread", "回転の煙の寿命ばらつき", "秒",
         particleEmission_.turnDustLifeSpread, 0.0f, 3.0f, false);
    Bind("particle_stone_debris", "turnStoneThreshold", "回転の石片が増える強さ", "倍率",
         particleEmission_.turnStoneThreshold, 0.5f, 1.5f, false);
    Bind("particle_stone_debris", "turnStoneDrop", "石片の発生位置を下げる幅", "m", particleEmission_.turnStoneDrop,
         0.0f, 0.5f, false);
    Bind("particle_stone_debris", "turnStoneSize", "石片の基本サイズ", "m", particleEmission_.turnStoneSize, 0.01f,
         0.5f, false);
    Bind("particle_stone_debris", "turnStoneSizeSpread", "石片のサイズばらつき", "m",
         particleEmission_.turnStoneSizeSpread, 0.0f, 0.5f, false);
    Bind("particle_stone_debris", "turnStoneStretch", "石片の基本縦倍率", "倍率", particleEmission_.turnStoneStretch,
         0.1f, 2.0f, false);
    Bind("particle_stone_debris", "turnStoneStretchSpread", "石片の縦倍率ばらつき", "倍率",
         particleEmission_.turnStoneStretchSpread, 0.0f, 2.0f, false);
    Bind("particle_stone_debris", "turnStoneScatter", "石片の水平散乱速度", "m/s", particleEmission_.turnStoneScatter,
         0.0f, 3.0f, false);
    Bind("particle_stone_debris", "turnStoneFall", "石片の基本落下速度", "m/s", particleEmission_.turnStoneFall, 0.0f,
         3.0f, false);
    Bind("particle_stone_debris", "turnStoneFallSpread", "石片の落下速度ばらつき", "m/s",
         particleEmission_.turnStoneFallSpread, 0.0f, 3.0f, false);
    Bind("particle_stone_debris", "turnStoneLife", "石片の基本寿命", "秒", particleEmission_.turnStoneLife, 0.1f, 3.0f,
         false);
    Bind("particle_stone_debris", "turnStoneLifeSpread", "石片の寿命ばらつき", "秒",
         particleEmission_.turnStoneLifeSpread, 0.0f, 3.0f, false);
    Bind("particle_firework_burst", "fireworkScale", "花火の基本大きさ", "倍率", particleEmission_.fireworkScale, 0.1f,
         2.0f, false);
    Bind("particle_firework_burst", "fireworkScaleSpread", "花火の大きさのばらつき", "倍率",
         particleEmission_.fireworkScaleSpread, 0.0f, 2.0f, false);
    Bind("particle_firework_burst", "fireworkCount", "花火の基本粒数", "個", particleEmission_.fireworkCount, 16.0f,
         200.0f, true);
    Bind("particle_firework_burst", "fireworkCountSpread", "花火の粒数ばらつき", "個",
         particleEmission_.fireworkCountSpread, 0.0f, 100.0f, true);
    Bind("particle_firework_burst", "fireworkSparkSize", "花火の火花の初期サイズ", "m",
         particleEmission_.fireworkSparkSize, 0.01f, 0.5f, false);
    Bind("particle_firework_burst", "fireworkHorizontalSpread", "花火の横方向の広がり", "倍率",
         particleEmission_.fireworkHorizontalSpread, 0.1f, 3.0f, false);
    Bind("particle_firework_burst", "fireworkFlashSize", "花火の閃光の初期サイズ", "m",
         particleEmission_.fireworkFlashSize, 0.05f, 1.0f, false);
    Bind("particle_firework_burst", "fireworkFlashAlpha", "花火の閃光の不透明度", "0-1",
         particleEmission_.fireworkFlashAlpha, 0.0f, 1.0f, false);
    Bind("particle_firework_burst", "fireworkFlashLife", "花火の閃光の寿命", "秒", particleEmission_.fireworkFlashLife,
         0.05f, 2.0f, false);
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
    ObserveFile(path);
    if (!store_.Load(path)) {
        return false;
    }
    Sync();
    return true;
}
// 自分で保存した版も記録し、次の監視で同じファイルを読み直さない。
bool GameAdjustments::Save(const std::filesystem::path &path) {
    if (!store_.Save(path)) {
        return false;
    }
    ObserveFile(path);
    return true;
}

// 外部エディタの変更を検出する。未保存のUI編集と不正なファイルは現在値を壊さない。
bool GameAdjustments::ReloadIfChanged() {
    if (observedPath_.empty() || store_.IsDirty()) {
        return false;
    }
    std::error_code error;
    const auto write = std::filesystem::last_write_time(observedPath_, error);
    if (error) {
        return false;
    }
    const auto bytes = std::filesystem::file_size(observedPath_, error);
    if (error || (observedWrite_ == write && observedBytes_ == bytes)) {
        return false;
    }
    return Load(observedPath_);
}

// 読込に失敗した版も記録し、編集中の不正JSONで同じエラーを毎秒繰り返さない。
void GameAdjustments::ObserveFile(const std::filesystem::path &path) {
    observedPath_ = path;
    std::error_code error;
    const auto write = std::filesystem::last_write_time(path, error);
    observedWrite_ = error ? std::nullopt : std::optional{write};
    const auto bytes = std::filesystem::file_size(path, error);
    observedBytes_ = error ? std::nullopt : std::optional{bytes};
}
// UIからの入力もJSONと同じ許容範囲で検証する。
bool GameAdjustments::Set(size_t index, double value) {
    if (!store_.Set(index, std::round(value * kStoredDecimalPrecision) / kStoredDecimalPrecision)) {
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

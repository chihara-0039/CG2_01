#include "PlayerActionFlow.h"
namespace {
const IPlayerState &Idle();
const IPlayerState &Walk();
const IPlayerState &Run();
const IPlayerState &Jump();
const IPlayerState &Ladder();
const IPlayerState &LongJump();
const IPlayerState &Dash();
const IPlayerState &WallJump();
const IPlayerState &GroundPound();
// 接地状態で共通の、移動入力による遷移先を求める。
const IPlayerState &GroundChoice(const PlayerActionFacts &f) {
    if (!f.moving) {
        return Idle();
    }
    return f.running ? Run() : Walk();
}
class GroundState : public IPlayerState {
  public:
    // 地形センサーを優先し、接地中だけ歩行入力で状態を選ぶ。
    const IPlayerState &Next(const PlayerActionFacts &f) const override {
        if (f.ladder) {
            return Ladder();
        }
        if (f.jumpRequested || !f.grounded) {
            return Jump().Next(f);
        }
        return GroundChoice(f);
    }
};
class PlayerStateIdle final : public GroundState {
  public:
    void Move(IPlayerActionBody &body) const override { body.MoveGround(body.GroundInputScale(false), false); }
    const char *Name() const override { return "Idle"; }
    std::vector<std::string> MotionHints() const override { return {"walk", "run", "sprint"}; }
    bool HoldPose() const override { return true; }
    float AnimationSpeed() const override { return 0; }
};
class PlayerStateWalk final : public GroundState {
  public:
    void Move(IPlayerActionBody &body) const override { body.MoveGround(body.GroundInputScale(false), false); }
    const char *Name() const override { return "Walk"; }
    std::vector<std::string> MotionHints() const override { return {"walk"}; }
};
class PlayerStateRun final : public GroundState {
  public:
    void Move(IPlayerActionBody &body) const override { body.MoveGround(body.GroundInputScale(true), false); }
    const char *Name() const override { return "Run"; }
    std::vector<std::string> MotionHints() const override { return {"run", "sprint"}; }
    std::vector<std::string> FallbackHints() const override { return {"walk"}; }
    float AnimationSpeed() const override { return 1.4f; }
};
class PlayerStateJump : public IPlayerState {
  public:
    // 空中からは梯子の捕捉と着地だけで遷移し、移動入力だけでは接地状態へ戻さない。
    const IPlayerState &Next(const PlayerActionFacts &f) const override {
        if (f.ladder) {
            return Ladder();
        }
        if (f.grounded && !f.jumpRequested) {
            return GroundChoice(f);
        }
        if (f.poundRequested || f.pounding) {
            return GroundPound();
        }
        if (f.dashRequested || f.dashing) {
            return Dash();
        }
        if (f.wallKickRequested || f.wallKicking) {
            return WallJump();
        }
        return f.longJump ? LongJump() : Jump();
    }
    void Move(IPlayerActionBody &body) const override { body.MoveGround(body.GroundInputScale(body.ActionFacts().running), body.ActionFacts().jumpRequested); }
    const char *Name() const override { return "Jump"; }
    std::vector<std::string> MotionHints() const override { return {"jump", "air", "fall"}; }
    std::vector<std::string> FallbackHints() const override { return {"walk", "run", "sprint"}; }
    bool CanHoldAfter() const override { return false; }
};
// 大跳びは通常の空中制御を共有し、専用の姿勢と着地までの慣性を持つ。
class PlayerStateLongJump final : public PlayerStateJump {
  public:
    const char *Name() const override { return "LongJump"; }
    std::vector<std::string> MotionHints() const override { return {"longjump", "jump"}; }
};
// 一度の踏み切りにつき一回。終了・着地・梯子の捕捉で空中状態へ戻る。
class PlayerStateDash final : public PlayerStateJump {
  public:
    void Move(IPlayerActionBody &body) const override { body.MoveDash(); }
    const char *Name() const override { return "AirDash"; }
    std::vector<std::string> MotionHints() const override { return {"airdash", "jump"}; }
};
class PlayerStateLadder final : public IPlayerState {
  public:
    // 梯子から降りた時点の接地結果で、地上か空中の状態へ戻す。
    const IPlayerState &Next(const PlayerActionFacts &f) const override {
        if (f.ladder) {
            return *this;
        }
        if (!f.grounded) {
            return Jump();
        }
        return GroundChoice(f);
    }
    void Move(IPlayerActionBody &body) const override { body.MoveLadder(); }
    const char *Name() const override { return "Ladder"; }
    std::vector<std::string> MotionHints() const override { return {"ladder", "climb"}; }
    int FallbackMotion(int count) const override { return count >= 4 ? 3 : 0; }
    bool CanHoldAfter() const override { return false; }
};
// 壁から離れる勢いを保つ期間だけ専用の空中姿勢を使う。
class PlayerStateWallJump final : public PlayerStateJump {
  public:
    void Move(IPlayerActionBody &body) const override { body.MoveWallJump(); }
    const char *Name() const override { return "WallJump"; }
    std::vector<std::string> MotionHints() const override { return {"walljump", "jump"}; }
};
// 急降下は着地か梯子の捕捉まで継続し、ダッシュ入力で重力を打ち消さない。
class PlayerStateGroundPound final : public IPlayerState {
  public:
    // 地形センサーによる着地と梯子の捕捉だけで急降下を終了する。
    const IPlayerState &Next(const PlayerActionFacts &f) const override {
        if (f.ladder) {
            return Ladder();
        }
        return f.grounded ? GroundChoice(f) : *this;
    }
    void Move(IPlayerActionBody &body) const override { body.MoveGroundPound(); }
    const char *Name() const override { return "GroundPound"; }
    std::vector<std::string> MotionHints() const override { return {"groundpound", "fall"}; }
    bool CanHoldAfter() const override { return false; }
};
const IPlayerState &WallJump() {
    static const PlayerStateWallJump s;
    return s;
}
const IPlayerState &GroundPound() {
    static const PlayerStateGroundPound s;
    return s;
}
const IPlayerState &Idle() {
    static const PlayerStateIdle s;
    return s;
}
const IPlayerState &Walk() {
    static const PlayerStateWalk s;
    return s;
}
const IPlayerState &Run() {
    static const PlayerStateRun s;
    return s;
}
const IPlayerState &Jump() {
    static const PlayerStateJump s;
    return s;
}
const IPlayerState &LongJump() {
    static const PlayerStateLongJump s;
    return s;
}
const IPlayerState &Dash() {
    static const PlayerStateDash s;
    return s;
}
const IPlayerState &Ladder() {
    static const PlayerStateLadder s;
    return s;
}
}
const IPlayerState &PlayerActionFlow::Current() const {
    return state_ ? *state_ : Idle();
}
// 入力受付前と物理更新後の両方で状態自身に遷移を判断させる。
void PlayerActionFlow::Update(IPlayerActionBody &body) {
    state_ = &Current().Next(body.ActionFacts());
    state_->Move(body);
    state_ = &state_->Next(body.ActionFacts());
}
void PlayerActionFlow::Reset() {
    state_ = &Idle();
}

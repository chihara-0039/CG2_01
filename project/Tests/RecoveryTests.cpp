// GPUを使わない選択処理と、実際のSceneManagerのライフサイクルを検証する。
// ProbeSceneは描画・入力の代替であり、DirectXの実行確認ではない。
#include "StageSelection.h"
#include "SceneManager.h"
#include "SceneFactory.h"
#include "BaseScene.h"
#include "RecoveryTransitionMotion.h"
#include "StartIntroTimeline.h"
#include "StageFlyover.h"
#include "GameOverTimeline.h"
#include <cmath>
#include <cassert>
#include <iostream>
#include <vector>

class GameRuntime {
  public:
    std::vector<SceneType> entered;
    std::vector<SceneType> exited;
    int updates = 0;
    int draws = 0;
};

class ProbeScene final : public BaseScene {
  public:
    explicit ProbeScene(SceneType type) : type_(type) {}
    void Initialize(GameRuntime &game) override { game.entered.push_back(type_); }
    void Update(GameRuntime &game, const SceneUpdateContext &) override { ++game.updates; }
    void Draw(GameRuntime &game) override { ++game.draws; }
    void Finalize(GameRuntime &game) override { game.exited.push_back(type_); }

  private:
    SceneType type_;
};

std::unique_ptr<BaseScene> SceneFactory::CreateScene(SceneType type) const {
    return std::make_unique<ProbeScene>(type);
}

// 復帰と画面遷移の時刻・入力受付を検証する。
int main() {
    const StageFlyover::Pose destination{{4, 8, -12}, {.45f, 3.1f, 0}, .67f};
    const Engine::Vector3 stageCenter{16, 6, 16};
    for (float radius : {1.0f, 8.0f, 30.0f, 80.0f}) {
        const auto beginning = StageFlyover::Evaluate(0, stageCenter, radius, destination);
        const Engine::Vector3 direction{stageCenter.x - beginning.position.x, stageCenter.y - beginning.position.y,
                                        stageCenter.z - beginning.position.z};
        const float distance =
            std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
        // 巨大ステージは全体を無理に収めず、見せる範囲と距離に上限を設ける。
        assert(distance * std::sin(beginning.fov / 2) > (std::min)(radius, 22.0f));
        assert(distance <= 50.001f);
        const Engine::Vector3 forward{std::sin(beginning.rotation.y) * std::cos(beginning.rotation.x),
                                      -std::sin(beginning.rotation.x),
                                      std::cos(beginning.rotation.y) * std::cos(beginning.rotation.x)};
        assert((direction.x * forward.x + direction.y * forward.y + direction.z * forward.z) / distance > .999f);
        float previousAngle = std::atan2(stageCenter.x - beginning.position.x, stageCenter.z - beginning.position.z);
        float accumulatedAngle = 0;
        const float height = beginning.position.y;
        // 着地を始める前に360度を回り切り、周回中は半径と高さを保つ。
        for (int i = 1; i <= 480; ++i) {
            const auto pose =
                StageFlyover::Evaluate(StageFlyover::kOrbitDuration * i / 480, stageCenter, radius, destination);
            const float angle = std::atan2(stageCenter.x - pose.position.x, stageCenter.z - pose.position.z);
            accumulatedAngle += std::remainder(angle - previousAngle, 6.28318530718f);
            previousAngle = angle;
            assert(std::abs(pose.position.y - height) < .001f);
            const float dx = stageCenter.x - pose.position.x, dy = stageCenter.y - pose.position.y,
                        dz = stageCenter.z - pose.position.z;
            assert(std::abs(std::sqrt(dx * dx + dy * dy + dz * dz) - distance) < .002f);
        }
        assert(std::abs(accumulatedAngle - 6.28318530718f) < .001f);
        for (int i = 0; i <= 600; ++i) {
            const auto pose = StageFlyover::Evaluate(i * .01f, stageCenter, radius, destination);
            assert(std::isfinite(pose.position.x) && std::isfinite(pose.position.y) && std::isfinite(pose.position.z));
            assert(std::isfinite(pose.rotation.x) && std::isfinite(pose.rotation.y));
            assert(pose.fov >= .6f && pose.fov <= 1.10f);
        }
        const auto landing = StageFlyover::Evaluate(StageFlyover::kDuration, stageCenter, radius, destination);
        const auto approach = StageFlyover::Evaluate(StageFlyover::kDuration - .001f, stageCenter, radius, destination);
        assert(landing.position.x == destination.position.x && landing.position.y == destination.position.y &&
               landing.position.z == destination.position.z);
        assert(landing.rotation.y == destination.rotation.y && landing.fov == destination.fov);
        assert(std::abs(approach.position.x - landing.position.x) < .002f);
        assert(std::abs(approach.position.y - landing.position.y) < .002f);
        assert(std::abs(approach.position.z - landing.position.z) < .002f);
    }
    std::cout << "Stage flyover: four stage sizes, full 360-degree orbit, framing and exact landing passed\n";
    // 手前の主人公と奥の舞台が実際に同じ画角へ入るかを投影座標で確認する。
    const auto visible = [](const Engine::Vector3 &point, const StageFlyover::Pose &camera) {
        const Engine::Vector3 v{point.x - camera.position.x, point.y - camera.position.y, point.z - camera.position.z};
        const float sy = std::sin(camera.rotation.y), cy = std::cos(camera.rotation.y);
        const float sp = std::sin(camera.rotation.x), cp = std::cos(camera.rotation.x);
        const float depth = v.x * sy * cp - v.y * sp + v.z * cy * cp;
        const float x = v.x * cy - v.z * sy;
        const float y = v.x * sy * sp + v.y * cp + v.z * cy * sp;
        return depth > .01f && std::abs(x / depth) < std::tan(camera.fov / 2) * 1280 / 720 &&
               std::abs(y / depth) < std::tan(camera.fov / 2);
    };
    const Engine::Vector3 spawn{4, 1.5f, 0};
    for (const Engine::Vector3 center :
         {Engine::Vector3{4, 1, 0}, Engine::Vector3{16, 6, 16}, Engine::Vector3{-30, 12, -24}}) {
        for (float radius : {3.0f, 30.0f, 80.0f}) {
            for (float yaw : {0.0f, 1.6f, 3.1f}) {
                const StageFlyover::Pose end{{4 - std::sin(yaw) * 12, 9, -std::cos(yaw) * 12}, {.55f, yaw, 0}, .67f};
                float lastHeight = 1000;
                const auto first = StageArrival::Evaluate(0, center, radius, spawn, end);
                float lastAngle = std::atan2(first.playerPosition.x - center.x, first.playerPosition.z - center.z);
                float playerSweep = 0;
                for (int i = 0; i <= 640; ++i) {
                    const float time = i * .01f;
                    const auto frame = StageArrival::Evaluate(time, center, radius, spawn, end);
                    assert(std::isfinite(frame.camera.position.x) && std::isfinite(frame.camera.rotation.y));
                    assert(frame.playerPosition.y <= lastHeight + .001f && frame.playerPosition.y >= spawn.y);
                    lastHeight = frame.playerPosition.y;
                    assert(frame.cloudAlpha >= 0 && frame.cloudAlpha <= 1 && frame.letterbox >= 0 &&
                           frame.letterbox <= 1);
                    assert(frame.landed == (time >= StageArrival::kFlightDuration));
                    assert(frame.playerVisible == (time >= StageArrival::kCloudExitTime));
                    const Engine::Vector3 torso{frame.playerPosition.x, frame.playerPosition.y + .8f,
                                                frame.playerPosition.z};
                    const Engine::Vector3 offset{frame.camera.position.x - torso.x, frame.camera.position.y - torso.y,
                                                 frame.camera.position.z - torso.z};
                    const float clearance = std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
                    const float ex = end.position.x - spawn.x, ey = end.position.y - (spawn.y + .8f),
                                ez = end.position.z - spawn.z;
                    // 着地でカメラが反対側へ移っても、主人公を横切って接写にならない。
                    assert(clearance >= (std::min)(12.0f, std::sqrt(ex * ex + ey * ey + ez * ez)) - .002f);
                    if (!visible(torso, frame.camera)) {
                        std::cerr << "Out of frame: " << center.x << "," << center.y << "," << center.z
                                  << " radius=" << radius << " yaw=" << yaw << " t=" << time << "\n";
                    }
                    assert(visible(torso, frame.camera));
                    const Engine::Vector3 tracked{torso.x - frame.camera.position.x, torso.y - frame.camera.position.y,
                                                  torso.z - frame.camera.position.z};
                    const float camSy = std::sin(frame.camera.rotation.y), camCy = std::cos(frame.camera.rotation.y),
                                camSp = std::sin(frame.camera.rotation.x), camCp = std::cos(frame.camera.rotation.x);
                    const float trackedDepth =
                        tracked.x * camSy * camCp - tracked.y * camSp + tracked.z * camCy * camCp;
                    assert(std::abs((tracked.x * camCy - tracked.z * camSy) /
                                    (trackedDepth * std::tan(frame.camera.fov / 2) * (1280.0f / 720))) < .56f);
                    assert(std::abs((tracked.x * camSy * camSp + tracked.y * camCp + tracked.z * camCy * camSp) /
                                    (trackedDepth * std::tan(frame.camera.fov / 2))) < .56f);
                    if (time <= StageArrival::kOrbitDuration) {
                        const float angle =
                            std::atan2(frame.playerPosition.x - center.x, frame.playerPosition.z - center.z);
                        playerSweep += std::remainder(angle - lastAngle, 6.28318530718f);
                        lastAngle = angle;
                        assert(frame.playerPosition.y <= first.playerPosition.y + .001f &&
                               frame.playerPosition.y >= first.playerPosition.y - 4.001f);

                        assert(visible({frame.playerPosition.x, frame.playerPosition.y + .8f, frame.playerPosition.z},
                                       frame.camera));
                        assert(visible(center, frame.camera));
                        assert(clearance >= (std::min)(12.0f, std::sqrt(ex * ex + ey * ey + ez * ez)) - .002f);
                        // 高さ2ユニットの基準モデルで、画面高の25%以下を目安にする。
                        const float sy = std::sin(frame.camera.rotation.y), cy = std::cos(frame.camera.rotation.y);
                        const float sp = std::sin(frame.camera.rotation.x), cp = std::cos(frame.camera.rotation.x);
                        const float depth = -offset.x * sy * cp + offset.y * sp - offset.z * cy * cp;
                        assert(2.0f / (2 * depth * std::tan(frame.camera.fov / 2)) < .25f);
                    }
                }
                assert(std::abs(playerSweep - 6.28318530718f) < .002f);
                const auto landed = StageArrival::Evaluate(StageArrival::kFlightDuration, center, radius, spawn, end);
                const auto before =
                    StageArrival::Evaluate(StageArrival::kFlightDuration - .001f, center, radius, spawn, end);
                assert(landed.landed && !landed.finished && landed.cloudAlpha == 0);
                assert(landed.playerPosition.x == spawn.x && landed.playerPosition.y == spawn.y &&
                       landed.playerPosition.z == spawn.z);
                assert(landed.camera.position.x == end.position.x && landed.camera.fov == end.fov);
                assert(std::abs(before.camera.position.x - end.position.x) < .002f);
                assert(std::abs(before.camera.position.y - end.position.y) < .012f);
                assert(std::abs(before.camera.position.z - end.position.z) < .002f);
                assert(std::abs(std::remainder(before.camera.rotation.y - end.rotation.y, 6.28318530718f)) < .002f);
                assert(std::abs(before.camera.fov - end.fov) < .002f);
                assert(std::abs(before.playerPosition.y - spawn.y) < .012f);
                assert(StageArrival::Evaluate(StageArrival::kFlightDuration + StageArrival::kFadeDuration, center,
                                              radius, spawn, end)
                           .finished);
                const auto restart = StageArrival::Evaluate(-1, center, radius, spawn, end);
                assert(!restart.landed && restart.cloudAlpha == 1);
            }
        }
    }
    const auto seamBefore =
        StageArrival::Evaluate(StageArrival::kOrbitDuration - .001f, stageCenter, 30, spawn, destination);
    const auto seam = StageArrival::Evaluate(StageArrival::kOrbitDuration, stageCenter, 30, spawn, destination);
    const auto seamAfter =
        StageArrival::Evaluate(StageArrival::kOrbitDuration + .001f, stageCenter, 30, spawn, destination);
    assert(std::abs((seam.playerPosition.x - seamBefore.playerPosition.x) -
                    (seamAfter.playerPosition.x - seam.playerPosition.x)) < .001f);
    assert(std::abs((seam.playerPosition.z - seamBefore.playerPosition.z) -
                    (seamAfter.playerPosition.z - seam.playerPosition.z)) < .001f);
    assert(seamBefore.playerPosition.y > seam.playerPosition.y && seam.playerPosition.y > seamAfter.playerPosition.y);
    const auto impact =
        StageArrival::Evaluate(StageArrival::kFlightDuration - .05f, stageCenter, 30, spawn, destination);
    assert(impact.playerPosition.y - spawn.y > .3f); // Keep falling until actual contact, rather than hovering.
    std::cout << "Stage arrival: 27 layouts, distant stage tour, player framing, exact spawn and landing passed\n";
    // モデル本体が前傾・バンクし、着地では非ゼロの元姿勢にも正確に復帰する。
    const Engine::Vector3 originalRotation{.12f, 3.05f, -.08f};
    const auto flight = StageArrival::Evaluate(StageArrival::kOrbitDuration * .5f, stageCenter, 30, spawn, destination,
                                               originalRotation);
    assert(flight.playerRotation.x < -.8f && std::abs(flight.playerRotation.z) > .1f);
    const auto touchdown =
        StageArrival::Evaluate(StageArrival::kFlightDuration, stageCenter, 30, spawn, destination, originalRotation);
    assert(touchdown.playerRotation.x == originalRotation.x && touchdown.playerRotation.y == originalRotation.y &&
           touchdown.playerRotation.z == originalRotation.z);
    const auto approach = StageArrival::Evaluate(StageArrival::kFlightDuration - .001f, stageCenter, 30, spawn,
                                                 destination, originalRotation);
    assert(std::abs(approach.playerRotation.x - originalRotation.x) < .001f);
    assert(std::abs(std::remainder(approach.playerRotation.y - originalRotation.y, 6.28318530718f)) < .001f);
    assert(std::abs(approach.playerRotation.z - originalRotation.z) < .001f);
    for (float step : {1.0f / 30, 1.0f / 60, 1.0f / 144, .15f}) {
        auto previous = StageArrival::Evaluate(0, stageCenter, 30, spawn, destination, originalRotation);
        for (float time = step; time < StageArrival::kFlightDuration + StageArrival::kFadeDuration; time += step) {
            const auto pose = StageArrival::Evaluate(time, stageCenter, 30, spawn, destination, originalRotation);
            assert(std::isfinite(pose.playerRotation.y));
            assert(std::abs(std::remainder(pose.playerRotation.y - previous.playerRotation.y, 6.28318530718f)) < .5f);
            previous = pose;
        }
    }
    std::cout << "Flying model: body tilt, bank, continuous orientation and exact standing restoration passed\n";
    // 失敗演出中の入力を遮断し、選択後の二重決定・再試行・戻るを検証する。
    using FailureAction = GameOverTimeline::Action;
    for (float step : {1.0f / 30, 1.0f / 60, 1.0f / 144, .15f}) {
        GameOverTimeline::Flow flow;
        assert(!flow.Active());
        flow.Begin();
        float previousRadius = 800;
        for (int i = 0; i < 1000 && !flow.MenuReady(); ++i) {
            assert(flow.Confirm(false) == FailureAction::None);
            flow.MoveSelection();
            assert(flow.Selected() == 0);
            flow.Advance(step);
            const auto frame = GameOverTimeline::Evaluate(flow.Elapsed());
            assert(frame.radius <= previousRadius + .001f && frame.radius >= 0);
            assert(frame.menuAlpha >= 0 && frame.menuAlpha <= 1);
            if (flow.Elapsed() <= GameOverTimeline::kHitStop) {
                assert(frame.motion == 0 && frame.cameraBlend == 0);
            }
            previousRadius = frame.radius;
        }
        assert(flow.MenuReady());
        assert(GameOverTimeline::Evaluate(flow.Elapsed()).radius == 0);
        assert(flow.Confirm(false) == FailureAction::Retry);
        assert(flow.Revealing() && flow.Active());
        assert(flow.Confirm(false) == FailureAction::None && flow.Confirm(true) == FailureAction::None);
        flow.MoveSelection();
        assert(flow.Selected() == 0);
        assert(GameOverTimeline::RetryRadius(0) == 0);
        flow.Advance(GameOverTimeline::kRevealTime - .001f);
        assert(flow.Active());
        flow.Advance(.002f);
        assert(!flow.Active());
        assert(GameOverTimeline::RetryRadius(GameOverTimeline::kRevealTime) == 800);
        flow.Begin();
        flow.Advance(GameOverTimeline::kMenuTime + .1f);
        flow.MoveSelection();
        assert(flow.Selected() == 1 && flow.Confirm(false) == FailureAction::StageSelect);
        assert(flow.Leaving() && flow.Confirm(false) == FailureAction::None);
        flow.Begin();
        assert(flow.Selected() == 0 && flow.Elapsed() == 0);
        assert(flow.Confirm(true) == FailureAction::None);
        flow.Advance(-1);
        assert(flow.Elapsed() == 0);
        flow.Advance(GameOverTimeline::kMenuTime + .1f);
        assert(flow.Confirm(true) == FailureAction::StageSelect);
        flow.Cancel();
        assert(!flow.Active());
    }
    // 文字が順番に現れ、表示完了後にだけ操作できる。姿勢・視点の連続性も確認する。
    for (int letter = 0; letter < 8; ++letter) {
        const auto hidden = GameOverTimeline::EvaluateLetter(2.0f, letter);
        const auto settled = GameOverTimeline::EvaluateLetter(GameOverTimeline::kMenuTime, letter);
        assert(hidden.alpha == 0 && settled.alpha == 1 && settled.scale == 1 && settled.rotation == 0);
    }
    assert(GameOverTimeline::Evaluate(0).flash == 0);
    assert(GameOverTimeline::EvaluateLetter(2.35f, 0).alpha > GameOverTimeline::EvaluateLetter(2.35f, 7).alpha);
    for (bool fall : {false, true}) {
        const Engine::Vector3 initial{5, 2, 4}, body{0, 3.1f, 0}, cam{9, 8, -9}, aim{.4f, 3.1f, 0};
        const auto frozen =
            GameOverTimeline::EvaluatePose(GameOverTimeline::kHitStop, fall, initial, body, cam, aim, .8f);
        if (fall) {
            assert(frozen.position.y < initial.y && frozen.cameraPosition.x != cam.x);
        } else {
            assert(frozen.position.y == initial.y && frozen.cameraPosition.x == cam.x && frozen.fov == .8f);
        }
        assert(frozen.scale == 1);
        auto previous = frozen;
        for (int i = 19; i <= 320; ++i) {
            const auto pose =
                GameOverTimeline::EvaluatePose(static_cast<float>(i) * .01f, fall, initial, body, cam, aim, .8f);
            assert(std::isfinite(pose.cameraRotation.y) && std::isfinite(pose.position.y));
            assert(std::abs(pose.rotation.z - body.z) < .5f);
            if (fall) {
                assert(pose.position.y <= previous.position.y);
                assert(pose.rotation.x == body.x && pose.rotation.z == body.z);
            }
            assert(std::abs(pose.cameraPosition.x - previous.cameraPosition.x) < .5f);
            assert(std::abs(pose.cameraPosition.y - previous.cameraPosition.y) < .5f);
            assert(pose.fov >= .6f && pose.fov <= .8f);
            assert(pose.scale >= .25f && pose.scale <= 1 && pose.scale <= previous.scale);
            previous = pose;
        }
        if (fall) {
            assert(previous.position.y < initial.y - 6);
        } else {
            assert(std::abs(previous.position.y - (initial.y - 2)) < .001f);
        }
        assert(previous.scale == .25f);
        assert(GameOverTimeline::EvaluatePose(0, fall, initial, body, cam, aim, .8f).scale == 1);
    }
    // 演出へ渡した速度を最初のフレームから保ち、ヒットストップ区間でも落下を続ける。
    for (int fps : {30, 60, 144}) {
        for (float speed : {-6.0f, -24.0f, -42.0f}) {
            const Engine::Vector3 initial{5, -3, 4}, body{}, cam{9, 8, -9}, aim{.4f, 0, 0};
            float previousY = initial.y;
            for (int i = 1; i <= fps * 2; ++i) {
                const float time = static_cast<float>(i) / fps;
                const auto pose = GameOverTimeline::EvaluatePose(time, true, initial, body, cam, aim, .8f, speed);
                assert(pose.position.y < previousY);
                assert(std::abs(pose.position.y - (initial.y + speed * time - 27 * time * time)) < .001f);
                previousY = pose.position.y;
            }
            const float dt = 1.0f / fps;
            const auto first = GameOverTimeline::EvaluatePose(dt, true, initial, body, cam, aim, .8f, speed);
            const float measuredSpeed = (first.position.y - initial.y) / dt;
            assert(std::abs(measuredSpeed - (speed - 27 * dt)) < .01f);
        }
    }
    std::cout << "Game over: uninterrupted falling preserves entry velocity at 30/60/144 FPS\n";
    std::cout
        << "Game over: hit stop, full iris coverage, guarded input, retry/reveal, stage select and restart passed\n";
    const float cueTimes[] = {0, 1, 2, 3};
    for (int cue = 0; cue < 4; ++cue) {
        const auto frame = StartIntroTimeline::Evaluate(cueTimes[cue]);
        assert(frame.cue == cue);
        assert(frame.blocksInput == (cue < 3));
        assert(!frame.finished);
        if (cue > 0) {
            assert(cueTimes[cue] - cueTimes[cue - 1] == 1.0f);
            assert(StartIntroTimeline::Evaluate(cueTimes[cue] - .001f).cue == cue - 1);
        }
    }
    assert(StartIntroTimeline::Evaluate(-5).cue == 0);
    assert(StartIntroTimeline::Evaluate(StartIntroTimeline::kGoTime - .001f).blocksInput);
    assert(!StartIntroTimeline::Evaluate(StartIntroTimeline::kGoTime).blocksInput);
    const auto finalIntro = StartIntroTimeline::Evaluate(StartIntroTimeline::kDuration);
    assert(finalIntro.finished && finalIntro.alpha == 0 && finalIntro.letterbox == 0);
    assert(finalIntro.cameraBlend == 1);
    // 30/60/144fpsのサンプルでも切替は同じ実時間の拍で決まる。
    for (float step : {1.0f / 30, 1.0f / 60, 1.0f / 144, .15f}) {
        int previousCue = 0;
        for (float time = 0; time < StartIntroTimeline::kDuration; time += step) {
            const auto frame = StartIntroTimeline::Evaluate(time);
            if (frame.cue != previousCue) {
                assert(frame.cue == previousCue + 1);
                assert(time >= cueTimes[frame.cue]);
                assert(time < cueTimes[frame.cue] + step + .0001f);
                previousCue = frame.cue;
            }
        }
        assert(previousCue == 3);
    }
    for (int sample = 0; sample <= 500; ++sample) {
        const auto frame = StartIntroTimeline::Evaluate(sample * .01f);
        assert(frame.cue >= 0 && frame.cue <= 3);
        assert(frame.alpha >= 0 && frame.alpha <= 1);
        assert(frame.cameraBlend >= 0 && frame.cameraBlend <= 1);
        assert(frame.scale >= 1 && frame.scale < 1.6f);
    }
    std::cout << "Start intro: cue boundaries, input release, 501 timing samples passed\n";
    // 閉幕時の画面被覆と、黒画面の裏で装飾光が消えることを数値で確認する。
    for (SceneType target : {SceneType::Title, SceneType::StageSelect, SceneType::GamePlay, SceneType::GameClear}) {
        assert(RecoveryTransitionMotion::IsContestScene(target));
        float previousSize = 0.0f;
        for (int step = 0; step <= 100; ++step) {
            const auto frame = RecoveryTransitionMotion::Evaluate(step / 100.0f, false, target);
            assert(frame.size >= previousSize);
            assert(frame.accentAlpha >= 0.0f && frame.accentAlpha <= 1.0f);
            previousSize = frame.size;
        }
        const auto closed = RecoveryTransitionMotion::Evaluate(1.0f, false, target);
        const auto opening = RecoveryTransitionMotion::Evaluate(1.0f, true, target);
        assert(closed.rotation == opening.rotation);
        assert(closed.accentAlpha == 0.0f);
        for (float x : {-640.0f, 640.0f}) {
            for (float y : {-360.0f, 360.0f}) {
                const float localX = x * std::cos(closed.rotation) + y * std::sin(closed.rotation);
                const float localY = -x * std::sin(closed.rotation) + y * std::cos(closed.rotation);
                assert(std::abs(localX) < closed.size / 2 && std::abs(localY) < closed.size / 2);
            }
        }
        assert(RecoveryTransitionMotion::Evaluate(-1.0f, true, target).size == 0.0f);
        assert(RecoveryTransitionMotion::Evaluate(2.0f, false, target).size == closed.size);
    }
    assert(!RecoveryTransitionMotion::IsContestScene(SceneType::StageEditor));
    assert(!RecoveryTransitionMotion::IsContestScene(SceneType::GamePlayBlockPlace));
    std::cout << "Recovery wipe: four routes, coverage, continuity and 404 motion samples passed\n";
    using StageSelection::Direction;
    assert(StageSelection::Move(0, Direction::Up, 6) == 4);
    assert(StageSelection::Move(0, Direction::Down, 6) == 5);
    assert(StageSelection::Move(0, Direction::Left, 6) == 3);
    assert(StageSelection::Move(0, Direction::Right, 6) == 1);
    assert(StageSelection::Move(0, Direction::Up, 1) == 0);
    assert(StageSelection::Move(-1, Direction::Right, 6) == 1);
    assert(StageSelection::Move(6, Direction::Down, 6) == 2);
    assert(StageSelection::Move(0, Direction::Left, 8) == 7);
    assert(StageSelection::Move(7, Direction::Right, 8) == 0);
    int cases = 0;
    for (int count = 1; count <= 12; ++count) {
        for (int current = -2; current <= count + 2; ++current) {
            for (int direction = 0; direction < 4; ++direction) {
                const int next = StageSelection::Move(current, static_cast<Direction>(direction), count);
                assert(next >= 0 && next < count);
                ++cases;
            }
        }
    }
    // 六面すべてが到達可能であることも確認する。
    bool reached[6] = {true, false, false, false, false, false};
    for (int round = 0; round < 6; ++round) {
        for (int current = 0; current < 6; ++current) {
            if (!reached[current]) {
                continue;
            }
            for (int direction = 0; direction < 4; ++direction) {
                reached[StageSelection::Move(current, static_cast<Direction>(direction), 6)] = true;
            }
        }
    }
    for (bool value : reached) {
        assert(value);
    }
    // PR1のジオラマを含む7ステージが、順方向・逆方向どちらでも一巡できる。
    for (Direction direction : {Direction::Left, Direction::Right}) {
        bool monthlyReached[7]{};
        int index = 0;
        for (int i = 0; i < 7; ++i) {
            assert(!monthlyReached[index]);
            monthlyReached[index] = true;
            index = StageSelection::Move(index, direction, 7);
        }
        assert(index == 0);
        for (bool value : monthlyReached) {
            assert(value);
        }
    }
    assert(StageSelection::Move(5, Direction::Right, 0) == 0);

    const std::vector<SceneType> route = {SceneType::Title,      SceneType::StageSelect, SceneType::GamePlay,
                                          SceneType::GameClear,  SceneType::Title,       SceneType::StageSelect,
                                          SceneType::Title,      SceneType::StageSelect, SceneType::GamePlay,
                                          SceneType::StageSelect};
    GameRuntime game;
    SceneFactory factory;
    SceneManager *manager = SceneManager::GetInstance();
    manager->Initialize(&factory, route.front(), game);
    const Engine::Matrix4x4 light{};
    SceneUpdateContext context{light};
    for (size_t index = 0; index < route.size(); ++index) {
        manager->ChangeScene(route[index], game);
        assert(manager->GetCurrentSceneType() == route[index]);
        assert(game.entered.size() == index + 1); // 同じシーンは初期化し直さない
        manager->Update(game, context);
        manager->Draw(game);
    }
    manager->Finalize(game);
    assert(game.entered == route);
    assert(game.exited == route);
    assert(game.updates == static_cast<int>(route.size()));
    assert(game.draws == static_cast<int>(route.size()));
    manager->Finalize(game); // 二重終了でFinalizeを重ねない
    assert(game.exited == route);
    std::cout << "Stage selection: " << cases << " range cases; six faces reachable\n"
              << "SceneManager: " << route.size() << " scene entries/exits passed (probe scenes)\n";
}

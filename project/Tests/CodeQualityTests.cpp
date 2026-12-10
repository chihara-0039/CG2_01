#include "MotionSamplingReference.h"
#include "../Engine/Graphics/Particle/ParticleDrawOrder.h"
#include "../Game/Stage/StageParticleCollisionWorld.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <random>

namespace {
// 浮動小数点の丸め誤差だけを許容し、位置・回転・大きさを照合する。
void ExpectSamePose(const Engine::JointKeyframe &a, const Engine::JointKeyframe &b) {
    const auto same = [](const Engine::Vector3 &x, const Engine::Vector3 &y) {
        return std::abs(x.x - y.x) < 0.00001f && std::abs(x.y - y.y) < 0.00001f && std::abs(x.z - y.z) < 0.00001f;
    };
    assert(same(a.translation, b.translation));
    assert(same(a.scale, b.scale));
    assert(same(a.rotation, b.rotation));
    assert(a.isQuaternion == b.isQuaternion);
    if (a.isQuaternion) {
        assert(std::abs(a.rotationQuat.x - b.rotationQuat.x) < 0.00001f);
        assert(std::abs(a.rotationQuat.y - b.rotationQuat.y) < 0.00001f);
        assert(std::abs(a.rotationQuat.z - b.rotationQuat.z) < 0.00001f);
        assert(std::abs(a.rotationQuat.w - b.rotationQuat.w) < 0.00001f);
    }
}

// EulerとQuaternionの両方を、時刻順の入力として生成する。
Engine::JointAnimation MakeAnimation(size_t count, bool quaternion) {
    Engine::JointAnimation animation;
    for (size_t i = 0; i < count; ++i) {
        Engine::JointKeyframe key;
        key.time = static_cast<float>(i) / 30;
        key.translation = {std::sin(key.time), key.time * 0.1f, std::cos(key.time)};
        key.rotation = {key.time * 0.1f, key.time * 0.2f, key.time * 0.3f};
        key.rotationQuat = Engine::Math::MakeQuaternionFromEuler(key.rotation);
        key.isQuaternion = quaternion;
        key.scale = {1 + key.time * 0.01f, 1, 1};
        animation.keyframes.push_back(key);
    }
    return animation;
}

// 空トラック・端点・重複キー・逆再生を含め、旧補間と姿勢が一致することを確認する。
void VerifyMotionSampling() {
    const Engine::JointKeyframe rest;
    for (const size_t count : {size_t{0}, size_t{1}, size_t{2}, size_t{61}, size_t{301}}) {
        for (const bool quaternion : {false, true}) {
            auto animation = MakeAnimation(count, quaternion);
            for (int step = -100; step < 1500; ++step) {
                const float time = static_cast<float>(step) / 113;
                ExpectSamePose(Engine::MotionSampling::Sample(animation, rest, time),
                               ReferenceJointSample(animation, rest, time));
            }
            for (const auto &key : animation.keyframes) {
                ExpectSamePose(Engine::MotionSampling::Sample(animation, rest, key.time),
                               ReferenceJointSample(animation, rest, key.time));
            }
        }
    }
    auto duplicate = MakeAnimation(4, true);
    duplicate.keyframes[2].time = duplicate.keyframes[1].time;
    for (float time : {0.02f, duplicate.keyframes[1].time, 0.07f}) {
        ExpectSamePose(Engine::MotionSampling::Sample(duplicate, rest, time),
                       ReferenceJointSample(duplicate, rest, time));
    }
    assert(std::abs(Engine::MotionSampling::LoopTime(-0.2f, 1) - 0.8f) < 0.00001f);
    assert(Engine::MotionSampling::LoopTime(1, 1) == 0);
    assert(Engine::MotionSampling::LoopTime(std::numeric_limits<float>::infinity(), 1) == 0);
    ExpectSamePose(Engine::MotionSampling::Sample(duplicate, rest, std::numeric_limits<float>::quiet_NaN()), rest);
    Engine::MotionData missing;
    Engine::Joint joint;
    joint.restTranslation = {2, 3, 4};
    assert(Engine::MotionSampling::SampleJoint(missing, joint, 8, 0).translation.y == 3);
    std::cout << "PASS: binary-search sampling matches reference poses, endpoints, duplicate keys and reverse time\n";
}

// 旧来の全セル走査で、粒子が最初に触れるセル上面を求める。
std::optional<float> ReferenceImpact(const StageMap &stage, const Engine::Vector3 &position, float previousY) {
    const int x = static_cast<int>(std::floor(position.x + 0.5f));
    const int z = static_cast<int>(std::floor(position.z + 0.5f));
    for (int y = static_cast<int>(std::floor(previousY + 0.5f)); y >= std::floor(position.y + 0.5f); --y) {
        const auto *cell = stage.GetCell(x, y, z);
        if (cell && cell->type != BlockType::None) {
            return static_cast<float>(y) + 0.6f;
        }
    }
    return std::nullopt;
}

// 上空・マップ外・複数セル横断を含め、依存性を分離した衝突問い合わせを確認する。
void VerifyParticleCollision() {
    StageMap map;
    map.Initialize(16, 12, 16);
    std::mt19937 random(39);
    for (int i = 0; i < 500; ++i) {
        map.SetBlock(random() % 16, random() % 12, random() % 16, BlockType::Wall);
    }
    const StageParticleCollisionWorld world(map);
    for (int i = 0; i < 6000; ++i) {
        const Engine::Vector3 position = {static_cast<float>(random() % 240) / 10 - 4,
                                          static_cast<float>(random() % 240) / 10 - 6,
                                          static_cast<float>(random() % 240) / 10 - 4};
        const float previousY = position.y + static_cast<float>(random() % 80) / 10 - 1;
        assert(world.FindImpactHeight(position, previousY) == ReferenceImpact(map, position, previousY));
    }
    const Engine::IParticleCollisionWorld &interface = world;
    assert(interface.FindImpactHeight({1, -1.0e20f, 1}, 1.0e20f) == ReferenceImpact(map, {1, -10, 1}, 30));
    assert(!interface.FindImpactHeight({std::numeric_limits<float>::infinity(), 0, 0}, 2));
    std::cout << "PASS: particle collision adapter matches 6000 reference sweeps and bounds invalid inputs\n";
}

// 待機中の粒子を除き、同じ奥行きでは挿入順を保った旧描画順を取得する。
std::vector<const Engine::Particle *> ReferenceOrder(const std::vector<Engine::Particle> &particles,
                                                     const Engine::Matrix4x4 &view) {
    std::vector<const Engine::Particle *> order;
    order.reserve(particles.size());
    for (const auto &particle : particles) {
        if (particle.lifeTime >= 0) {
            order.push_back(&particle);
        }
    }
    std::stable_sort(order.begin(), order.end(), [&](const Engine::Particle *a, const Engine::Particle *b) {
        const auto depth = [&](const Engine::Particle *p) {
            const auto &v = p->transform.translate;
            return v.x * view.m[0][2] + v.y * view.m[1][2] + v.z * view.m[2][2] + view.m[3][2];
        };
        return depth(a) > depth(b);
    });
    return order;
}

// 旧安定ソートと同じ合成順になり、2フレーム目以降は作業領域を再利用することを確認する。
void VerifyDrawOrder() {
    std::vector<Engine::Particle> particles(4096);
    std::mt19937 random(39);
    for (auto &particle : particles) {
        particle.lifeTime = random() % 9 == 0 ? -0.2f : 1.0f;
        particle.transform.translate = {static_cast<float>(random() % 51), static_cast<float>(random() % 51),
                                        static_cast<float>(random() % 51)};
    }
    Engine::ParticleDrawOrder order;
    const Engine::Matrix4x4 view = Engine::Math::MakeRotateYMatrix(0.7f);
    order.Build(particles, view);
    const auto expected = ReferenceOrder(particles, view);
    assert(expected.size() == order.Entries().size());
    for (size_t i = 0; i < expected.size(); ++i) {
        assert(expected[i] == order.Entries()[i].particle);
    }
    const auto *storage = order.Entries().data();
    order.Build(particles, view);
    assert(storage == order.Entries().data());
    particles[0].lifeTime = 0;
    particles[0].transform.translate.z = std::numeric_limits<float>::quiet_NaN();
    order.Build(particles, Engine::Math::MakeIdentity4x4());
    assert(order.Entries().back().particle == &particles[0]);
    std::cout << "PASS: cached particle order matches reference stable ordering and reuses storage\n";
}

// 同じ粒子群の並べ替えだけを繰り返して測る。ゲーム全体のFPSとは分けて記録する。
std::pair<double, double> MeasureDrawOrder() {
    std::vector<Engine::Particle> particles(4096);
    std::mt19937 random(39);
    for (auto &particle : particles) {
        particle.lifeTime = 1;
        particle.transform.translate = {static_cast<float>(random() % 1000), static_cast<float>(random() % 1000),
                                        static_cast<float>(random() % 1000)};
    }
    const Engine::Matrix4x4 view = Engine::Math::MakeRotateYMatrix(0.7f);
    Engine::ParticleDrawOrder order;
    order.Build(particles, view);
    constexpr int kIterations = 300;
    volatile size_t count = 0;
    const auto before = std::chrono::steady_clock::now();
    for (int frame = 0; frame < kIterations; ++frame) {
        count = ReferenceOrder(particles, view).size();
    }
    const auto middle = std::chrono::steady_clock::now();
    for (int frame = 0; frame < kIterations; ++frame) {
        order.Build(particles, view);
        count = order.Entries().size();
    }
    const auto after = std::chrono::steady_clock::now();
    const double oldUs = std::chrono::duration<double, std::micro>(middle - before).count() / kIterations;
    const double newUs = std::chrono::duration<double, std::micro>(after - middle).count() / kIterations;
    std::cout << "MEASURE: particle sorting " << oldUs << " us -> " << newUs << " us (" << oldUs / newUs << "x)\n";
    (void)count;
    return {oldUs, newUs};
}
// 同じカメラのViewProjectionを粒子数だけ乗算していた処理を、キャッシュ版と比較する。
std::pair<double, double> MeasureTransforms() {
    std::vector<Engine::Matrix4x4> worlds(4096);
    std::vector<Engine::Matrix4x4> oldOutput(worlds.size()), newOutput(worlds.size());
    for (size_t i = 0; i < worlds.size(); ++i) {
        worlds[i] = Engine::Math::MakeTranslateMatrix({static_cast<float>(i), 2, 3});
    }
    const Engine::Matrix4x4 view = Engine::Math::MakeRotateYMatrix(0.7f);
    const Engine::Matrix4x4 projection = Engine::Math::MakePerspectiveFovMatrix(0.65f, 1.7f, 0.1f, 1000.0f);
    constexpr int kIterations = 300;
    const auto before = std::chrono::steady_clock::now();
    for (int frame = 0; frame < kIterations; ++frame) {
        for (size_t i = 0; i < worlds.size(); ++i) {
            oldOutput[i] = Engine::Math::Multiply(worlds[i], Engine::Math::Multiply(view, projection));
        }
    }
    const auto middle = std::chrono::steady_clock::now();
    for (int frame = 0; frame < kIterations; ++frame) {
        const Engine::Matrix4x4 viewProjection = Engine::Math::Multiply(view, projection);
        for (size_t i = 0; i < worlds.size(); ++i) {
            newOutput[i] = Engine::Math::Multiply(worlds[i], viewProjection);
        }
    }
    const auto after = std::chrono::steady_clock::now();
    for (size_t i = 0; i < worlds.size(); ++i) {
        for (int row = 0; row < 4; ++row) {
            for (int column = 0; column < 4; ++column) {
                assert(oldOutput[i].m[row][column] == newOutput[i].m[row][column]);
            }
        }
    }
    const double oldUs = std::chrono::duration<double, std::micro>(middle - before).count() / kIterations;
    const double newUs = std::chrono::duration<double, std::micro>(after - middle).count() / kIterations;
    std::cout << "MEASURE: particle transforms " << oldUs << " us -> " << newUs << " us (" << oldUs / newUs << "x)\n";
    return {oldUs, newUs};
}

}

// 整理で変えた補間・並べ替え・衝突の境界条件を検証し、CPU処理だけを計測する。
int main() {
    VerifyMotionSampling();
    VerifyParticleCollision();
    VerifyDrawOrder();
    const auto sorting = MeasureDrawOrder();
    const auto transforms = MeasureTransforms();
    std::filesystem::create_directories("generated/code-review");
    std::ofstream("generated/code-review/optimization.json")
        << "{\"particles\":4096,\"iterations\":300,\"oldSortMicroseconds\":" << sorting.first
        << ",\"newSortMicroseconds\":" << sorting.second << ",\"oldTransformMicroseconds\":" << transforms.first
        << ",\"newTransformMicroseconds\":" << transforms.second << "}";
    return 0;
}

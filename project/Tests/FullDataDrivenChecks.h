#pragma once
#include "../Game/Stage/CellVisualCatalog.h"
#include "../Game/Stage/SwitchColorCatalog.h"
#include "../Game/Scene/SceneEntryCatalog.h"
#include "../Game/Scene/RotationCourseCatalog.h"
#include "../Game/Scene/LevelDataLoader.h"
#include "../Engine/Graphics/3D/GltfScalarCatalog.h"
#include "../Engine/Graphics/Particle/LightningDirectionCatalog.h"
#include "../Engine/Graphics/Particle/ParticleRenderCatalog.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <set>
#include <fstream>

// 空セル・開始位置以外の全種類が、重複なく登録され、対応する更新先を持つか確認する。
inline void VerifyCellVisualDefinitions() {
    std::set<BlockType> types;
    for (const auto &definition : CellVisuals::kDefinitions) {
        assert(types.insert(definition.type).second && definition.scale > 0);
        assert(static_cast<size_t>(definition.model) < static_cast<size_t>(CellVisuals::ModelSource::Count));
        assert(static_cast<size_t>(definition.tint) < 5 && static_cast<size_t>(definition.track) < 9);
        assert(CellVisuals::Get(definition.type) == &definition);
    }
    for (int id = 0; id <= 26; ++id) {
        assert((CellVisuals::Get(static_cast<BlockType>(id)) != nullptr) == (id != 0 && id != 7));
    }
    assert(!CellVisuals::Get(static_cast<BlockType>(9999)));
    assert(CellVisuals::Get(BlockType::MovingFloor)->rotate);
    assert(CellVisuals::Get(BlockType::Goal)->track == CellVisuals::Track::Goal);
    assert(CellVisuals::Get(BlockType::Key)->alternate == CellVisuals::ModelSource::CollectibleKey);
    assert(CellVisuals::Get(BlockType::Key)->material == BlockType::None);
    assert(SwitchColors::Get(BlockType::OnBlock, false, false)->w == .3f);
    assert(SwitchColors::Get(BlockType::OffBlock, false, false)->w == 1.f);
    assert(SwitchColors::Get(BlockType::PBlock, true, false)->w == .4f);
    assert(!SwitchColors::Get(BlockType::Ground, true, true));
    std::cout << "PASS: all 25 cell visual recipes, update routes, key model variants and shared switch colors\n";
}

// コースの各リソースを実ファイルと照合し、選択順に依存しないカメラ設定も検証する。
inline void VerifyCourseAndEntryDefinitions() {
    std::set<std::string_view> keys;
    for (const auto &course : RotationCourses::kCatalog) {
        assert(keys.insert(course.key).second);
        assert(std::filesystem::exists(std::filesystem::path("project/Resources/Stages") / course.file));
        for (const auto file : {course.guide.objective, course.guide.keyboard, course.guide.gamepad}) {
            assert(std::filesystem::exists(std::filesystem::path("project") / file));
        }
    }
    assert(RotationCourses::Get("harbor").resultPage == 0 && RotationCourses::Get("citadel").resultPage == 7);
    assert(RotationCourses::Get("missing").resultPage == 4);
    assert(GameplayCameraPresets::ForCourse("stage_03 .txt", 99) == 5);
    assert(GameplayCameraPresets::ForCourse("rotationKingdom.txt", 0) == 8);
    assert(GameplayCameraPresets::ForCourse("missing.txt", 99) == 99);
    assert(SceneEntries::Get(SceneType::Title).resetTitle && SceneEntries::Get(SceneType::Title).resetGoal);
    assert(SceneEntries::Get(SceneType::GameClear).resetResult && !SceneEntries::Get(SceneType::GameClear).camera->fov);
    assert(SceneEntries::Get(SceneType::PostEffectShowcase).postEffect == 0);
    std::cout << "PASS: eight rotation-course resources, legacy camera selection and composable scene entry settings\n";
}

// 不正ID、境界値、非アラインのデータも含め、型・形状・向きの表の読み方を検証する。
inline void VerifyEngineDataRegistrations() {
    std::array<unsigned char, 9> bytes{};
    const uint32_t wide = 0x87654321u;
    const uint16_t narrow = 0xABCD;
    std::memcpy(bytes.data()+1, &wide, sizeof(wide));
    std::memcpy(bytes.data()+5, &narrow, sizeof(narrow));
    assert(Engine::GltfScalars::Get(5125)->read(bytes.data() + 1) == wide);
    assert(Engine::GltfScalars::Get(5123)->read(bytes.data() + 5) == narrow);
    assert(Engine::GltfScalars::Get(5121)->read(bytes.data() + 1) == 0x21);
    assert(!Engine::GltfScalars::Get(-1) && !Engine::GltfScalars::Get(5126));
    const float slash = .3f, custom = .8f;
    const auto &forward = Engine::LightningDirections::Get(1), &axis = Engine::LightningDirections::Get(2);
    assert(Engine::LightningDirections::Get(0).radial && Engine::LightningDirections::Get(-1).radial);
    assert(std::abs(Engine::LightningDirections::DirectedAngle(forward, slash, custom, 1) -
                    (slash + Engine::LightningDirections::kPi * .5f)) < .00001f);
    assert(std::abs(Engine::LightningDirections::DirectedAngle(axis, slash, custom, 1) -
                    (slash + Engine::LightningDirections::kPi * 1.5f)) < .00001f);
    assert(Engine::LightningDirections::DirectedAngle(Engine::LightningDirections::Get(3), slash, custom, 0) == custom);
    using Batch = Engine::ParticleRendering::Batch;
    assert(Engine::ParticleRendering::Get(Engine::Particle::Type::Accent, 0) == Batch::AlphaPlane);
    assert(Engine::ParticleRendering::Get(Engine::Particle::Type::Accent, 1) == Batch::Plane);
    assert(Engine::ParticleRendering::Get(Engine::Particle::Type::Cylinder, 0) == Batch::Cylinder);
    assert(Engine::ParticleRendering::Get(Engine::Particle::Type::Dust, 4) == Batch::AlphaPlane);
    assert(Engine::ParticleRendering::Get(static_cast<Engine::Particle::Type>(9999), 0) == Batch::Plane);
    assert(Engine::ParticleAppearance::ForSurface(Engine::ContactSurface::Snow).chip->interval == 3);
    assert(Engine::ParticleAppearance::ForSurface(Engine::ContactSurface::Wet).chip->stretch == 2.5f);
    assert(!Engine::ParticleAppearance::ForSurface(Engine::ContactSurface::Stone).chip);
    std::cout << "PASS: glTF unsigned-format readers, unaligned values, lightning direction and particle render batches\n";
}

// 登録表の導入で、旧.sceneの属性・別名・親子座標変換とJSON互換を変えない。
inline void VerifyScenePropertyRegistrations() {
    const std::filesystem::path folder = "generated/data-driven-full-review-20261210";
    std::filesystem::create_directories(folder);
    const auto file = folder / "property-test.scene";
    {
        std::ofstream stream(file);
        stream << "SCENE\nMESH\nN parent.obj\nT 1 2 3\nR 0 0 0\nS 1 1 1\n"
                  "C BOX\nCC 0 1 2\nCS 2 4 6\nD true\nSP Player\nEND\n"
                  "\tMESH\n\tT 4 5 6\n\tDISABLED false\n\tSPAWN Enemy\n\tEND\n";
    }
    LevelData data;
    assert(LevelDataLoader::Load(file.string(), data) && data.objects.size() == 1);
    const auto &parent = data.objects.front();
    assert(parent.name == "parent.obj" && parent.disabled && parent.spawnPoint.type == "Player");
    assert(parent.transform.translate.x == 1 && parent.transform.translate.y == 3 && parent.transform.translate.z == 2);
    assert(parent.collider.enabled && parent.collider.type == "BOX");
    assert(parent.collider.center.y == 2 && parent.collider.center.z == 1 && parent.collider.size.y == 6);
    assert(parent.children.size() == 1);
    const auto &child = parent.children.front();
    assert(!child.disabled && child.spawnPoint.enabled && child.spawnPoint.type == "Enemy");
    assert(child.transform.translate.x == 5 && child.transform.translate.y == 9 && child.transform.translate.z == 7);
    assert(LevelDataLoader::Load("project/Resources/Levels/sample_level.json", data) && !data.objects.empty());
    {
        std::ofstream stream(file);
        stream << "INVALID\n";
    }
    assert(!LevelDataLoader::Load(file.string(), data));
    assert(!LevelDataLoader::Load((folder / "missing.scene").string(), data));
    std::cout << "PASS: registered scene fields, aliases, collider/spawn metadata, parent transforms, JSON and invalid headers\n";
}

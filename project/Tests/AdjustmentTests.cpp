#include "../Game/Scene/GameAdjustments.h"
#include "../Game/Stage/IslandTurnMotion.h"
#include "json.hpp"
#include <cassert>
#include <chrono>
#include <stdexcept>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>

namespace {
using Json = nlohmann::json;
// 保存競合と失敗時の保持を、実際のファイル操作で検証する。
void Write(const std::filesystem::path &path, const Json &json) {
    std::ofstream stream(path);
    stream << json.dump(2);
    assert(stream.good());
}
Json Read(const std::filesystem::path &path) {
    std::ifstream stream(path);
    return Json::parse(stream);
}
// テスト用にキーを検索する。実行中のゲームは型付きスナップショットを使う。
size_t Find(const GameAdjustments &settings, const char *group, const char *key) {
    const auto &definitions = settings.Store().Definitions();
    for (size_t i = 0; i < definitions.size(); ++i) {
        if (definitions[i].group == group && definitions[i].key == key) {
            return i;
        }
    }
    throw std::runtime_error("Test adjustment not found");
}
}

// 調整値の入出力・不正入力・競合・実行時スナップショットを検証する。
int main(int argc, char **argv) {
    GameAdjustments settings;
    // 初回のJSON生成にも、ゲームと同じ登録表・保存実装を用いる。
    if (argc == 3 && std::string(argv[1]) == "--export") {
        const std::filesystem::path path = argv[2];
        if (std::filesystem::exists(path)) {
            std::cerr << "Export requires a new file\n";
            return 2;
        }
        settings.Load(path);
        if (!settings.Save(path)) {
            std::cerr << settings.Store().Status();
            return 3;
        }
        return 0;
    }
    const auto folder = std::filesystem::path("generated/external-adjustments-20261210/tests");
    std::filesystem::create_directories(folder);
    // 実行ごとに別名を使い、前回の出力や利用者の設定へ触れない。
    const auto path = folder / ("settings-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    assert(!settings.Load(path));
    const auto count = settings.Store().Definitions().size();
    assert(count >= 150 && settings.Player().jumpSpeed == .2f);
    assert(settings.Save(path));
    assert(!settings.Store().IsDirty());
    const auto defaults = Read(path);
    assert(defaults["_schema"]["player"]["coyoteFrames"]["integer"] == true);
    assert(settings.Load(path));
    std::set<std::pair<std::string, std::string>> keys;
    for (const auto &d : settings.Store().Definitions()) {
        assert(keys.emplace(d.group, d.key).second);
    }
    std::cout << "PASS: " << count << " unique parameters export/load, defaults, units and ranges\n";

    auto edited = defaults;
    edited["values"]["player"]["jumpSpeed"] = .27;
    edited["values"]["player"]["coyoteFrames"] = 9;
    edited["values"]["camera_controls"]["mouseSpeed"] = .006;
    edited["values"]["camera_stage_8"]["distance"] = 26;
    edited["values"]["island_rotation"]["baseDuration"] = 1.2;
    edited["values"]["footstep_snow"]["lift"] = 2.5;
    edited["values"]["firework_palette_0"]["primary_r"] = .7;
    edited["values"]["future_extension"] = {{"unknown", 123}};
    edited["authorNote"] = "keep this";
    Write(path, edited);
    assert(settings.Load(path));
    assert(settings.Player().jumpSpeed == .27f && settings.Player().coyoteFrames == 9);
    assert(settings.Camera().mouseSpeed == .006f && settings.CameraPresets().back().distance == 26);
    assert(settings.Particles().surfaces[2].lift == 2.5f && settings.Particles().fireworks[0].primary.x == .7f);
    IslandTurnMotion turn;
    turn.ApplyTuning(settings.Rotation());
    turn.Begin(false);
    assert(turn.TotalDuration() == 1.2f);
    turn.Advance(.4f);
    auto nextTurn = settings.Rotation();
    nextTurn.baseDuration = 2;
    turn.ApplyTuning(nextTurn);
    assert(turn.TotalDuration() == 1.2f); // 回転途中は時間を飛ばさない。
    turn.Begin(false);
    assert(turn.TotalDuration() == 2);
    assert(settings.Save(path));
    assert(Read(path)["authorNote"] == "keep this" && Read(path)["values"]["future_extension"]["unknown"] == 123);
    std::cout << "PASS: edited player/camera/rotation/particle snapshots and unknown fields preserved\n";

    // 不正な後半項目があっても、先に読んだジャンプ値だけ反映しない。
    for (const Json invalid : {Json("fast"), Json(true), Json(nullptr), Json(-3), Json(1e99)}) {
        auto broken = edited;
        broken["values"]["player"]["jumpSpeed"] = .4;
        broken["values"]["footstep_snow"]["lift"] = invalid;
        Write(path, broken);
        assert(!settings.Load(path) && settings.Player().jumpSpeed == .27f);
    }
    for (const auto invalid : {Json::array(), Json{{"version", 2}, {"values", Json::object()}},
                               Json{{"version", 1}, {"values", {{"player", 3}}}}}) {
        Write(path, invalid);
        assert(!settings.Load(path) && settings.Player().jumpSpeed == .27f);
    }
    {
        std::ofstream stream(path);
        stream << "{ broken json";
    }
    assert(!settings.Load(path));
    assert(!settings.Save(path)); // 壊れた原本を上書きしない。
    assert(settings.Player().jumpSpeed == .27f);
    std::cout << "PASS: malformed JSON, types, versions, ranges, groups and atomic rejection\n";

    Write(path, edited);
    assert(settings.Load(path));
    const auto jump = Find(settings, "player", "jumpSpeed");
    const auto coyote = Find(settings, "player", "coyoteFrames");
    assert(!settings.Set(jump, std::numeric_limits<double>::infinity()));
    assert(!settings.Set(jump, std::numeric_limits<double>::quiet_NaN()));
    assert(!settings.Set(coyote, 2.5));
    assert(!settings.Set(count, 1));
    assert(settings.Set(jump, .3));
    assert(settings.Store().IsDirty());
    edited["externalEdit"] = 456;
    Write(path, edited);
    assert(!settings.Save(path) && Read(path)["externalEdit"] == 456);
    assert(settings.Load(path) && !settings.Store().IsDirty());
    // 後から追加されたキーがない古い設定は、欠けた項目だけ初期値へ戻す。
    edited["values"]["player"].erase("jumpSpeed");
    Write(path, edited);
    assert(settings.Load(path) && settings.Player().jumpSpeed == .2f);
    assert(settings.Player().coyoteFrames == 9);
    settings.Reset();
    assert(settings.Player().coyoteFrames == 6 && settings.Store().IsDirty());
    assert(Read(path)["values"]["player"]["coyoteFrames"] == 9);
    assert(settings.Save(path) && settings.Load(path));
    std::cout << "PASS: invalid UI values, external edit conflicts, partial files, reset and roundtrip\n";

    // 外部保存の自動反映、未保存のUI編集の保護、不正ファイルからの復帰を確認する。
    auto reloaded = Read(path);
    reloaded["values"]["editor_camera"]["mouseOrbit"] = .012;
    reloaded["values"]["stage_cells"]["crumbleSeconds"] = .4;
    reloaded["values"]["particle_motion"]["debrisGravity"] = 6;
    reloaded["values"]["particle_landing_dust"]["landingCount"] = 18;
    Write(path, reloaded);
    assert(settings.ReloadIfChanged());
    assert(settings.EditorCamera().mouseOrbit == .012f && settings.StageCells().crumbleSeconds == .4f);
    assert(settings.ParticleMotion().debrisGravity == 6 && settings.ParticleEmission().landingCount == 18);
    assert(!settings.ReloadIfChanged());
    assert(settings.Set(jump, .31));
    reloaded["values"]["player"]["jumpSpeed"] = .29;
    Write(path, reloaded);
    assert(!settings.ReloadIfChanged() && settings.Player().jumpSpeed == .31f);
    assert(settings.Load(path) && settings.Player().jumpSpeed == .29f);
    {
        std::ofstream broken(path);
        broken << "{ invalid";
    }
    assert(!settings.ReloadIfChanged() && settings.Player().jumpSpeed == .29f);
    reloaded["values"]["player"]["jumpSpeed"] = .28;
    Write(path, reloaded);
    assert(settings.ReloadIfChanged() && settings.Player().jumpSpeed == .28f);
    assert(!settings.Set(Find(settings, "particle_landing_dust", "landingCount"), 2.5));
    assert(!settings.Set(Find(settings, "particle_motion", "dustDrag"), 0));
    std::cout << "PASS: hot reload, unsaved edit protection, malformed file recovery and engine tuning\n";

    // 配布する実ファイルも、定義数の一致と従来値の維持を確認する。
    assert(settings.Load("project/Resources/Settings/gameplay_tuning.json"));
    size_t shipped = 0;
    const auto shippedData = Read("project/Resources/Settings/gameplay_tuning.json");
    for (const auto &group : shippedData["values"]) {
        shipped += group.size();
    }
    assert(shipped == count && settings.Player().dashSpeed == .24f);
    std::cout << "PASS: shipped gameplay_tuning.json matches all registered parameters\n";
    return 0;
}

#include "AdjustmentStore.h"
#include "json.hpp"
#include <cmath>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace Engine {
namespace {
using Json = nlohmann::json;
// 無限大・小数フレーム・範囲外の値を、UIとファイル読込で同じ基準で拒否する。
bool Valid(const AdjustmentStore::Definition &d, double value) {
    return std::isfinite(value) && value >= d.minimum && value <= d.maximum &&
           (!d.integer || std::floor(value) == value);
}
// サイズ制限付きで読み込み、読込失敗を空の設定として扱わない。
std::string Read(const std::filesystem::path &path) {
    if (std::filesystem::file_size(path) > 2 * 1024 * 1024) {
        throw std::runtime_error("Settings file exceeds 2 MiB");
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Cannot open settings file");
    }
    std::string text{std::istreambuf_iterator<char>(file), {}};
    if (file.bad()) {
        throw std::runtime_error("Cannot read settings file");
    }
    return text;
}
}

// 重複キーや不正な定義は開発中に検出し、曖昧な登録を許可しない。
size_t AdjustmentStore::Add(Definition definition) {
    if (definition.group.empty() || definition.key.empty() || !Valid(definition, definition.initial)) {
        throw std::invalid_argument("Invalid adjustment definition");
    }
    for (const auto &existing : definitions_) {
        if (existing.group == definition.group && existing.key == definition.key) {
            throw std::invalid_argument("Duplicate adjustment key");
        }
    }
    values_.push_back(definition.initial);
    definitions_.push_back(std::move(definition));
    return definitions_.size() - 1;
}

// 値が変わった時だけ未保存扱いにし、失敗時は現在の値を維持する。
bool AdjustmentStore::Set(size_t index, double value) {
    if (index >= values_.size() || !Valid(definitions_[index], value)) {
        status_ = "Rejected: value is outside its permitted range";
        return false;
    }
    dirty_ = dirty_ || values_[index] != value;
    values_[index] = value;
    status_ = "Applied; save to keep these values";
    return true;
}

// 初期値へ戻す操作も、保存ボタンを押すまでファイルへ書き込まない。
void AdjustmentStore::Reset() {
    for (size_t i = 0; i < values_.size(); ++i) {
        Set(i, definitions_[i].initial);
    }
}

// 全項目を候補へ読み込み、検証が完了してから一括反映する。
bool AdjustmentStore::Load(const std::filesystem::path &path) {
    try {
        if (!std::filesystem::exists(path)) {
            loadedPath_ = path;
            loadedText_.clear();
            loadedExists_ = false;
            status_ = "File missing; current values retained (defaults at startup)";
            return false;
        }
        const auto text = Read(path);
        const auto root = Json::parse(text);
        if (!root.is_object() || !root.contains("version") || !root["version"].is_number_integer() ||
            root["version"] != 1 || !root.contains("values") || !root["values"].is_object()) {
            throw std::runtime_error("Expected version 1 and a values object");
        }
        auto candidate = values_;
        for (size_t i = 0; i < definitions_.size(); ++i) {
            const auto &d = definitions_[i];
            candidate[i] = d.initial;
            if (!root["values"].contains(d.group)) {
                continue;
            }
            const auto &group = root["values"][d.group];
            if (!group.is_object()) {
                throw std::runtime_error("Expected a group object: " + d.group);
            }
            if (!group.contains(d.key)) {
                continue;
            }
            if (!group[d.key].is_number() || !Valid(d, group[d.key].get<double>())) {
                throw std::runtime_error("Invalid adjustment: " + d.group + "." + d.key);
            }
            candidate[i] = group[d.key].get<double>();
        }
        values_ = std::move(candidate);
        loadedPath_ = path;
        loadedText_ = text;
        loadedExists_ = true;
        dirty_ = false;
        status_ = "Loaded and applied";
        return true;
    } catch (const std::exception &e) {
        status_ = std::string("Load failed; current values retained: ") + e.what();
        return false;
    }
}

// 外部編集との衝突を検出し、一時ファイルの書込完了後に原本を置き換える。
bool AdjustmentStore::Save(const std::filesystem::path &path) {
    std::filesystem::path temporary;
    bool ownsTemporary = false;
    try {
        const bool exists = std::filesystem::exists(path);
        if (path != loadedPath_ || exists != loadedExists_ || (exists && Read(path) != loadedText_)) {
            throw std::runtime_error("File changed externally; reload before saving");
        }
        auto root = loadedExists_ ? Json::parse(loadedText_) : Json{{"version", 1}, {"values", Json::object()}};
        for (size_t i = 0; i < definitions_.size(); ++i) {
            const auto &d = definitions_[i];
            root["values"][d.group][d.key] = values_[i];
            root["_schema"][d.group][d.key] = {{"label", d.label}, {"unit", d.unit}, {"integer", d.integer},
                {"minimum", d.minimum}, {"maximum", d.maximum}, {"default", d.initial}};
        }
        const std::string text = root.dump(2) + "\n";
        if (!path.parent_path().empty()) {
            std::filesystem::create_directories(path.parent_path());
        }
        // 原本とは別名のファイルで、書込エラーによる原本破損を防ぐ。
        temporary = path;
        temporary += ".tmp." + std::to_string(std::random_device{}());
        if (std::filesystem::exists(temporary)) {
            throw std::runtime_error("Temporary settings file already exists");
        }
        std::ofstream file(temporary, std::ios::binary);
        if (!file) {
            throw std::runtime_error("Cannot create temporary settings file");
        }
        ownsTemporary = true;
        file << text;
        file.flush();
        if (!file) {
            throw std::runtime_error("Cannot write temporary settings file");
        }
        file.close();
        if (file.fail()) {
            throw std::runtime_error("Cannot close temporary settings file");
        }
        if (std::filesystem::exists(path) != exists || (exists && Read(path) != loadedText_)) {
            throw std::runtime_error("File changed during save; reload before saving");
        }
#ifdef _WIN32
        const bool replaced = exists ? ReplaceFileW(path.c_str(), temporary.c_str(), nullptr, 0, nullptr, nullptr)
                                     : MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH);
        if (!replaced) {
            throw std::runtime_error("Cannot replace settings file");
        }
#else
        std::filesystem::rename(temporary, path);
#endif
        loadedText_ = text;
        loadedExists_ = true;
        dirty_ = false;
        status_ = "Saved";
        return true;
    } catch (const std::exception &e) {
        if (ownsTemporary) {
            std::error_code error;
            std::filesystem::remove(temporary, error);
        }
        status_ = std::string("Save failed; original retained: ") + e.what();
        return false;
    }
}

} // namespace Engine

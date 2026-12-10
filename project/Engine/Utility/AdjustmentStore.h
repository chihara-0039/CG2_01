#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace Engine {
// 数値の意味・単位・許容範囲を登録し、外部JSONと共通エディタで共有する。
class AdjustmentStore {
  public:
    struct Definition {
        std::string group, key, label, unit;
        double initial, minimum, maximum;
        bool integer = false;
    };
    size_t Add(Definition definition);
    const std::vector<Definition> &Definitions() const { return definitions_; }
    double Value(size_t index) const { return values_.at(index); }
    bool Set(size_t index, double value);
    void Reset();
    bool Load(const std::filesystem::path &path);
    bool Save(const std::filesystem::path &path);
    const std::string &Status() const { return status_; }
    bool IsDirty() const { return dirty_; }

  private:
    std::vector<Definition> definitions_;
    std::vector<double> values_;
    std::filesystem::path loadedPath_;
    std::string loadedText_, status_;
    bool loadedExists_ = false, dirty_ = false;
};

} // namespace Engine

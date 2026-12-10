#pragma once
#include <array>

namespace TerrainMaterials {
// 既存のカスタムパーツ番号1〜7と衝突しない地形専用の範囲。
inline constexpr int kFirstVariant = 100;
struct Entry {
    const char *name;
    const char *file;
};
inline constexpr std::array<Entry, 8> kCatalog{{{"Moss Stone", "moss.obj"},
                                                {"Sandstone", "sandstone.obj"},
                                                {"Cobblestone", "cobble.obj"},
                                                {"Timber", "timber.obj"},
                                                {"Red Brick", "brick.obj"},
                                                {"Slate", "slate.obj"},
                                                {"Teal Tile", "teal.obj"},
                                                {"Marble", "marble.obj"}}};
// 未指定・旧形式のvariantは、既存の地形モデルへ戻す。
inline int Index(int variant) {
    const int index = variant - kFirstVariant;
    return index >= 0 && index < static_cast<int>(kCatalog.size()) ? index : -1;
}
}

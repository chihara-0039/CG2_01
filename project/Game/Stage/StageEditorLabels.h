#pragma once
#include "BlockCatalog.h"

namespace StageEditorLabels {
// エディタの名称と説明は、ブロック共通定義の同じ行から取り出す。
inline const char *Name(BlockType type) {
    return BlockCatalog::Get(type).name;
}
inline const char *Hint(BlockType type) {
    return BlockCatalog::Get(type).hint;
}
} // namespace StageEditorLabels

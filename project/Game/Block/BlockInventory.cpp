#include "BlockInventory.h"
#include <algorithm>
#include <numeric>

// カスタムIDを優先し、それ以外は通常パーツの登録表から在庫の位置を引く。
int BlockInventory::Slot(BlockType type, int customId) {
    if (customId >= 1 && customId <= InventoryBlocks::kCustomSlots) {
        return static_cast<int>(InventoryBlocks::kCatalog.size()) + customId - 1;
    }
    return InventoryBlocks::Index(type);
}

// 通常開始は全枠を空にする。旧ツール向けの99個開始とWall指定個数も維持する。
void BlockInventory::Initialize(int initialCount) {
    counts_.fill(initialCount == 0 ? 0 : 99);
    if (initialCount > 0) {
        counts_[InventoryBlocks::Index(BlockType::Wall)] = initialCount;
    }
}

// 種類を問わず、登録された1枠へ同じ手順で在庫を追加する。
void BlockInventory::AddBlock(BlockType type, int count, int customId) {
    const int slot = Slot(type, customId);
    if (count <= 0 || slot < 0) {
        return;
    }
    counts_[slot] += count;
}

// 従来のWall専用の呼び出しも、共通の在庫操作へ委譲する。
void BlockInventory::AddBlock(int count) {
    AddBlock(BlockType::Wall, count, 0);
}

// 不正な種類・個数と在庫不足は変更せず、成功した時だけ一度減算する。
bool BlockInventory::ConsumeBlock(BlockType type, int count, int customId) {
    const int slot = Slot(type, customId);
    if (count <= 0 || slot < 0 || counts_[slot] < count) {
        return false;
    }
    counts_[slot] -= count;
    return true;
}

bool BlockInventory::ConsumeBlock(int count) {
    return ConsumeBlock(BlockType::Wall, count, 0);
}

// 未登録の種類は0として扱い、内部配列は公開しない。
int BlockInventory::GetBlockCount(BlockType type, int customId) const {
    const int slot = Slot(type, customId);
    return slot >= 0 ? counts_[slot] : 0;
}

// 通常・カスタムを合わせた所持数を共通配列から集計する。
int BlockInventory::GetBlockCount() const {
    return std::accumulate(counts_.begin(), counts_.end(), 0);
}

bool BlockInventory::HasBlock(BlockType type, int customId) const {
    return GetBlockCount(type, customId) > 0;
}

// 合計値の計算ではなく、いずれかの枠に在庫があるかを調べる。
bool BlockInventory::HasBlock() const {
    return std::any_of(counts_.begin(), counts_.end(), [](int count) { return count > 0; });
}

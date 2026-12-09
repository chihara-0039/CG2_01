#pragma once
#include <cstdint>

// ステージ保存データで使うID。既存ファイルとの互換性のため並び順を維持する。
enum class BlockType : uint32_t {
    None = 0,
    Ground,
    Wall,
    Ladder,
    Star,
    BubblePickup,
    Goal,
    PlayerStart,
    Door,
    PSwitch,
    PBlock,
    CrumblingFloor,
    IceBlock,
    MovingFloor,
    Key,           // 拾える鍵
    KeyBlock,      // 鍵で開くブロック
    Spike,         // トゲ
    EnemyWalker,   // 敵（歩行）
    EnemyFlyer,    // 敵（飛行）
    EnemyChaser,   // 敵（追尾）
    PBlockAppears, // 押すと出現するPブロック
    Checkpoint,    // 中間地点
    TimedBlock,    // 時間差ブロック
    OnOffSwitch,   // ON/OFF切り替えスイッチ
    OnBlock,       // ONの時に実体化するブロック（赤）
    OffBlock,      // OFFの時に実体化するブロック（青）
    TransparentBlock
};

#pragma once
#include "StageMap.h"

namespace StageEditorLabels {
// 保存形式の種別名と、制作画面で読む日本語の名前を分ける。
inline const char *Name(BlockType type) {
    switch (type) {
    case BlockType::None:
        return "なし";
    case BlockType::Ground:
        return "地面";
    case BlockType::Wall:
        return "石・壁";
    case BlockType::Ladder:
        return "はしご";
    case BlockType::Star:
        return "飾りの星";
    case BlockType::Goal:
        return "ゴールの星";
    case BlockType::BubblePickup:
        return "シャボン玉";
    case BlockType::PlayerStart:
        return "スタート地点";
    case BlockType::Door:
        return "ワープ扉";
    case BlockType::PSwitch:
        return "Pスイッチ";
    case BlockType::PBlock:
        return "連動ブロック";
    case BlockType::PBlockAppears:
        return "出現ブロック";
    case BlockType::CrumblingFloor:
        return "崩れる足場";
    case BlockType::IceBlock:
        return "氷の足場";
    case BlockType::MovingFloor:
        return "動く足場";
    case BlockType::Key:
        return "鍵";
    case BlockType::KeyBlock:
        return "鍵で開く壁";
    case BlockType::Spike:
        return "トゲ";
    case BlockType::EnemyWalker:
        return "歩く敵";
    case BlockType::EnemyFlyer:
        return "飛ぶ敵";
    case BlockType::EnemyChaser:
        return "追いかける敵";
    case BlockType::Checkpoint:
        return "再挑戦地点";
    case BlockType::TimedBlock:
        return "時間差の足場";
    case BlockType::OnOffSwitch:
        return "切替スイッチ";
    case BlockType::OnBlock:
        return "ONの足場";
    case BlockType::OffBlock:
        return "OFFの足場";
    case BlockType::TransparentBlock:
        return "透明な壁";
    }
    return "ブロック";
}
// 初めて触れる人にも、選んだ物の使い道を一文で伝える。
inline const char *Hint(BlockType type) {
    switch (type) {
    case BlockType::Ground:
        return "足元になる地面です。素材も変更できます。";
    case BlockType::Wall:
        return "壁や高い足場を作れます。素材も変更できます。";
    case BlockType::PlayerStart:
        return "テストプレイを始める場所です。地面の上に置きます。";
    case BlockType::Goal:
        return "鍵を集めたプレイヤーが触れるとクリアします。";
    case BlockType::Key:
        return "ゴールを開ける鍵です。触れて回収する設定にできます。";
    case BlockType::BubblePickup:
        return "配置用の道具を入れます。中身は下で選べます。";
    case BlockType::Ladder:
        return "上下の道をつなぎます。Rで向きを変えられます。";
    case BlockType::MovingFloor:
        return "移動する足場です。下で移動先を設定します。";
    case BlockType::Door:
        return "同じ番号の扉とつながります。2つ置いて使います。";
    case BlockType::Checkpoint:
        return "落下した後、ここから再挑戦できます。";
    default:
        return "カーソルを動かして、EnterまたはSpaceで置きます。";
    }
}
}

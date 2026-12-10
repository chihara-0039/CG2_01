#pragma once
#include "../Game/Player/LadderTraversal.h"
#include <array>
#include <cassert>
#include <iostream>

// コピー禁止の大きなコールバックで、参照のまま判定・編集できることを確認する。
inline void VerifyBorrowedCallbacks() {
    struct Collision {
        std::array<float, 4> bounds{.45f, .55f, -1.f, 1.f};
        Collision() = default;
        Collision(const Collision &) = delete;
        // 経路の途中にある障害物を、保持した範囲から判定する。
        bool operator()(const Engine::Vector3 &position) const {
            return position.x >= bounds[0] && position.x <= bounds[1] && position.z >= bounds[2] &&
                   position.z <= bounds[3];
        }
    };
    const Collision collision;
    static_assert(sizeof(Collision) > 8);
    assert(!LadderTraversal::ClearPath({0, 0, 0}, {1, 0, 0}, collision));
    assert(LadderTraversal::ClearPath({0, 0, 2}, {1, 0, 2}, collision));

    struct CellEdit {
        std::array<int, 3> offset{1, 2, 3};
        CellEdit() = default;
        CellEdit(const CellEdit &) = delete;
        void operator()(MapCell &cell) const { cell.moveOffset = {offset[0], offset[1], offset[2]}; }
    };
    StageMap map;
    map.Initialize(4, 4, 4);
    assert(map.SetBlock(1, 1, 1, BlockType::MovingFloor));
    const CellEdit edit;
    static_assert(sizeof(CellEdit) > 8);
    assert(map.EditCell({1, 1, 1}, edit));
    const auto *cell = map.GetCell(1, 1, 1);
    assert(cell->moveOffset.x == 1 && cell->moveOffset.y == 2 && cell->moveOffset.z == 3);
    assert(!map.EditCell({-1, 1, 1}, edit));
    std::cout << "PASS: noncopyable collision/edit callbacks are borrowed; outputs still update\n";
}

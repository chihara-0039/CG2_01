#pragma once
#include "MyMath.h"
#include <string_view>

// 導入コースでは、現在地に合うアクションだけを既存の操作帯へ表示する。
namespace HarborActionGuide {
// 読み込んだコース名と足元の位置から、案内する区間を選ぶ。
inline int At(const std::string_view &course, const Engine::Vector3 &position) {
    if (course != "rotationHarbor.txt") {
        return -1;
    }
    if (position.x < 23.0f) {
        return 0;
    }
    if (position.x < 31.0f) {
        return 1;
    }
    if (position.x < 40.0f) {
        return 2;
    }
    if (position.y > 2.8f) {
        return 4;
    }
    return position.z < 9.0f ? 3 : 5;
}
} // namespace HarborActionGuide

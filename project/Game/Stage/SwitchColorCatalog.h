#pragma once
#include "BlockType.h"
#include "MyMath.h"
#include <array>
#include <optional>

namespace SwitchColors {
struct Definition {
    BlockType type;
    bool useCellSolid;
    std::array<Engine::Vector4, 2> colors; // OFF / ON または非実体 / 実体。
};
inline constexpr std::array<Definition, 5> kCatalog{{
    {BlockType::OnOffSwitch, false, {{{.2f, .2f, 1, 1}, {1, .2f, .2f, 1}}}},
    {BlockType::OnBlock, false, {{{1, .2f, .2f, .3f}, {1, .2f, .2f, 1}}}},
    {BlockType::OffBlock, false, {{{.2f, .2f, 1, 1}, {.2f, .2f, 1, .3f}}}},
    {BlockType::PBlock, true, {{{.3f, .3f, .8f, .4f}, {1, 1, 1, 1}}}},
    {BlockType::PBlockAppears, true, {{{.3f, .3f, .8f, .4f}, {1, 1, 1, 1}}}},
}};

// 初回生成とスイッチ切替後で、色の条件や透明度を重複させない。
constexpr std::optional<Engine::Vector4> Get(BlockType type, bool on, bool solid) {
    for (const auto &definition : kCatalog) {
        if (definition.type == type) {
            return definition.colors[definition.useCellSolid ? solid : on];
        }
    }
    return std::nullopt;
}
} // namespace SwitchColors

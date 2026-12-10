#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace Engine {
namespace GltfScalars {
// バッファのアラインメントに依存せず、登録された符号なし整数をuint32_tへ読む。
template<class Scalar>
// memcpyにより、1/2/4バイトの型が異なっても同じ読み込み手順を使う。
uint32_t Read(const unsigned char *bytes) {
    Scalar value{};
    std::memcpy(&value, bytes, sizeof(value));
    return value;
}
struct Definition {
    int component;
    size_t width;
    uint32_t (*read)(const unsigned char *);
};
// glTF 2.0のcomponentType。ローダー側でもtinygltfの定数との一致を検証する。
inline constexpr std::array<Definition, 3> kCatalog{{
    {5121, sizeof(uint8_t), &Read<uint8_t>},
    {5123, sizeof(uint16_t), &Read<uint16_t>},
    {5125, sizeof(uint32_t), &Read<uint32_t>},
}};
// 未対応の形式は呼出元で扱えるようnullptrを返す。
constexpr const Definition *Get(int component) {
    for (const auto &definition : kCatalog) {
        if (definition.component == component) {
            return &definition;
        }
    }
    return nullptr;
}
} // namespace GltfScalars

} // namespace Engine

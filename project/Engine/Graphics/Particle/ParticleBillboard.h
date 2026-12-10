#pragma once
#include "MyMath.h"
#include <cmath>

namespace Engine {
namespace ParticleBillboard {
// 拡縮・面内回転・ビルボードを直接合成し、粒子ごとの中間行列4回分を省く。
inline Matrix4x4 World(const Vector3 &scale, float angle, const Matrix4x4 &basis, const Vector3 &position) {
    const float c = std::cos(angle), s = std::sin(angle);
    Matrix4x4 result{};
    for (int axis = 0; axis < 3; ++axis) {
        result.m[0][axis] = scale.x * (c * basis.m[0][axis] + s * basis.m[1][axis]);
        result.m[1][axis] = scale.y * (-s * basis.m[0][axis] + c * basis.m[1][axis]);
        result.m[2][axis] = scale.z * basis.m[2][axis];
    }
    result.m[3][0] = position.x;
    result.m[3][1] = position.y;
    result.m[3][2] = position.z;
    result.m[3][3] = 1;
    return result;
}
inline Vector3 Cross(const Vector3 &a, const Vector3 &b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vector3 Unit(const Vector3 &v) {
    const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return length > .00001f ? Vector3{v.x / length, v.y / length, v.z / length} : Vector3{0, 1, 0};
}
// 雨筋の長軸はワールド速度へ固定し、短軸だけをカメラへ向ける。
inline Matrix4x4 AlongVelocity(const Vector3 &velocity, const Vector3 &position, const Vector3 &camera) {
    const auto up = Unit({-velocity.x, -velocity.y, -velocity.z});
    const Vector3 view{camera.x - position.x, camera.y - position.y, camera.z - position.z};
    auto side = Cross(up, view);
    if (side.x * side.x + side.y * side.y + side.z * side.z < .00001f) {
        // 真上・真下から見てもゼロ除算せず、落下軸に直交する幅を保つ。
        side = Cross(up, std::abs(up.x) < .9f ? Vector3{1, 0, 0} : Vector3{0, 0, 1});
    }
    side = Unit(side);
    const auto front = Cross(side, up);
    Matrix4x4 result{};
    result.m[0][0] = side.x; result.m[0][1] = side.y; result.m[0][2] = side.z;
    result.m[1][0] = up.x; result.m[1][1] = up.y; result.m[1][2] = up.z;
    result.m[2][0] = front.x; result.m[2][1] = front.y; result.m[2][2] = front.z;
    result.m[3][3] = 1;
    return result;
}
}

} // namespace Engine

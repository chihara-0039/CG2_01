#pragma once

#include "MyMath.h"

struct SceneUpdateContext {
    const Engine::Matrix4x4 &lightViewProjection;
    bool isGuiCaptured = false;
};

// SDKのマクロと、アプリ側の同名型が共存する公開ヘッダーの結合テスト。
#ifndef NOMINMAX
#define NOMINMAX
#endif
struct Vector3 {
    int applicationTag = 7;
};
class Camera {};
struct Material {};
class TextureManager {};
namespace Math {
inline constexpr int kApplicationTag = 9;
}
namespace ParticleAppearance {
inline constexpr int kApplicationTag = 11;
}
inline constexpr int kMaxPointLights = 123;
#include "Engine/Base/DirectXCommon.h"
#include "Engine/Base/Input.h"
#include "Engine/Base/Logger.h"
#include "Engine/Base/MouseLookPolicy.h"
#include "Engine/Base/StringUtility.h"
#include "Engine/Base/WinApp.h"
#include "Engine/Graphics/2D/Sprite.h"
#include "Engine/Graphics/2D/SpriteCommon.h"
#include "Engine/Graphics/2D/TextureManager.h"
#include "Engine/Graphics/3D/GltfLoader.h"
#include "Engine/Graphics/3D/GltfScalarCatalog.h"
#include "Engine/Graphics/3D/Model.h"
#include "Engine/Graphics/3D/ModelManager.h"
#include "Engine/Graphics/3D/MotionSampler.h"
#include "Engine/Graphics/3D/Object3d.h"
#include "Engine/Graphics/3D/Object3dCommon.h"
#include "Engine/Graphics/3D/ShadowMap.h"
#include "Engine/Graphics/3D/SkeletonAnimation.h"
#include "Engine/Graphics/3D/SkinnedModel.h"
#include "Engine/Graphics/3D/SkinnedObject.h"
#include "Engine/Graphics/3D/SkinnedObjectCommon.h"
#include "Engine/Graphics/3D/SrvManager.h"
#include "Engine/Graphics/GraphicsHelpers.h"
#include "Engine/Graphics/GraphicsLayouts.h"
#include "Engine/Graphics/Particle/AdventureParticlePath.h"
#include "Engine/Graphics/Particle/ContactSurface.h"
#include "Engine/Graphics/Particle/IParticleCollisionWorld.h"
#include "Engine/Graphics/Particle/LightningDirectionCatalog.h"
#include "Engine/Graphics/Particle/Particle.h"
#include "Engine/Graphics/Particle/ParticleAppearanceCatalog.h"
#include "Engine/Graphics/Particle/ParticleBillboard.h"
#include "Engine/Graphics/Particle/ParticleDrawOrder.h"
#include "Engine/Graphics/Particle/ParticleEmissionTuning.h"
#include "Engine/Graphics/Particle/ParticleManager.h"
#include "Engine/Graphics/Particle/ParticleMotion.h"
#include "Engine/Graphics/Particle/ParticleMotionTuning.h"
#include "Engine/Graphics/Particle/ParticleRenderCatalog.h"
#include "Engine/Graphics/PostEffectCatalog.h"
#include "Engine/Graphics/PostProcessRenderer.h"
#include "Engine/Math/MathConstants.h"
#include "Engine/Math/MyMath.h"
#include "Engine/Utility/AdjustmentStore.h"
#include "Engine/Utility/Camera.h"
#include "Engine/Utility/CameraControlFlow.h"
#include "Engine/Utility/CameraMatrixCache.h"
#include "Engine/Utility/CameraVisibility.h"
#include "Engine/Utility/D3DResourceLeakChecker.h"
#include "Engine/Utility/EditorCameraTuning.h"
#include "Engine/Utility/EventSignal.h"
#include "Engine/Utility/FrameRecorder.h"
#include "Engine/Utility/HResult.h"
#include "Engine/Utility/LifecycleTrace.h"
#include "Engine/Utility/LightCamera.h"
#include "Engine/Utility/RuntimeDiagnostics.h"
#include "Sound/Sound.h"

#include <cassert>
#include <iostream>
#include <type_traits>

// グローバル名とエンジン名の共存、GPU構造体のサイズ、明示的な数学呼出しを確認する。
int main() {
    static_assert(!std::is_same_v<::Vector3, Engine::Vector3>);
    static_assert(!std::is_same_v<::Camera, Engine::Camera>);
    static_assert(!std::is_same_v<::Material, Engine::Material>);
    static_assert(!std::is_same_v<::TextureManager, Engine::TextureManager>);
    static_assert(sizeof(Engine::Vector3) == 12 && sizeof(Engine::Matrix4x4) == 64);
    static_assert(sizeof(Engine::PointLightData) == 64);
    static_assert(::kMaxPointLights == 123 && Engine::kMaxPointLights == 8);
    assert(::Vector3{}.applicationTag == 7 && ::Math::kApplicationTag == 9);
    assert(::ParticleAppearance::kApplicationTag == 11);
    const auto interpolated = Engine::Math::Lerp(Engine::Vector3{0, 2, 4}, Engine::Vector3{2, 4, 6}, .5f);
    assert(interpolated.x == 1 && interpolated.y == 3 && interpolated.z == 5);
    Engine::CheckHResult(S_OK, "successful operation");
    Engine::CheckHResult(S_FALSE, "successful COM status");
    bool rejectedFailure = false;
    try {
        Engine::CheckHResult(E_FAIL, "failure probe");
    } catch (const std::runtime_error &error) {
        const std::string message = error.what();
        rejectedFailure =
            message.find("failure probe") != std::string::npos && message.find("0x80004005") != std::string::npos;
    }
    if (!rejectedFailure) {
        std::cerr << "FAIL: failed HRESULT was not reported with its operation and code\n";
        return 1;
    }
    std::cout
        << "PASS: all 55 engine/audio headers coexist; GPU layouts, math and release-safe HRESULT checks preserved\n";
}

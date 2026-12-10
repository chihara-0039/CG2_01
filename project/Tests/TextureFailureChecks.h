#pragma once
#include "TextureManager.h"
#include "DirectXCommon.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string_view>

// GPU喪失を意図的に発生させ、NULL参照と終了時の待ち続けが起きないことを確認する。
inline bool VerifyTextureFailureProtection(Engine::TextureManager &textures, Engine::DirectXCommon &graphics) {
    const auto before = textures.GetTextureCount();
    const auto first = textures.LoadTexture("Resources/UI/adventure/pause-0.png");
    const auto alias = textures.LoadTexture("Resources\\UI\\adventure\\.\\pause-0.png");
    const bool cached = first != 0 && first == alias && textures.GetTextureCount() == before;
    bool allocationHandled = false, lossHandled = false, stopped = false;
    try {
        graphics.CheckGraphicsResult(E_OUTOFMEMORY, "Synthetic texture upload allocation", "fault injection");
    } catch (const std::exception &error) {
        allocationHandled = std::string_view(error.what()).find("8007000E") != std::string_view::npos;
    }
    Microsoft::WRL::ComPtr<ID3D12Device5> removable;
    const bool supported = SUCCEEDED(graphics.GetDevice()->QueryInterface(IID_PPV_ARGS(&removable)));
    if (supported) {
        removable->RemoveDevice();
        try {
            textures.LoadTexture("../generated/texture-fix-review/probe.png");
        } catch (const std::exception &error) {
            lossHandled = std::string_view(error.what()).find("Create texture resource") != std::string_view::npos;
        }
        try {
            graphics.PostDraw();
        } catch (const std::exception &error) {
            stopped = std::string_view(error.what()).find("Begin frame submission") != std::string_view::npos;
        }
    }
    const auto start = std::chrono::steady_clock::now();
    graphics.WaitForGpu();
    const auto waitMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const bool countUnchanged = textures.GetTextureCount() == before;
    const bool success = cached && allocationHandled && supported && lossHandled && stopped && countUnchanged && waitMs < 100;
    std::filesystem::create_directories("../generated/texture-fix-review");
    std::ofstream("../generated/texture-fix-review/failure-injection.json")
        << "{\"success\":" << success << ",\"cachedMenuAliases\":" << cached
        << ",\"simulatedAllocationErrorHandled\":" << allocationHandled << ",\"deviceRemovalSupported\":" << supported
        << ",\"actualRemovedDeviceTextureLoadHandled\":" << lossHandled << ",\"submissionStopped\":" << stopped
        << ",\"failedTextureNotRegistered\":" << countUnchanged << ",\"shutdownWaitMs\":" << waitMs << "}";
    return success;
}

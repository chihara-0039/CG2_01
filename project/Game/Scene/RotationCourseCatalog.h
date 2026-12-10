#pragma once
#include "MyMath.h"
#include <array>
#include <string_view>

namespace RotationCourses {
struct Guide {
    const char *objective;
    Engine::Vector2 size;
    const char *keyboard;
    const char *gamepad;
};
constexpr Guide LegacyGuide(const char *objective) {
    return {objective, {1000,110}, "Resources/UI/campaign/rotation-minimal.png", "Resources/UI/campaign/rotation-minimal.png"};
}
constexpr Guide CampaignGuide(const char *objective) {
    return {objective, {960,72}, "Resources/UI/campaign/rotation-play.png", "Resources/UI/campaign/rotation-play-pad.png"};
}
struct Definition {
    std::string_view key;
    const char *file;
    int resultPage;
    Guide guide;
};
inline constexpr std::array<Definition, 8> kCatalog{{
    {"trial", "rotationTrial.txt", 4, LegacyGuide("Resources/UI/campaign/rotation-trial.png")},
    {"harbor", "rotationHarbor.txt", 0, CampaignGuide("Resources/UI/campaign/objective-0.png")},
    {"kingdom", "rotationKingdom.txt", 1, CampaignGuide("Resources/UI/campaign/objective-1.png")},
    {"rain", "rainwaterSanctuary.txt", 2, LegacyGuide("Resources/UI/campaign/rotation-trial.png")},
    {"snow", "snowlightSummit.txt", 3, LegacyGuide("Resources/UI/campaign/rotation-trial.png")},
    {"bridge", "rotationBridge.txt", 5, LegacyGuide("Resources/UI/campaign/rotation-bridge.png")},
    {"relay", "rotationRelay.txt", 6, LegacyGuide("Resources/UI/campaign/rotation-relay.png")},
    {"citadel", "rotationCitadel.txt", 7, CampaignGuide("Resources/UI/campaign/objective-1.png")},
}};

// 起動引数はファイル・手帳・操作UIを含む同じコース定義へ解決する。
constexpr const Definition &Get(const std::string_view &key) {
    for (const auto &definition : kCatalog) {
        if (definition.key == key) {
            return definition;
        }
    }
    return kCatalog.front();
}
} // namespace RotationCourses

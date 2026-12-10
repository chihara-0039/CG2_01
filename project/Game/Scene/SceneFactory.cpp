#include "SceneFactory.h"

#include "BaseScene.h"
#include "GameRuntime.h"
#include "GameClearScene.h"
#include "TitleScene.h"

#include <cassert>
#include <array>

#include "StageSelectScene.h"
#include "DebugViewScene.h"
#include "StageEditorScene.h"
#include "GamePlayScene.h"
#include "GamePlayBlockPlaceScene.h"
#include "SkinningEditorScene.h"
#include "EffectPreviewScene.h"
#include "EffectShowcaseScene.h"
#include "PostEffectShowcaseScene.h"

namespace {
// 登録する型ごとの生成を、共通の関数シグネチャへ揃える。
template<class Scene>
// 所有権を基底クラスのunique_ptrとしてSceneManagerへ渡す。
std::unique_ptr<BaseScene> Create() {
    return std::make_unique<Scene>();
}
struct Registration {
    SceneType type;
    std::unique_ptr<BaseScene> (*create)();
};
constexpr std::array<Registration, 11> kScenes{{
    {SceneType::Title, &Create<TitleScene>},
    {SceneType::StageSelect, &Create<StageSelectScene>},
    {SceneType::GameClear, &Create<GameClearScene>},
    {SceneType::DebugView, &Create<DebugViewScene>},
    {SceneType::StageEditor, &Create<StageEditorScene>},
    {SceneType::GamePlay, &Create<GamePlayScene>},
    {SceneType::GamePlayBlockPlace, &Create<GamePlayBlockPlaceScene>},
    {SceneType::SkinningEditor, &Create<SkinningEditorScene>},
    {SceneType::EffectPreview, &Create<EffectPreviewScene>},
    {SceneType::EffectShowcase, &Create<EffectShowcaseScene>},
    {SceneType::PostEffectShowcase, &Create<PostEffectShowcaseScene>},
}};
}

// 種類に対応する生成関数を登録表から探す。不正な種類の扱いは従来どおり。
std::unique_ptr<BaseScene> SceneFactory::CreateScene(SceneType type) const {
    for (const auto &scene : kScenes) {
        if (scene.type == type) {
            return scene.create();
        }
    }
    assert(false && "Unknown SceneType.");
    return std::make_unique<DebugViewScene>();
}

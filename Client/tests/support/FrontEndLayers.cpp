#include "Core/PixelSize.h"
#include "support/FrontEndScenes.h"
#include "support/FrontEndScripts.h"
#include "support/GuiParity.h"

#include <format>
#include <functional>
#include <string_view>
#include <utility>
#include <vector>

// What the scenes' frames leave on a screen (front end Task 2): the bottom texts and the loading screens, and the
// frames of the login and the selection with windows open, drawn without a cursor so that the batch a frame ends with
// is the one the windows stage leaves, each flush apart.
namespace Client::Tests
{
namespace
{
// The loading screens' steps before the frame that is drawn.
RecordedCase DrawnLoading(std::string_view name, Core::PixelSize screen, FrontEndScreen kind, int progress,
                          SceneLayers& layers)
{
    FrontEndScene scene(kind, screen);
    scene.Start();
    for (int step = 0; step < progress; ++step)
        scene.StepOnly();
    scene.DrawOnly();
    layers.rands.push_back(std::format("{} {}x{} {}", name, screen.width, screen.height, scene.LastRands()));
    return scene.Layer(name);
}

// A scene of `screen` taken by `reach` to a state and drawn once more: the layer, the pieces of a frame that flushed
// and the rand() of that frame.
struct Stage
{
    std::string_view name;
    FrontEndScreen screen;
    std::function<void(FrontEndScene&)> reach;
    bool withTheTexts = true;
};

void AddTheStage(const Stage& stage, Core::PixelSize size, SceneLayers& layers)
{
    FrontEndScene scene(stage.screen, size);
    scene.WithoutTheCursor();
    if (!stage.withTheTexts)
        scene.Data().text.reset();
    stage.reach(scene);
    scene.Run("stage");
    layers.cases.push_back(scene.Layer(stage.name));
    if (stage.screen == FrontEndScreen::Login)
        layers.guiTexts.push_back(scene.GuiTexts(stage.name));
    std::vector<RecordedCase> pieces = scene.Pieces(stage.name);
    // The login's documents flush the batch around each window: its pieces are the documents', not recorded.
    if (pieces.size() > 1 && stage.screen != FrontEndScreen::Login)
    {
        for (RecordedCase& piece : pieces)
            layers.cases.push_back(std::move(piece));
    }
    layers.rands.push_back(std::format("{} {}x{} {}", stage.name, size.width, size.height, scene.LastRands()));
}

const std::vector<Stage>& TheStages()
{
    static const std::vector<Stage> stages{
        {"login-stage-texts", FrontEndScreen::Login, AtTheFirstFrame},
        {"login-stage-texts-without-text", FrontEndScreen::Login, AtTheFirstFrame, false},
        {"login-stage-list", FrontEndScreen::Login, AtTheList},
        {"login-stage-group", FrontEndScreen::Login, AtTheGroup},
        {"login-stage-full-server-notice", FrontEndScreen::Login, AtTheFullServerNotice},
        {"login-stage-account", FrontEndScreen::Login, AtTheTypedAccount},
        {"login-stage-rejection", FrontEndScreen::Login, AtTheRejection},
        {"login-stage-escape", FrontEndScreen::Login, AtTheLoginEscapeWindow},
        {"login-stage-credits", FrontEndScreen::Login, AtTheCredits},
        {"selection-stage-before-the-list", FrontEndScreen::Selection,
         [](FrontEndScene& scene)
         {
             scene.Servers().LogIn();
             scene.Start();
         }},
        {"selection-stage-notice-before-the-list", FrontEndScreen::Selection, AtTheNoticeBeforeTheList},
        {"selection-stage-list", FrontEndScreen::Selection, AtTheSelection},
        {"selection-stage-chosen", FrontEndScreen::Selection, AtAChosenCharacter},
        {"selection-stage-create", FrontEndScreen::Selection, AtTheCreateWindow},
        {"selection-stage-create-named", FrontEndScreen::Selection, AtTheNamedCreateWindow},
        {"selection-stage-deletion-notice", FrontEndScreen::Selection, AtTheDeletionNotice},
        {"selection-stage-escape", FrontEndScreen::Selection, AtTheSelectionEscapeWindow},
    };
    return stages;
}
} // namespace

SceneLayers DrawnSceneLayers(Core::PixelSize screen)
{
    SceneLayers layers;
    for (const bool withTheTexts : {true, false})
    {
        FrontEndScene scene(FrontEndScreen::Login, screen);
        if (!withTheTexts)
            scene.Data().text.reset();
        scene.Start();
        scene.Run("first");
        const std::string_view name = withTheTexts ? "login-first-frame" : "login-first-frame-without-text";
        layers.cases.push_back(scene.Layer(name));
        layers.guiTexts.push_back(scene.GuiTexts(name));
        layers.rands.push_back(std::format("{} {}x{} {}", name, screen.width, screen.height, scene.LastRands()));
    }
    for (const int progress : {0, 5, 10})
    {
        layers.cases.push_back(
            DrawnLoading(std::format("loading-{}", progress), screen, FrontEndScreen::Loading, progress, layers));
    }
    layers.cases.push_back(DrawnLoading("world-loading", screen, FrontEndScreen::WorldLoading, 0, layers));
    for (const Stage& stage : TheStages())
        AddTheStage(stage, screen, layers);
    return layers;
}
} // namespace Client::Tests

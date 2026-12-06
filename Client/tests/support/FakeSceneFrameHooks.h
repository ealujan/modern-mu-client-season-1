#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Kernel/SceneId.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/ISceneFrameHooks.h"

#include <functional>
#include <optional>
#include <string>
#include <utility>

// The tests' ISceneFrameHooks, in place of GameClient: each call runs its function if the test gave one, and otherwise
// does what the app does without a server or a screenshot: nothing, success, no order.
namespace Client::Tests
{
struct FakeSceneFrameHooks final : Scenes::ISceneFrameHooks
{
    using Done = Core::Expected<void, std::string>;

    FakeSceneFrameHooks() = default;
    explicit FakeSceneFrameHooks(std::function<Done()> poll) : pollNetwork(std::move(poll)) {}

    Done PollNetwork() override
    {
        return pollNetwork ? pollNetwork() : Done{};
    }
    std::optional<Kernel::SceneId> TakeSceneOrder() override
    {
        return takeSceneOrder ? takeSceneOrder() : std::nullopt;
    }
    void BeforeSceneFrame(Core::Duration now) override
    {
        if (beforeSceneFrame)
            beforeSceneFrame(now);
    }
    void AfterSceneFrame(Core::Duration now) override
    {
        if (afterSceneFrame)
            afterSceneFrame(now);
    }
    void BeforeSceneStep() override
    {
        if (beforeSceneStep)
            beforeSceneStep();
    }
    Done AfterSceneStep() override
    {
        return afterSceneStep ? afterSceneStep() : Done{};
    }
    Done BeforeSceneDraw() override
    {
        return beforeSceneDraw ? beforeSceneDraw() : Done{};
    }
    Done AfterSceneDraw(Render::Frame::SceneCanvas& canvas) override
    {
        return afterSceneDraw ? afterSceneDraw(canvas) : Done{};
    }

    std::function<Done()> pollNetwork;
    std::function<std::optional<Kernel::SceneId>()> takeSceneOrder;
    std::function<void(Core::Duration)> beforeSceneFrame;
    std::function<void(Core::Duration)> afterSceneFrame;
    std::function<void()> beforeSceneStep;
    std::function<Done()> afterSceneStep;
    std::function<Done()> beforeSceneDraw;
    std::function<Done(Render::Frame::SceneCanvas&)> afterSceneDraw;
};
} // namespace Client::Tests

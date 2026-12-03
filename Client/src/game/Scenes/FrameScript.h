#pragma once

#include "Core/Expected.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

// A scene's step or draw as a table of stages, in the original's order (06, "El paso del juego" and the draws'
// tables): the order lives in one place and a test reads it.
namespace Client::Scenes
{
// What a stage tells the script: go on, or end this table here without an error (the original's early return, like
// 0x636dbc without the world loaded).
enum class FrameFlow : std::uint8_t
{
    Next,
    EndHere,
};

using StageResult = Core::Expected<FrameFlow, std::string>;

template <class Frame> struct FrameStage
{
    std::string_view name;
    // The call in the original's frame, as the research's table cites it; 0 for what only MuRet does.
    std::uint32_t address = 0;
    StageResult (*run)(Frame&) = nullptr;
};

// Runs the stages in order until one ends the table or fails.
template <class Frame>
[[nodiscard]] Core::Expected<void, std::string> RunTheStages(std::span<const FrameStage<Frame>> stages, Frame& frame)
{
    for (const FrameStage<Frame>& stage : stages)
    {
        StageResult flow = stage.run(frame);
        if (!flow.HasValue())
            return Core::Unexpected(std::move(flow).Error());
        if (flow.Value() == FrameFlow::EndHere)
            return {};
    }
    return {};
}

namespace Detail
{
template <class Stage> struct SceneStage;

template <class Scene, class Frame> struct SceneStage<StageResult (Scene::*)(Frame&)>
{
    using FrameType = Frame;
};
} // namespace Detail

// A stage that is a member function of the scene the frame holds (`frame.scene`): for the scenes whose stages read
// their own private state.
template <auto Stage> StageResult OnTheScene(typename Detail::SceneStage<decltype(Stage)>::FrameType& frame)
{
    return (frame.scene.*Stage)(frame);
}

// A stage from a step that only fails: its success goes on to the next stage.
[[nodiscard]] inline StageResult Then(Core::Expected<void, std::string> stepped)
{
    if (!stepped.HasValue())
        return Core::Unexpected(std::move(stepped).Error());
    return FrameFlow::Next;
}
} // namespace Client::Scenes

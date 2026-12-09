#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Diagnostics/Profiler.h"
#include "Scenes/StageProfile.h"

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

namespace Detail
{
// The profile and the clock that time a frame's stages: its scene context's, if it has them (--stats).
template <class Frame> std::pair<StageProfile*, Core::IClock*> StageTimingOf(Frame& frame)
{
    if constexpr (requires { frame.context.stageProfile; })
    {
        return {frame.context.stageProfile, frame.context.clock};
    }
    else
    {
        return {nullptr, nullptr};
    }
}

// Adds a stage's time to the profile when it ends.
class StageTimer
{
public:
    StageTimer(std::pair<StageProfile*, Core::IClock*> timing, StageProfile::Stage stage)
        : m_profile(timing.second != nullptr ? timing.first : nullptr), m_clock(timing.second), m_stage(stage),
          m_start(m_profile != nullptr ? m_clock->Now() : Core::Duration{})
    {
    }
    StageTimer(const StageTimer&) = delete;
    StageTimer& operator=(const StageTimer&) = delete;
    StageTimer(StageTimer&&) = delete;
    StageTimer& operator=(StageTimer&&) = delete;
    ~StageTimer()
    {
        if (m_profile != nullptr)
        {
            m_profile->Add(m_stage, m_clock->Now() - m_start);
        }
    }

private:
    StageProfile* m_profile;
    Core::IClock* m_clock;
    StageProfile::Stage m_stage;
    Core::Duration m_start;
};
} // namespace Detail

// Runs the stages in order until one ends the table or fails.
template <class Frame>
[[nodiscard]] Core::Expected<void, std::string> RunTheStages(std::span<const FrameStage<Frame>> stages, Frame& frame)
{
    const std::pair<StageProfile*, Core::IClock*> timing = Detail::StageTimingOf(frame);
    for (const FrameStage<Frame>& stage : stages)
    {
        MU_PROFILE_ZONE_TEXT(stage.name);
        const Detail::StageTimer timer(timing, {.name = stage.name, .address = stage.address});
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

#pragma once

#include "test_game_t16_support.h"

#include "Camera/GameCamera.h"
#include "FrontEnd/SessionState.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/PacingMode.h"
#include "Kernel/StepTime.h"
#include "Models/Animation.h"
#include "Models/Cloth.h"
#include "Network/Packet.h"
#include "Pathfinding/Path.h"
#include "Pathfinding/PathCell.h"
#include "Session/ModuleStates.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

// One scripted run of the T16 world at one pace (ADR 0030): the steps at their instants, the original's drawn frames
// every 46.875 ms at 25 or one draw after each step at 60, and the packets with the instant of the step that sent them.
// A test runs one pace after the other, so only one world is in memory.
namespace Client::Tests::SixtyFps
{
using Instant = std::chrono::nanoseconds;

inline constexpr Instant OriginalStep = Kernel::LogicStep;
inline constexpr Instant OriginalDrawnFrame = Models::OriginalFrameTime;
// The instants both paces reach on a step: 5 original steps, 12 at 60.
inline constexpr Instant SharedInstant = std::chrono::milliseconds{200};

struct SentPacket
{
    Instant at;
    Network::Packet packet;
};

class PaceRun final : public T16::SceneTest
{
public:
    explicit PaceRun(Kernel::StepRate rate)
    {
        UsePace(rate);
    }

    // Logs in, enters the map at the cell and steps until the hero takes input; the run's time starts there.
    void Enter(std::uint8_t map, std::uint8_t x, std::uint8_t y)
    {
        ASSERT_NO_FATAL_FAILURE(SetUp());
        Teleport(map, x, y);
        ASSERT_EQ(m_online->session.State(), FrontEnd::SessionState::InWorld);
        OpenScene();
        m_clock.Advance(std::chrono::seconds{4});
        StartTheTime();
        for (int step = 0; step < WarpSteps && m_world->States().movement.warpCounter > 0; ++step)
        {
            ASSERT_NO_FATAL_FAILURE(RunOneStep());
        }
        ASSERT_LE(m_world->States().movement.warpCounter, 0);
        HideTheSiegePanel();
        m_packets.clear();
        StartTheTime();
    }

    // The pace from the current instant on, as the Options window's switch does.
    void UsePace(Kernel::StepRate rate)
    {
        m_rate = rate;
        m_pacing.mode = rate == Kernel::StepRate::Original ? Kernel::PacingMode::Original : Kernel::PacingMode::Smooth;
        m_pacing.time = Kernel::StepTime(rate);
        m_origin = m_now;
        m_steps = 0;
        m_draws = 0;
    }

    // The draws due before the next step, then the step.
    void RunOneStep()
    {
        const Instant at = m_origin + Instant{(m_steps + 1) * Instant{std::chrono::seconds{1}}.count() /
                                              static_cast<std::int64_t>(m_rate)};
        if (m_rate == Kernel::StepRate::Original)
        {
            for (Instant frame = m_origin + (m_draws + 1) * OriginalDrawnFrame; frame < at;
                 frame = m_origin + (m_draws + 1) * OriginalDrawnFrame)
            {
                ASSERT_NO_FATAL_FAILURE(DrawAt(frame));
                ++m_draws;
            }
        }
        SetTheClock(at);
        if (beforeEachStep)
            beforeEachStep();
        m_pacing.time.Advance();
        m_scene->Step(m_input);
        m_input.ConsumeEdges();
        ++m_steps;
        ASSERT_FALSE(m_scene->Failure().has_value()) << *m_scene->Failure();
        KeepThePackets();
        if (m_rate != Kernel::StepRate::Original)
        {
            ASSERT_NO_FATAL_FAILURE(DrawAt(at));
        }
    }

    // Steps until `done` holds after a step; the instant of that step, or nothing within `limit`.
    std::optional<Instant> RunUntil(const std::function<bool()>& done, Instant limit)
    {
        while (m_now < limit)
        {
            RunOneStep();
            if (::testing::Test::HasFatalFailure())
                return std::nullopt;
            if (done())
                return m_now;
        }
        return std::nullopt;
    }

    void RunFor(Instant duration)
    {
        const Instant end = m_now + duration;
        while (m_now + StepLength() <= end && !::testing::Test::HasFatalFailure())
            RunOneStep();
    }

    // The hero walks `cells` from the first, as a click's path (0x4eac00) leaves it.
    void Walk(std::span<const Pathfinding::PathCell> cells)
    {
        ASSERT_LE(cells.size(), Pathfinding::MaxPathCells);
        Pathfinding::Path path;
        path.count = static_cast<std::uint8_t>(cells.size());
        std::ranges::copy(cells, path.cells.begin());
        Hero().path = path;
        Hero().movementType = 0;
        Hero().movement = 1;
    }

    // What the test does before each step, after the draws before it: as the input of that step.
    std::function<void()> beforeEachStep;

    [[nodiscard]] Instant Now() const
    {
        return m_now;
    }
    [[nodiscard]] Instant StepLength() const
    {
        return Kernel::StepLength(m_rate);
    }
    [[nodiscard]] const std::vector<SentPacket>& Packets() const
    {
        return m_packets;
    }
    using T16::SceneTest::Hero;
    using T16::SceneTest::Receive;
    [[nodiscard]] Input::InputState& Input()
    {
        return m_input;
    }
    [[nodiscard]] Crt::CrtRandom& Random()
    {
        return m_cloth->random;
    }
    [[nodiscard]] Models::ClothWorld& Cloth()
    {
        return *m_cloth;
    }
    [[nodiscard]] Kernel::WorldState& World()
    {
        return *m_world;
    }
    [[nodiscard]] Camera::GameCameraInput& CameraInput()
    {
        return m_cameraInput;
    }
    [[nodiscard]] Session::ModuleStates& States()
    {
        return *m_states;
    }

private:
    static constexpr int WarpSteps = 200;

    void TestBody() override {}

    void StartTheTime()
    {
        m_start = m_clock.Now();
        m_now = Instant{};
        UsePace(m_rate);
    }

    void SetTheClock(Instant at)
    {
        m_clock.Advance(m_start + at - m_clock.Now());
        m_now = at;
    }

    void DrawAt(Instant at)
    {
        m_clock.Advance(m_start + at - m_clock.Now());
        Draw();
        m_pacing.time.Drawn();
        // Only the last frame: a run of seconds would keep every vertex it drew.
        if (m_target.frames.size() > 1)
            m_target.frames.erase(m_target.frames.begin(), m_target.frames.end() - 1);
        ASSERT_FALSE(m_scene->Failure().has_value()) << *m_scene->Failure();
        KeepThePackets();
    }

    void KeepThePackets()
    {
        for (auto& packet : Sent().packets)
            m_packets.push_back({m_now, std::move(packet)});
    }

    Kernel::StepRate m_rate = Kernel::StepRate::Original;
    Core::Duration m_start{};
    Instant m_now{};
    Instant m_origin{};
    std::int64_t m_steps = 0;
    std::int64_t m_draws = 0;
    std::vector<SentPacket> m_packets;
};
} // namespace Client::Tests::SixtyFps

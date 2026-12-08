#pragma once

#include "Core/IClock.h"
#include "GameApi.h"

#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

// What --stats adds per stage of the scenes' tables (FrameScript.h): how long each took in all, to find what a slow
// frame spends its time on.
namespace Client::Scenes
{
class GAME_API StageProfile
{
public:
    // A stage of a static table, by its name and the original's call (two tables can share a name: the step's and the
    // draw's "characters"). The profile keeps the view.
    struct Stage
    {
        std::string_view name;
        std::uint32_t address = 0;
        bool operator==(const Stage&) const = default;
    };

    void Add(Stage stage, Core::Duration time);
    // Each stage's time since the last take, the longest first; the next take starts from zero.
    [[nodiscard]] std::vector<std::pair<Stage, Core::Duration>> Take();

private:
    std::vector<std::pair<Stage, Core::Duration>> m_times;
};
} // namespace Client::Scenes

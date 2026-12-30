#pragma once

#include "GameApi.h"

#include <cstdint>
#include <optional>

// What has just happened to the hero's experience, for a document to celebrate: MuRet's own, worked out from the bar's
// successive views.
namespace Client::Hud
{
struct ExperienceNews
{
    // For LevelUpMs from a rise of the level. Another rise meanwhile does not start it again.
    bool levelUp = false;
    // While levelUp, the level it rose from.
    int levelBefore = 0;
    // The part of the level, of 0 to 9, that was completed less than PartDoneMs ago; -1 with none.
    int partDone = -1;

    friend bool operator==(const ExperienceNews&, const ExperienceNews&) = default;
};

class GAME_API ExperienceWatch
{
public:
    static constexpr std::uint32_t LevelUpMs = 3200;
    static constexpr std::uint32_t PartDoneMs = 800;

    // The news at `now` (GetTickCount's, which wraps), with the hero at `level` and `parts` whole parts of it done. The
    // first look after opening, or after a level of 0 (no hero yet), only sets what the next ones are compared with:
    // to enter the world is no news.
    [[nodiscard]] ExperienceNews Look(int level, int parts, std::uint32_t now);

private:
    struct Seen
    {
        int level = 0;
        int parts = 0;
    };

    std::optional<Seen> m_seen;
    std::optional<std::uint32_t> m_levelUpAt;
    int m_levelBefore = 0;
    std::optional<std::uint32_t> m_partDoneAt;
    int m_partDone = 0;
};
} // namespace Client::Hud

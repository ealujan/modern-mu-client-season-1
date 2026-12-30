#include "Hud/ExperienceNews.h"

#include <algorithm>
#include <cstdint>
#include <optional>

namespace Client::Hud
{
namespace
{
constexpr int PartsOfALevel = 10;

// Whether what started at `start` is still on at `now`. Unsigned, so a clock that wraps between them is no matter.
bool IsOn(std::optional<std::uint32_t> start, std::uint32_t now, std::uint32_t lasts)
{
    return start.has_value() && now - *start < lasts;
}
} // namespace

ExperienceNews ExperienceWatch::Look(int level, int parts, std::uint32_t now)
{
    if (level == 0)
    {
        *this = {};
        return {};
    }
    // The experience can go on past the next level's.
    parts = std::min(parts, PartsOfALevel);
    if (!IsOn(m_levelUpAt, now, LevelUpMs))
        m_levelUpAt.reset();
    if (m_seen && level > m_seen->level)
    {
        if (!m_levelUpAt)
        {
            m_levelUpAt = now;
            m_levelBefore = m_seen->level;
        }
        m_partDoneAt.reset();
    }
    else if (m_seen && level == m_seen->level && parts > m_seen->parts && !m_levelUpAt)
    {
        m_partDoneAt = now;
        m_partDone = parts - 1;
    }
    if (!IsOn(m_partDoneAt, now, PartDoneMs))
        m_partDoneAt.reset();
    m_seen = Seen{.level = level, .parts = parts};
    return {.levelUp = m_levelUpAt.has_value(),
            .levelBefore = m_levelUpAt ? m_levelBefore : 0,
            .partDone = m_partDoneAt ? m_partDone : -1};
}
} // namespace Client::Hud

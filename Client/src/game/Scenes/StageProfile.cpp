#include "Scenes/StageProfile.h"

#include "Core/IClock.h"

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

namespace Client::Scenes
{
void StageProfile::Add(Stage stage, Core::Duration time)
{
    const auto found = std::ranges::find(m_times, stage, &std::pair<Stage, Core::Duration>::first);
    if (found == m_times.end())
    {
        m_times.emplace_back(stage, time);
        return;
    }
    found->second += time;
}

std::vector<std::pair<StageProfile::Stage, Core::Duration>> StageProfile::Take()
{
    std::vector<std::pair<Stage, Core::Duration>> times = std::exchange(m_times, {});
    std::ranges::stable_sort(times, std::ranges::greater{}, &std::pair<Stage, Core::Duration>::second);
    return times;
}
} // namespace Client::Scenes

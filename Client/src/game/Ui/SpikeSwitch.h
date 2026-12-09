#pragma once

#include <cstdlib>
#include <string>
#include <string_view>

// Spike (never merged): with MURET_SPIKE_RMLUI set, the ported bar and chat lines are not drawn when the RmlUi spike
// (src/app/Spike/) shows their replacement. The variable is a comma list of documents: bar, inventory, chat, tooltip,
// login (the account window, the server list and the version line) and selection (the selection bar).
namespace Client::Ui
{
// Which of the ported windows the spike replaced were open in the frame just drawn: the ported Draw sets its flag when
// the switch is on and returns; SceneRuns reads and clears them before the swap.
struct SpikeSeen
{
    bool account = false;
    bool serverList = false;
    bool selectionBar = false;
};

[[nodiscard]] inline SpikeSeen& SpikeSeenNow()
{
    static SpikeSeen seen;
    return seen;
}

[[nodiscard]] inline bool SpikeShows(std::string_view document)
{
    static const std::string list = []
    {
        const char* value = std::getenv("MURET_SPIKE_RMLUI");
        return value != nullptr ? std::string(value) : std::string();
    }();
    std::size_t start = 0;
    while (start <= list.size())
    {
        std::size_t end = list.find(',', start);
        if (end == std::string::npos)
            end = list.size();
        if (std::string_view(list).substr(start, end - start) == document)
            return true;
        start = end + 1;
    }
    return false;
}
} // namespace Client::Ui

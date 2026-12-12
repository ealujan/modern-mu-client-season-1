#include "App/ClientSettings.h"

#include "App/ConfigWriter.h"
#include "Gui/OptionsPanel.h"

#include <span>
#include <vector>

namespace Client::App
{
std::vector<ConfigChange> ConfigChangesOf(std::span<const GameGui::SettingChange> changes)
{
    std::vector<ConfigChange> written;
    written.reserve(changes.size());
    for (const GameGui::SettingChange& change : changes)
    {
        written.push_back({.section = change.section, .key = change.key, .value = change.value});
    }
    return written;
}
} // namespace Client::App

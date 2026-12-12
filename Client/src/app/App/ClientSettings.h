#pragma once

#include "App/ConfigWriter.h"
#include "Gui/OptionsPanel.h"

#include <span>
#include <vector>

// The options panel's side in app/: what it saves, as the config writer takes it.
namespace Client::App
{
[[nodiscard]] std::vector<ConfigChange> ConfigChangesOf(std::span<const GameGui::SettingChange> changes);
} // namespace Client::App

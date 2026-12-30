#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/SkinFiles.h"
#include "I18n/Catalog.h"
#include "Tables/GameData.h"

#include <string>
#include <string_view>

// The game's translations, lang/<language>.po beside the skins (spec 2026-12-14, D).
namespace Client::App
{
// The language the game starts in.
inline constexpr std::string_view DefaultLanguage = "en";

[[nodiscard]] Core::Expected<I18n::Catalog, std::string> LoadGameCatalog(const Gui::ISkinFiles& files,
                                                                         std::string_view language, Core::Log& log);

// Text.bmd in `language`. Without its catalog, a warning, and the table's own texts.
void TranslateTheGame(Tables::GameData& data, const Gui::ISkinFiles& files, std::string_view language, Core::Log& log);
} // namespace Client::App

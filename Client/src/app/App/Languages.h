#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/SkinFiles.h"
#include "I18n/Catalog.h"
#include "Tables/GameData.h"

#include <optional>
#include <string>
#include <string_view>

namespace Client::Gui
{
class GuiHost;
} // namespace Client::Gui

// The game's translations, lang/<language>.po beside the skins (spec 2026-12-14, D), and the change of language while
// the game runs.
namespace Client::App
{
[[nodiscard]] Core::Expected<I18n::Catalog, std::string> LoadGameCatalog(const Gui::ISkinFiles& files,
                                                                         std::string_view language, Core::Log& log);

// Text.bmd in `language`. Without its catalog, a warning, and the table's own texts.
void TranslateTheGame(Tables::GameData& data, const Gui::ISkinFiles& files, std::string_view language, Core::Log& log);

// A language asked for in the middle of a frame waits for its end, so that no frame has words of two.
class LanguageChange
{
public:
    // All of them outlive it.
    LanguageChange(Tables::GameData& data, const Gui::ISkinFiles& files, Gui::GuiHost& gui, Core::Log& log);

    // The last one asked for before Apply is the one applied.
    void Ask(std::string_view language);
    // After a frame: the game's texts and the documents' words in the language asked for, and whether there was one;
    // the scene then reads its texts again (IScene::TextsChanged).
    [[nodiscard]] bool Apply();

private:
    Tables::GameData& m_data;
    const Gui::ISkinFiles& m_files;
    Gui::GuiHost& m_gui;
    Core::Log& m_log;
    std::optional<std::string> m_asked;
};
} // namespace Client::App

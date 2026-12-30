#include "App/Languages.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "I18n/Catalog.h"
#include "Tables/GameData.h"

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::App
{
Core::Expected<I18n::Catalog, std::string> LoadGameCatalog(const Gui::ISkinFiles& files, std::string_view language,
                                                           Core::Log& log)
{
    const std::string path = std::format("lang/{}.po", language);
    const std::optional<std::string> contents = files.Read(path);
    if (!contents)
        return Core::Unexpected(std::format("there is no {}", path));
    return I18n::Catalog::Read(*contents, path, log);
}

void TranslateTheGame(Tables::GameData& data, const Gui::ISkinFiles& files, std::string_view language, Core::Log& log)
{
    if (!data.text)
        return;
    const Core::Expected<I18n::Catalog, std::string> catalog = LoadGameCatalog(files, language, log);
    if (!catalog.HasValue())
    {
        log.Warning("the game's texts stay as Text.bmd has them: {}", catalog.Error());
        data.text->Translate(nullptr);
        return;
    }
    data.text->Translate(&catalog.Value());
}

LanguageChange::LanguageChange(Tables::GameData& data, const Gui::ISkinFiles& files, Gui::GuiHost& gui, Core::Log& log)
    : m_data(data), m_files(files), m_gui(gui), m_log(log)
{
}

void LanguageChange::Ask(std::string_view language)
{
    m_asked = language;
}

bool LanguageChange::Apply()
{
    const std::optional<std::string> language = std::exchange(m_asked, std::nullopt);
    if (!language)
        return false;
    TranslateTheGame(m_data, m_files, *language, m_log);
    m_gui.SetLanguage(*language);
    return true;
}
} // namespace Client::App

#include "App/Languages.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/SkinFiles.h"
#include "I18n/Catalog.h"
#include "Tables/GameData.h"

#include <format>
#include <optional>
#include <string>
#include <string_view>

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
        return;
    }
    data.text->Translate(&catalog.Value());
}
} // namespace Client::App

#include "Gui/GuiWords.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/SkinFiles.h"
#include "I18n/Catalog.h"

#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Gui
{
GuiWords::GuiWords(const ISkinFiles& skins, std::string skin, Core::Log& log)
    : m_skins(skins), m_skin(std::move(skin)), m_log(log)
{
}

void GuiWords::Read(std::string_view language)
{
    m_catalogs.clear();
    ReadFrom(m_skin, language);
    if (m_skin != Season1Skin)
    {
        ReadFrom(Season1Skin, language);
    }
}

void GuiWords::ReadFrom(std::string_view skin, std::string_view language)
{
    const std::string path = std::format("skins/{}/lang/{}.po", skin, language);
    const std::optional<std::string> contents = m_skins.Read(path);
    if (!contents.has_value())
    {
        return;
    }
    Core::Expected<I18n::Catalog, std::string> catalog = I18n::Catalog::Read(*contents, path, m_log);
    if (!catalog.HasValue())
    {
        m_log.Warning("the skin's words stay in English: {}", catalog.Error());
        return;
    }
    m_catalogs.push_back(std::move(catalog).Value());
}

std::string GuiWords::Translate(std::string_view word, std::span<const std::string> arguments) const
{
    for (const I18n::Catalog& catalog : m_catalogs)
    {
        if (const std::optional<std::string_view> translation = catalog.TranslationOf("", word))
        {
            return I18n::Format(*translation, arguments);
        }
    }
    return I18n::Format(word, arguments);
}
} // namespace Client::Gui

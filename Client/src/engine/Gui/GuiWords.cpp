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
#include <vector>

namespace Client::Gui
{
GuiWords::GuiWords(const ISkinFiles& skins, std::string skin, Core::Log& log)
    : m_skins(skins), m_skin(std::move(skin)), m_log(log)
{
}

void GuiWords::Read(std::string_view language)
{
    m_language = language;
    ReadAgain();
}

void GuiWords::ReadAgain()
{
    m_catalogs.clear();
    for (const std::string& path : Files())
    {
        ReadFrom(path);
    }
}

std::vector<std::string> GuiWords::Files() const
{
    std::vector<std::string> files;
    if (m_language.empty())
    {
        return files;
    }
    files.push_back(std::format("skins/{}/lang/{}.po", m_skin, m_language));
    if (m_skin != Season1Skin)
    {
        files.push_back(std::format("skins/{}/lang/{}.po", Season1Skin, m_language));
    }
    return files;
}

void GuiWords::ReadFrom(const std::string& path)
{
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

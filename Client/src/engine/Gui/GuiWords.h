#pragma once

#include "Core/Log.h"
#include "Gui/SkinFiles.h"
#include "I18n/Catalog.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

// The words of the skins' documents in the player's language: what `tr('Accept')` gives in a data expression. The
// documents are written in English, and a skin brings the other languages (skins/<skin>/lang/<language>.po).
namespace Client::Gui
{
class GuiWords
{
public:
    // The files and the log outlive it.
    GuiWords(const ISkinFiles& skins, std::string skin, Core::Log& log);

    // The skin's catalog, and season1's for the words that it lacks. A file that is there and cannot be read is logged.
    void Read(std::string_view language);
    // The same language's, from the files as they are now.
    void ReadAgain();
    // Where the catalogs are looked for, there or not, in the order they are asked; none before the first Read.
    [[nodiscard]] std::vector<std::string> Files() const;

    // The word's translation, or the word when no catalog has it, with `{0}` to `{9}` replaced (I18n::Format).
    [[nodiscard]] std::string Translate(std::string_view word, std::span<const std::string> arguments) const;

private:
    void ReadFrom(const std::string& path);

    const ISkinFiles& m_skins;
    std::string m_skin;
    Core::Log& m_log;
    std::string m_language;
    // In the order they are asked.
    std::vector<I18n::Catalog> m_catalogs;
};
} // namespace Client::Gui

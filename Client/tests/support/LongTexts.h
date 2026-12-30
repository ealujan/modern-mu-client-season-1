#pragma once

#include "Core/ILogSink.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Data/DataError.h"
#include "FrontEnd/Credentials.h"
#include "I18n/Catalog.h"
#include "Tables/TextTable.h"

#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

// A catalog for a Text.bmd, to translate it in a test.
namespace Client::Tests
{
inline std::string PoString(std::string_view text)
{
    std::string quoted = "\"";
    for (const char c : text)
    {
        if (c == '"' || c == '\\')
            quoted += '\\';
        if (c == '\n')
            quoted += "\\n";
        else
            quoted += c;
    }
    return quoted + '"';
}

// One entry of msgctxt "text:<index>".
inline std::string PoEntry(std::size_t index, std::string_view id, std::string_view translation)
{
    return std::format("msgctxt \"text:{}\"\nmsgid {}\nmsgstr {}\n\n", index, PoString(id), PoString(translation));
}

inline I18n::Catalog CatalogOf(const std::string& entries)
{
    RecordingSink sink;
    Core::Log log(sink, Core::LogLevel::Debug);
    auto catalog = I18n::Catalog::Read(
        "msgid \"\"\nmsgstr \"Content-Type: text/plain; charset=UTF-8\\n\"\n\n" + entries, "test.po", log);
    EXPECT_TRUE(catalog.HasValue());
    return std::move(catalog).Value();
}

// Every record that says something, translated to itself and `more` after it.
inline I18n::Catalog LongerCatalogOf(const Tables::TextTable& texts, std::size_t more)
{
    std::string suffix;
    while (suffix.size() < more)
        suffix += " wwwwwww";
    suffix.resize(more);
    std::string entries;
    for (std::size_t index = 0; index < Tables::TextCount; ++index)
    {
        const std::string_view text = Tables::TextOr(texts, index);
        if (!text.empty())
            entries += PoEntry(index, text, std::string(text) + suffix);
    }
    return CatalogOf(entries);
}

// LoadTextTable for the tables the tests make, so that one probe by hand reaches them all: with
// MU_TEST_LONG_TEXTS=200, every text comes back translated and 200 letters longer, and no scene may stop for it (its
// comparisons of words fail).
inline Core::Expected<Tables::TextTable, Data::DataError> LoadProbedTextTable(std::span<const std::byte> file)
{
    auto table = Tables::LoadTextTable(file);
    if (const std::optional<std::string> more = FrontEnd::SystemEnvironment("MU_TEST_LONG_TEXTS");
        more && table.HasValue())
    {
        const I18n::Catalog longer = LongerCatalogOf(table.Value(), std::stoul(*more));
        table.Value().Translate(&longer);
    }
    return table;
}
} // namespace Client::Tests

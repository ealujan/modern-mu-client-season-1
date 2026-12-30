#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "EngineApi.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tinygettext
{
class PluralForms;
}

// The translations of one language, read from a gettext .po file (spec 2026-12-14, D).
namespace Client::I18n
{
class ENGINE_API Catalog
{
public:
    // `contents` are a file's: UTF-8, with or without a BOM, with LF or CRLF. `name` is the file's in the error and in
    // the log. An entry that the parser cannot read, or whose translation does not keep its msgid's placeholders, is
    // left out and logged.
    [[nodiscard]] static Core::Expected<Catalog, std::string> Read(std::string_view contents, std::string_view name,
                                                                   Core::Log& log);

    // The same translations; the plural rule is not looked at.
    friend bool operator==(const Catalog& left, const Catalog& right)
    {
        return left.m_entries == right.m_entries;
    }

    // How many entries have a translation.
    [[nodiscard]] std::size_t Size() const;

    // None when there is no translation, or it is empty.
    [[nodiscard]] std::optional<std::string_view> TranslationOf(std::string_view context, std::string_view id) const;

    // `id` when there is no translation. The view is into the catalog or into `id`: it lives as long as both.
    [[nodiscard]] std::string_view Translate(std::string_view context, std::string_view id) const;

    // The form that the language uses for `n`; without a translation, `singular` for 1 and `plural` for the rest.
    [[nodiscard]] std::string_view TranslatePlural(std::string_view context, std::string_view singular,
                                                   std::string_view plural, std::uint64_t n) const;

private:
    struct Hash
    {
        using is_transparent = void;

        [[nodiscard]] std::size_t operator()(std::string_view text) const
        {
            return std::hash<std::string_view>{}(text);
        }
    };

    template <typename Value> using ByText = std::unordered_map<std::string, Value, Hash, std::equal_to<>>;

    Catalog() = default;

    [[nodiscard]] const std::vector<std::string>* Find(std::string_view context, std::string_view id) const;

    // By context ("" without msgctxt), then by msgid: the singular, or one form for each plural.
    ByText<ByText<std::vector<std::string>>> m_entries;
    // Null when the file names no formula that tinygettext knows: then English's.
    std::shared_ptr<const tinygettext::PluralForms> m_plurals;
};

// Whether printf takes an argument for this text. Read() holds a translation to the conversions of its msgid only when
// there are some: a translation of a text without them may have a "% d" of its own ("50% de"), and gets no arguments.
[[nodiscard]] ENGINE_API bool TakesArguments(std::string_view text);

// `{0}` to `{9}` replaced by the argument of that number, `{{` and `}}` by one brace. Anything else stays.
[[nodiscard]] ENGINE_API std::string Format(std::string_view pattern, std::span<const std::string> arguments);
} // namespace Client::I18n

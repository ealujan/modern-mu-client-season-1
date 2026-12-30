#include "I18n/Catalog.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/Utf8.h"
#include "tinygettext/dictionary.hpp"
#include "tinygettext/log.hpp"
#include "tinygettext/plural_forms.hpp"
#include "tinygettext/po_parser.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::I18n
{
namespace
{
// tinygettext reports through process-wide function pointers that take no context: this hands its messages to the
// Log of the load that is running on this thread.
thread_local Core::Log* t_parserLog = nullptr;

void LogParserMessage(const std::string& message)
{
    std::string_view line(message);
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
    {
        line.remove_suffix(1);
    }
    t_parserLog->Write(Core::LogLevel::Warning, line);
}

class ParserMessages
{
public:
    explicit ParserMessages(Core::Log& log)
    {
        t_parserLog = &log;
        tinygettext::Log::set_log_info_callback(nullptr);
        tinygettext::Log::set_log_warning_callback(&LogParserMessage);
        tinygettext::Log::set_log_error_callback(&LogParserMessage);
    }

    ~ParserMessages()
    {
        tinygettext::Log::set_log_info_callback(m_info);
        tinygettext::Log::set_log_warning_callback(m_warning);
        tinygettext::Log::set_log_error_callback(m_error);
        t_parserLog = nullptr;
    }

    ParserMessages(const ParserMessages&) = delete;
    ParserMessages& operator=(const ParserMessages&) = delete;

private:
    tinygettext::Log::log_callback_t m_info = tinygettext::Log::log_info_callback;
    tinygettext::Log::log_callback_t m_warning = tinygettext::Log::log_warning_callback;
    tinygettext::Log::log_callback_t m_error = tinygettext::Log::log_error_callback;
};

constexpr std::string_view LoosePercent = "%?";

bool IsDigit(char c)
{
    return c >= '0' && c <= '9';
}

// The number of the `{n}` that starts `text`.
std::optional<unsigned> NumberedPlaceholder(std::string_view text)
{
    if (text.size() < 3 || text[0] != '{' || !IsDigit(text[1]) || text[2] != '}')
    {
        return std::nullopt;
    }
    return static_cast<unsigned>(text[1] - '0');
}

std::size_t SkipAny(std::string_view text, std::size_t at, std::string_view any)
{
    while (at < text.size() && any.find(text[at]) != std::string_view::npos)
    {
        ++at;
    }
    return at;
}

// What printf takes from its arguments for the conversion that starts `text` with '%': the '*'s, the length and the
// letter, without flags, widths and precisions, which a translation may change. The space flag is read before `d` and
// `s` alone, as the original's texts have it: "10% off" is not a conversion. "%%" is itself, and any other '%' is "%?".
// Without `spaced`, the two with a space are loose too. `length` gets the characters read.
std::string Conversion(std::string_view text, bool spaced, std::size_t& length)
{
    constexpr std::string_view Digits = "0123456789";
    length = 1;
    if (text.size() > 1 && text[1] == '%')
    {
        length = 2;
        return "%%";
    }
    if (spaced && (text.starts_with("% d") || text.starts_with("% s")))
    {
        length = 3;
        return {'%', text[2]};
    }

    std::string taken = "%";
    std::size_t at = SkipAny(text, 1, "-+#0'");
    const auto widthOrPrecision = [&]
    {
        if (at < text.size() && text[at] == '*')
        {
            taken += '*';
            ++at;
        }
        at = SkipAny(text, at, Digits);
    };
    widthOrPrecision();
    if (at < text.size() && text[at] == '.')
    {
        ++at;
        widthOrPrecision();
    }
    const std::size_t lengthStart = at;
    at = SkipAny(text, at, "hlLzjtI");
    if (at > lengthStart && text[at - 1] == 'I')
    {
        at = SkipAny(text, at, "3264");
    }
    if (at >= text.size() || std::string_view("diouxXeEfFgGaAcspn").find(text[at]) == std::string_view::npos)
    {
        return std::string(LoosePercent);
    }
    taken += text.substr(lengthStart, at + 1 - lengthStart);
    length = at + 1;
    return taken;
}

// What a text asks of who formats it.
struct Placeholders
{
    unsigned numbered = 0;            // bit n: {n}
    std::vector<std::string> printed; // the printf conversions, "%%" and loose percents, in order

    bool operator==(const Placeholders&) const = default;
};

Placeholders PlaceholdersOf(std::string_view text, bool spaced = true)
{
    Placeholders found;
    std::size_t at = 0;
    while (at < text.size())
    {
        std::size_t length = 1;
        if (text[at] == '%')
        {
            found.printed.push_back(Conversion(text.substr(at), spaced, length));
        }
        else if (text[at] == '{' && at + 1 < text.size() && text[at + 1] == '{')
        {
            length = 2;
        }
        else if (const std::optional<unsigned> number = NumberedPlaceholder(text.substr(at)))
        {
            found.numbered |= 1U << *number;
            length = 3;
        }
        at += length;
    }
    return found;
}

bool AnyTakesArguments(const std::vector<std::string>& printed)
{
    return std::ranges::any_of(printed, [](const std::string& mark) { return mark != LoosePercent && mark != "%%"; });
}

// mutools' check-po has the same rule (tests/data/i18n/marks.tsv). A text without conversions is given no arguments
// (TakesArguments), so its loose percents, and its translation's ("% de" among them), may move or go. The client gives
// some of them to sprintf all the same, which leaves a loose percent out: a "%%" may stand for one.
bool Keeps(std::string_view source, std::string_view translation)
{
    Placeholders asked = PlaceholdersOf(source);
    if (AnyTakesArguments(asked.printed))
    {
        return asked == PlaceholdersOf(translation);
    }
    Placeholders found = PlaceholdersOf(translation, false);
    const std::size_t loose = std::erase(asked.printed, LoosePercent);
    std::erase(found.printed, LoosePercent);
    const std::size_t doubled = asked.printed.size();
    return asked.numbered == found.numbered && !AnyTakesArguments(found.printed) && found.printed.size() >= doubled &&
           found.printed.size() <= doubled + loose;
}

// Each form keeps the placeholders of the singular or of the plural (some languages use the first form for 21).
bool KeepsPlaceholders(std::string_view id, const std::string* plural, const std::vector<std::string>& forms)
{
    for (const std::string& form : forms)
    {
        if (form.empty())
        {
            continue;
        }
        if (!Keeps(id, form) && (plural == nullptr || !Keeps(*plural, form)))
        {
            return false;
        }
    }
    return true;
}

// The first byte that is not UTF-8.
std::optional<std::size_t> FirstBadByte(std::string_view text)
{
    std::size_t offset = 0;
    while (offset < text.size())
    {
        if (!Core::ReadUtf8CodePoint(text, offset).has_value())
        {
            return offset;
        }
    }
    return std::nullopt;
}
} // namespace

Core::Expected<Catalog, std::string> Catalog::Read(std::string_view contents, std::string_view name, Core::Log& log)
{
    if (const std::optional<std::size_t> bad = FirstBadByte(contents))
    {
        return Core::Unexpected(std::format("{}: not UTF-8 (byte {})", name, *bad));
    }
    tinygettext::Dictionary dictionary;
    {
        const ParserMessages messages(log);
        std::istringstream stream{std::string(contents)};
        tinygettext::POParser::parse(std::string(name), stream, dictionary, false);
    }

    std::map<std::pair<std::string, std::string>, std::string> plurals;
    for (const tinygettext::Dictionary::PluralId& entry : dictionary.get_plural_ids())
    {
        plurals[{entry.msgctxt, entry.msgid}] = entry.msgid_plural;
    }

    Catalog catalog;
    const auto add = [&](const std::string& context, const std::string& id, const std::vector<std::string>& forms)
    {
        const auto plural = plurals.find({context, id});
        if (!KeepsPlaceholders(id, plural == plurals.end() ? nullptr : &plural->second, forms))
        {
            log.Warning("{}: the translation of \"{}\" does not keep its marks and is not used", name, id);
            return;
        }
        catalog.m_entries[context].emplace(id, forms);
    };
    dictionary.foreach ([&](const std::string& id, const std::vector<std::string>& forms) { add("", id, forms); });
    dictionary.foreach_ctxt(add);
    if (const tinygettext::PluralForms forms = dictionary.get_plural_forms())
    {
        catalog.m_plurals = std::make_shared<const tinygettext::PluralForms>(forms);
    }
    return catalog;
}

const std::vector<std::string>* Catalog::Find(std::string_view context, std::string_view id) const
{
    const auto entries = m_entries.find(context);
    if (entries == m_entries.end())
    {
        return nullptr;
    }
    const auto entry = entries->second.find(id);
    return entry == entries->second.end() ? nullptr : &entry->second;
}

std::size_t Catalog::Size() const
{
    std::size_t entries = 0;
    for (const auto& context : m_entries)
    {
        entries += context.second.size();
    }
    return entries;
}

std::optional<std::string_view> Catalog::TranslationOf(std::string_view context, std::string_view id) const
{
    const std::vector<std::string>* forms = Find(context, id);
    if (forms == nullptr || forms->empty() || forms->front().empty())
    {
        return std::nullopt;
    }
    return forms->front();
}

std::string_view Catalog::Translate(std::string_view context, std::string_view id) const
{
    return TranslationOf(context, id).value_or(id);
}

std::string_view Catalog::TranslatePlural(std::string_view context, std::string_view singular, std::string_view plural,
                                          std::uint64_t n) const
{
    const std::vector<std::string>* forms = Find(context, singular);
    if (forms != nullptr)
    {
        // As gettext advises for a count beyond the int that the formulas take: they look at its last digits.
        constexpr std::uint64_t Large = 1'000'000;
        const auto count = static_cast<int>(n > Large ? n % Large + Large : n);
        const std::size_t form = m_plurals ? m_plurals->get_plural(count) : static_cast<std::size_t>(n != 1);
        if (form < forms->size() && !(*forms)[form].empty())
        {
            return (*forms)[form];
        }
    }
    return n == 1 ? singular : plural;
}

bool TakesArguments(std::string_view text)
{
    return AnyTakesArguments(PlaceholdersOf(text).printed);
}

std::string Format(std::string_view pattern, std::span<const std::string> arguments)
{
    std::string text;
    std::size_t at = 0;
    while (at < pattern.size())
    {
        const std::string_view rest = pattern.substr(at);
        const std::optional<unsigned> number = NumberedPlaceholder(rest);
        if (rest.starts_with("{{") || rest.starts_with("}}"))
        {
            text += rest.front();
            at += 2;
        }
        else if (number && *number < arguments.size())
        {
            text += arguments[*number];
            at += 3;
        }
        else
        {
            text += rest.front();
            ++at;
        }
    }
    return text;
}
} // namespace Client::I18n

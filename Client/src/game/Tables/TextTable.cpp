#include "Tables/TextTable.h"

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "Crypto/Xor3.h"
#include "Data/DataError.h"
#include "I18n/Catalog.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tables
{
TextTable::TextTable(std::vector<char> decrypted, Core::TextEncoding encoding) : m_records(std::move(decrypted))
{
    std::vector<std::string>& texts = m_languages.emplace_back().texts;
    texts.reserve(TextCount);
    for (std::size_t index = 0; index < TextCount; ++index)
    {
        const std::string_view record = Record(index).value_or(std::string_view{});
        texts.push_back(Core::Decode(encoding, std::as_bytes(std::span(record))));
    }
}

void TextTable::Translate(const I18n::Catalog* catalog)
{
    m_shown = 0;
    if (catalog == nullptr || m_languages.empty())
    {
        return;
    }
    std::vector<std::string> texts = m_languages.front().texts;
    for (std::size_t index = 0; index < texts.size(); ++index)
    {
        const std::string context = std::format("text:{}", index);
        if (const auto translation = catalog->TranslationOf(context, texts[index]))
        {
            texts[index] = *translation;
        }
    }
    const bool translated = texts != m_languages.front().texts;
    const auto same = std::ranges::find_if(m_languages, [&](const Language& language)
                                           { return language.catalog && *language.catalog == *catalog; });
    m_shown = static_cast<std::size_t>(same - m_languages.begin());
    if (same == m_languages.end())
    {
        m_languages.push_back({.texts = std::move(texts),
                               .catalog = std::make_shared<I18n::Catalog>(*catalog),
                               .translated = translated});
    }
}

std::optional<std::string_view> TextTable::TranslationOf(std::string_view context, std::string_view original) const&
{
    if (m_shown >= m_languages.size() || !m_languages[m_shown].catalog)
    {
        return std::nullopt;
    }
    return m_languages[m_shown].catalog->TranslationOf(context, original);
}

// Checks the records it has, not TextCount: a moved-from table may have none.
std::optional<std::string_view> TextTable::Text(std::size_t index) const&
{
    if (m_shown >= m_languages.size() || index >= m_languages[m_shown].texts.size())
    {
        return std::nullopt;
    }
    return std::string_view(m_languages[m_shown].texts[index]);
}

std::optional<std::string_view> TextTable::Record(std::size_t index) const&
{
    if (index >= m_records.size() / TextRecordSize)
    {
        return std::nullopt;
    }
    const std::string_view record(m_records.data() + index * TextRecordSize, TextRecordSize);
    return record.substr(0, record.find('\0'));
}

Core::Expected<TextTable, Data::DataError> LoadTextTable(std::span<const std::byte> file, Core::TextEncoding encoding)
{
    if (file.size() < TextTableSize)
    {
        return Core::Unexpected(Data::DataError::FileTooShort);
    }
    // Stored as char to give std::string_view without casts; decrypted as bytes.
    std::vector<char> records(TextTableSize);
    const std::span<std::byte> decoded = std::as_writable_bytes(std::span(records));
    std::ranges::copy(file.first(TextTableSize), decoded.begin());
    Crypto::Xor3(decoded);
    return TextTable(std::move(records), encoding);
}

std::string WordsIn(const TextTable* texts, std::string_view context, std::string_view original)
{
    if (texts != nullptr)
    {
        if (const auto translation = texts->TranslationOf(context, original))
        {
            return std::string(*translation);
        }
    }
    return std::string(original);
}

std::string RecordName(std::span<const std::byte> record)
{
    const auto end = std::ranges::find(record, std::byte{0});
    std::string name;
    for (auto at = record.begin(); at != end; ++at)
        name.push_back(static_cast<char>(*at));
    return name;
}

std::string RecordName(std::span<const std::byte> record, Core::TextEncoding encoding)
{
    const auto end = std::ranges::find(record, std::byte{0});
    return Core::Decode(encoding, record.first(static_cast<std::size_t>(end - record.begin())));
}
} // namespace Client::Tables

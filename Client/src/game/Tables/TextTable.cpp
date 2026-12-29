#include "Tables/TextTable.h"

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "Crypto/Xor3.h"
#include "Data/DataError.h"

#include <algorithm>
#include <cstddef>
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
    m_texts.reserve(TextCount);
    for (std::size_t index = 0; index < TextCount; ++index)
    {
        const std::string_view record = Record(index).value_or(std::string_view{});
        m_texts.push_back(Core::Decode(encoding, std::as_bytes(std::span(record))));
    }
}

// Checks the records it has, not TextCount: a moved-from table may have none.
std::optional<std::string_view> TextTable::Text(std::size_t index) const&
{
    if (index >= m_texts.size())
    {
        return std::nullopt;
    }
    return std::string_view(m_texts[index]);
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

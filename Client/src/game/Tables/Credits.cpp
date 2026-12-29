#include "Tables/Credits.h"

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "Crypto/Xor3.h"
#include "Data/DataError.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tables
{
Core::Expected<std::vector<CreditEntry>, Data::DataError> LoadCredits(std::span<const std::byte> file,
                                                                      Core::TextEncoding encoding)
{
    if (file.size() < CreditFileSize)
    {
        return Core::Unexpected(Data::DataError::FileTooShort);
    }
    std::vector<std::byte> table(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(CreditFileSize));
    Crypto::Xor3(table);
    std::vector<CreditEntry> credits;
    credits.reserve(CreditRecordCount);
    for (std::size_t first = 0; first < CreditFileSize; first += CreditRecordSize)
    {
        CreditEntry entry{.kind = std::to_integer<std::uint8_t>(table[first]), .text = {}};
        const std::span<const std::byte> text = std::span(table).subspan(first + 1, CreditRecordSize - 1);
        const auto end = std::ranges::find(text, std::byte{0});
        entry.text = Core::Decode(encoding, text.first(static_cast<std::size_t>(end - text.begin())));
        credits.push_back(std::move(entry));
    }
    return credits;
}

std::uint8_t CreditKindAt(std::span<const CreditEntry> credits, std::size_t index)
{
    return index < credits.size() ? credits[index].kind : static_cast<std::uint8_t>(CreditKind::End);
}
} // namespace Client::Tables

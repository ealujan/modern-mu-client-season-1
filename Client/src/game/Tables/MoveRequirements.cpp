#include "Tables/MoveRequirements.h"

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "Crypto/Xor3.h"
#include "Data/DataError.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <utility>
#include <vector>

namespace Client::Tables
{
namespace
{
constexpr std::size_t NameOffset = 4;
constexpr std::size_t SearchNameOffset = 0x24;
constexpr std::size_t LevelOffset = 0x44;
constexpr std::size_t ZenOffset = 0x48;
constexpr std::size_t GateOffset = 0x4c;

std::uint32_t ReadWord(std::span<const std::byte> bytes, std::size_t offset)
{
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4 && offset + i < bytes.size(); ++i)
        value |= std::to_integer<std::uint32_t>(bytes[offset + i]) << (8 * i);
    return value;
}
} // namespace

Core::Expected<std::vector<MoveRequirement>, Data::DataError> LoadMoveRequirements(std::span<const std::byte> file,
                                                                                   Core::TextEncoding encoding)
{
    // 0x448467..0x448489: the int at 0 and fread(&count, 4, 1).
    const auto count = static_cast<std::int32_t>(ReadWord(file, 0));
    std::vector<MoveRequirement> moves;
    if (count <= 0)
        return moves;
    const auto records = static_cast<std::size_t>(count);
    if ((file.size() - std::min(MoveCountSize, file.size())) / MoveRecordSize < records)
        return Core::Unexpected(Data::DataError::FileTooShort);
    moves.reserve(records);
    for (std::size_t i = 0; i < records; ++i)
    {
        // 0x44849c..0x4484b3: operator new(0x50), fread of 0x50 and 0x449770 over them.
        std::array<std::byte, MoveRecordSize> record{};
        const std::span<const std::byte> source = file.subspan(MoveCountSize + i * MoveRecordSize, MoveRecordSize);
        std::ranges::copy(source, record.begin());
        Crypto::Xor3(record);
        const std::span<const std::byte> bytes(record);
        // All iterators come from the same span: MSVC's (Debug) do not compare across spans.
        const std::span<const std::byte> nameBytes = bytes.subspan(NameOffset);
        const auto end = std::ranges::find(nameBytes, std::byte{0});
        if (end == nameBytes.end())
            return Core::Unexpected(Data::DataError::InvalidData);
        MoveRequirement move;
        move.index = static_cast<std::int32_t>(ReadWord(bytes, 0));
        std::ranges::transform(nameBytes.begin(), end, std::back_inserter(move.nameRecord),
                               [](std::byte letter) { return static_cast<char>(letter); });
        move.name = Core::Decode(encoding, std::as_bytes(std::span(move.nameRecord)));
        std::ranges::transform(bytes.subspan(SearchNameOffset, MoveNameSize), move.searchName.begin(),
                               [](std::byte letter) { return static_cast<char>(letter); });
        move.level = static_cast<std::int32_t>(ReadWord(bytes, LevelOffset));
        move.zen = ReadWord(bytes, ZenOffset);
        move.gate = static_cast<std::int32_t>(ReadWord(bytes, GateOffset));
        moves.push_back(std::move(move));
    }
    return moves;
}
} // namespace Client::Tables

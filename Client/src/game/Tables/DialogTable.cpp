#include "Tables/DialogTable.h"

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "Crypto/Xor3.h"
#include "Data/DataError.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Tables
{
namespace
{
constexpr std::size_t AnswerCountOffset = 0x12c;
constexpr std::size_t NextOffset = 0x130;
constexpr std::size_t ActionsOffset = 0x158;
constexpr std::size_t AnswersOffset = 0x180;

std::int32_t IntAt(std::span<const std::byte> bytes, std::size_t offset)
{
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
        value |= std::to_integer<std::uint32_t>(bytes[offset + i]) << (8 * i);
    return static_cast<std::int32_t>(value);
}

std::string_view UpToZero(std::span<const char> text)
{
    const std::string_view view(text.data(), text.size());
    return view.substr(0, view.find('\0'));
}
} // namespace

std::string DialogTextOf(const DialogRecord& dialog, Core::TextEncoding encoding)
{
    return Core::Decode(encoding, std::as_bytes(std::span(UpToZero(dialog.text))));
}

std::string DialogAnswerOf(const DialogRecord& dialog, std::size_t answer, Core::TextEncoding encoding)
{
    if (answer >= DialogAnswerCount)
        return {};
    return Core::Decode(encoding, std::as_bytes(std::span(UpToZero(dialog.answers[answer]))));
}

Core::Expected<DialogTable, Data::DataError> LoadDialogTable(std::span<const std::byte> file)
{
    // Below 0x400 bytes, the rest of the first block is operator new's, uninitialized.
    if (file.size() < DialogRecordSize)
        return Core::Unexpected(Data::DataError::FileTooShort);
    DialogTable table(DialogCount);
    // 0x54b32b..0x54b338: a single operator new block for all 200.
    std::array<std::byte, DialogRecordSize> block{};
    for (std::size_t i = 0; i < DialogCount; ++i)
    {
        // 0x54b343..0x54b37e: fread of 0x400 into the block, 0x5496c0 over it and the copy to 0x7688ac0 + 0x400 i. The
        // CRT's fread (0x69fecb) copies what is left of the file to the block's start and leaves the rest, the previous
        // record already decrypted.
        const std::size_t start = std::min(i * DialogRecordSize, file.size());
        std::ranges::copy(file.subspan(start, std::min(DialogRecordSize, file.size() - start)), block.begin());
        Crypto::Xor3(block);
        const std::span<const std::byte> bytes(block);
        DialogRecord& dialog = table[i];
        const auto toChar = [](std::byte letter) { return static_cast<char>(letter); };
        std::ranges::transform(bytes.first(DialogTextSize), dialog.text.begin(), toChar);
        dialog.answerCount = IntAt(bytes, AnswerCountOffset);
        if (dialog.answerCount > static_cast<std::int32_t>(DialogAnswerCount))
            return Core::Unexpected(Data::DataError::InvalidData);
        for (std::size_t a = 0; a < DialogAnswerCount; ++a)
        {
            dialog.next[a] = IntAt(bytes, NextOffset + 4 * a);
            dialog.actions[a] = IntAt(bytes, ActionsOffset + 4 * a);
            std::ranges::transform(bytes.subspan(AnswersOffset + a * DialogAnswerSize, DialogAnswerSize),
                                   dialog.answers[a].begin(), toChar);
        }
    }
    return table;
}
} // namespace Client::Tables

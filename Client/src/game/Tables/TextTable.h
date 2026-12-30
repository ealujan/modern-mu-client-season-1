#pragma once

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "Data/DataError.h"
#include "GameApi.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Text.bmd, the interface texts (05-formatos-de-datos.md, "Tablas .bmd"; in the original 0x5495e0's loader). 0x96000
// bytes: 2048 records of 300, no header, count or checksum, XOR3 end to end. Text i is at byte 300 * i and ends at the
// first '\0' or the record's end: in the real file record 7 fills its 300 bytes without '\0' (Q-C07). The original
// reads it as a C string and goes on into record 8 (519 bytes with the real file); MuRet cuts at the record's 300.
// The file holds one byte per letter in the data's code page. Text() is the text as UTF-8, for the eyes, translated
// after Translate(); Record() is the bytes, for the rules and for what is sent. The original uses some as sprintf
// formats (FUN_00633300); MuRet never passes a data text as a format.
namespace Client::I18n
{
class Catalog;
}

namespace Client::Tables
{
// Text i is the one the original looks up with index i.
inline constexpr std::size_t TextCount = 2048;
// With its '\0' if it has one (7 does not, Q-C07).
inline constexpr std::size_t TextRecordSize = 300;
// The whole file: no header, count or checksum.
inline constexpr std::size_t TextTableSize = TextCount * TextRecordSize;
static_assert(TextTableSize == 0x96000, "el tamaño que mide el research (05, Tablas .bmd)");

class GAME_API TextTable
{
public:
    // Text(n) is from now on the translation of msgctxt "text:n", msgid the record as UTF-8, and that UTF-8 when the
    // catalog has none. nullptr gives the records back. A language's strings are built once and kept as long as the
    // table, so a view taken before a change still reads the old language. It keeps the catalog too, for TranslationOf.
    void Translate(const I18n::Catalog* catalog);
    // Whether any text shows a translation: it may be longer than the original's buffers (Ui::PassesTheBuffer).
    [[nodiscard]] bool Translated() const
    {
        return m_shown < m_languages.size() && m_languages[m_shown].translated;
    }

    // The language's words for a text that is not Text.bmd's (Dialog.bmd, slide.bmd, quest.bmd, the code's), by the
    // msgctxt that mutools gives it. None without a catalog or without the entry. Valid as long as the table.
    [[nodiscard]] std::optional<std::string_view> TranslationOf(std::string_view context,
                                                                std::string_view original) const&;
    std::optional<std::string_view> TranslationOf(std::string_view context, std::string_view original) const&& = delete;

    // UTF-8. std::nullopt if index >= TextCount. An index from the server can overflow (FUN_004da070 adds 2020 to a
    // packet byte), and the original would read past the table. The text points into the table: valid until it is
    // destroyed, moved or assigned.
    std::optional<std::string_view> Text(std::size_t index) const&;

    // On a temporary table it does not compile (`LoadTextTable(file).Value().Text(0)`): the text would dangle. If the
    // temporary arrives through a `const TextTable&` the compiler no longer sees it, and the text dangles anyway.
    std::optional<std::string_view> Text(std::size_t index) const&& = delete;

    // The file's bytes of text i, never translated: what the client compares with what is typed, and what it sends.
    std::optional<std::string_view> Record(std::size_t index) const&;
    std::optional<std::string_view> Record(std::size_t index) const&& = delete;

private:
    TextTable(std::vector<char> decrypted, Core::TextEncoding encoding);

    // Only LoadTextTable builds a table. A moved-from table is valid but unspecified (empty in practice), and its
    // Text() does not read outside what it kept.
    friend GAME_API Core::Expected<TextTable, Data::DataError> LoadTextTable(std::span<const std::byte> file,
                                                                             Core::TextEncoding encoding);

    std::vector<char> m_records;
    struct Language
    {
        std::vector<std::string> texts;
        // Null for the originals. Shared so that growing the vector does not move its strings.
        std::shared_ptr<const I18n::Catalog> catalog;
        bool translated = false;
    };

    // The originals first, then each different language. Growing the outer vector does not move a language's strings.
    std::vector<Language> m_languages;
    std::size_t m_shown = 0;
};

// FileTooShort if `file` is shorter: the original would read anyway and leave whatever was in memory. A longer file's
// rest is ignored, like the original's fixed-size fread.
GAME_API Core::Expected<TextTable, Data::DataError>
LoadTextTable(std::span<const std::byte> file, Core::TextEncoding encoding = Core::TextEncoding::Windows1252);

[[nodiscard]] inline std::string_view TextOr(const TextTable& texts, std::size_t index, std::string_view fallback = {})
{
    return texts.Text(index).value_or(fallback);
}

// A text of a temporary table would dangle, as with Text().
std::string_view TextOr(const TextTable&& texts, std::size_t index, std::string_view fallback = {}) = delete;

// Record(), or `fallback`: for the texts that are rules.
[[nodiscard]] inline std::string_view RecordOr(const TextTable& texts, std::size_t index,
                                               std::string_view fallback = {})
{
    return texts.Record(index).value_or(fallback);
}

std::string_view RecordOr(const TextTable&& texts, std::size_t index, std::string_view fallback = {}) = delete;

// TranslationOf, or `original` without a table or without an entry.
[[nodiscard]] GAME_API std::string WordsIn(const TextTable* texts, std::string_view context, std::string_view original);

// A record's name as strcpy and sprintf("%s") read it: up to its '\0', inside the record.
[[nodiscard]] GAME_API std::string RecordName(std::span<const std::byte> record);
// The same name as UTF-8, to show it. The one above is what is typed and compared.
[[nodiscard]] GAME_API std::string RecordName(std::span<const std::byte> record, Core::TextEncoding encoding);
} // namespace Client::Tables

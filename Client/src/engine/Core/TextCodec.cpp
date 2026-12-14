#include "Core/TextCodec.h"

#include "Core/CodePageTables.h"
#include "Core/Expected.h"
#include "Core/Utf8.h"
#include "Core/Windows1252.h"
#include "Core/Windows1252BestFit.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Core
{
namespace
{
struct EncodingName
{
    TextEncoding encoding;
    std::string_view name;
};

constexpr std::array<EncodingName, 7> Names = {{
    {TextEncoding::Windows1252, "windows-1252"},
    {TextEncoding::Windows1250, "windows-1250"},
    {TextEncoding::Windows1251, "windows-1251"},
    {TextEncoding::Windows1253, "windows-1253"},
    {TextEncoding::Windows1254, "windows-1254"},
    {TextEncoding::Windows1257, "windows-1257"},
    {TextEncoding::Utf8, "utf-8"},
}};

constexpr std::string_view ReplacementCharacter = "\xef\xbf\xbd";

bool EqualsIgnoringAsciiCase(std::string_view left, std::string_view right)
{
    if (left.size() != right.size())
    {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index)
    {
        char a = left[index];
        char b = right[index];
        a = (a >= 'A' && a <= 'Z') ? static_cast<char>(a - 'A' + 'a') : a;
        b = (b >= 'A' && b <= 'Z') ? static_cast<char>(b - 'A' + 'a') : b;
        if (a != b)
        {
            return false;
        }
    }
    return true;
}

std::string_view AsText(std::span<const std::byte> bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

std::byte ToByte(std::uint8_t value)
{
    return static_cast<std::byte>(value);
}

// The bytes of an ill-formed sequence that one U+FFFD stands for (Unicode's "maximal subpart", as WHATWG decodes).
std::size_t MaximalSubpartLength(std::string_view text, std::size_t offset)
{
    const auto lead = static_cast<unsigned char>(text[offset]);
    std::size_t needed = 0;
    unsigned char lower = 0x80;
    unsigned char upper = 0xbf;
    if (lead >= 0xc2 && lead <= 0xdf)
    {
        needed = 1;
    }
    else if (lead >= 0xe0 && lead <= 0xef)
    {
        needed = 2;
        lower = lead == 0xe0 ? 0xa0 : 0x80;
        upper = lead == 0xed ? 0x9f : 0xbf;
    }
    else if (lead >= 0xf0 && lead <= 0xf4)
    {
        needed = 3;
        lower = lead == 0xf0 ? 0x90 : 0x80;
        upper = lead == 0xf4 ? 0x8f : 0xbf;
    }

    std::size_t length = 1;
    while (length <= needed && offset + length < text.size())
    {
        const auto next = static_cast<unsigned char>(text[offset + length]);
        if (next < lower || next > upper)
        {
            break;
        }
        lower = 0x80;
        upper = 0xbf;
        ++length;
    }
    return length;
}

void AppendCodePoint(std::string& text, char32_t codePoint)
{
    if (codePoint <= 0x7f)
    {
        text.push_back(static_cast<char>(codePoint));
        return;
    }
    if (codePoint <= 0x7ff)
    {
        text.push_back(static_cast<char>(0xc0 | (codePoint >> 6)));
        text.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
        return;
    }
    text.push_back(static_cast<char>(0xe0 | (codePoint >> 12)));
    text.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
    text.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
}

struct PageTables
{
    const std::array<char32_t, 256>& decode;
    const std::array<CodePages::EncodePair, 256>& encode;
};

// Windows-1252 is not here: it keeps the XP profile (decode table in Windows1252.h, best fit on encode).
std::optional<PageTables> TablesOf(TextEncoding encoding)
{
    switch (encoding)
    {
    case TextEncoding::Windows1250:
        return PageTables{CodePages::Windows1250Decode, CodePages::Windows1250Encode};
    case TextEncoding::Windows1251:
        return PageTables{CodePages::Windows1251Decode, CodePages::Windows1251Encode};
    case TextEncoding::Windows1253:
        return PageTables{CodePages::Windows1253Decode, CodePages::Windows1253Encode};
    case TextEncoding::Windows1254:
        return PageTables{CodePages::Windows1254Decode, CodePages::Windows1254Encode};
    case TextEncoding::Windows1257:
        return PageTables{CodePages::Windows1257Decode, CodePages::Windows1257Encode};
    case TextEncoding::Windows1252:
    case TextEncoding::Utf8:
        break;
    }
    return std::nullopt;
}

std::string DecodeWithTable(const std::array<char32_t, 256>& table, std::span<const std::byte> bytes)
{
    std::string utf8;
    for (const std::byte byte : bytes)
    {
        AppendCodePoint(utf8, table[std::to_integer<std::uint8_t>(byte)]);
    }
    return utf8;
}

// No best fit on these pages: a letter the page lacks is one '?', also outside the BMP (not UTF-16 here).
std::vector<std::uint8_t> TableBytes(const PageTables& tables, char32_t codePoint, std::size_t& replaced)
{
    const auto found =
        std::lower_bound(tables.encode.begin(), tables.encode.end(), codePoint,
                         [](const CodePages::EncodePair& pair, char32_t value) { return pair.codePoint < value; });
    if (found != tables.encode.end() && found->codePoint == codePoint)
    {
        return {found->byte};
    }
    ++replaced;
    return {static_cast<std::uint8_t>('?')};
}

std::string DecodeWindows1252Bytes(std::span<const std::byte> bytes)
{
    std::string utf8;
    for (const std::byte byte : bytes)
    {
        AppendCodePoint(utf8, Windows1252CodePoint(std::to_integer<std::uint8_t>(byte)));
    }
    return utf8;
}

std::string DecodeUtf8(std::string_view text)
{
    std::string decoded;
    std::size_t offset = 0;
    while (offset < text.size())
    {
        const std::size_t start = offset;
        if (ReadUtf8CodePoint(text, offset).has_value())
        {
            decoded.append(text.substr(start, offset - start));
            continue;
        }
        decoded.append(ReplacementCharacter);
        offset = start + MaximalSubpartLength(text, start);
    }
    return decoded;
}

// What EncodeWindows1252Xp always did: a BMP letter goes through the XP table, one outside the BMP goes as its
// surrogate pair, two code units that have no byte.
std::vector<std::uint8_t> Windows1252Bytes(char32_t codePoint, std::size_t& replaced)
{
    std::vector<char16_t> units;
    if (codePoint <= 0xffff)
    {
        units.push_back(static_cast<char16_t>(codePoint));
    }
    else
    {
        const char32_t supplementary = codePoint - 0x10000;
        units.push_back(static_cast<char16_t>(0xd800 + (supplementary >> 10)));
        units.push_back(static_cast<char16_t>(0xdc00 + (supplementary & 0x3ff)));
    }

    std::vector<std::uint8_t> bytes;
    for (const char16_t unit : units)
    {
        const std::uint8_t byte = Windows1252XpCodeUnit(unit);
        replaced += (byte == static_cast<std::uint8_t>('?') && unit != u'?') ? 1 : 0;
        bytes.push_back(byte);
    }
    return bytes;
}

std::vector<std::uint8_t> Utf8Bytes(std::string_view text)
{
    return {text.begin(), text.end()};
}

std::vector<std::uint8_t> LetterBytes(TextEncoding encoding, std::string_view letter, char32_t codePoint,
                                      std::size_t& replaced)
{
    if (encoding == TextEncoding::Utf8)
    {
        return Utf8Bytes(letter);
    }
    if (const auto tables = TablesOf(encoding); tables.has_value())
    {
        return TableBytes(*tables, codePoint, replaced);
    }
    return Windows1252Bytes(codePoint, replaced);
}

Expected<Encoded, std::string> EncodeText(TextEncoding encoding, std::string_view utf8, std::size_t maxBytes)
{
    Encoded encoded;
    std::size_t offset = 0;
    while (offset < utf8.size())
    {
        const std::size_t start = offset;
        const auto codePoint = ReadUtf8CodePoint(utf8, offset);
        if (!codePoint.has_value())
        {
            return Unexpected<std::string>("invalid UTF-8");
        }
        std::size_t replaced = 0;
        const std::vector<std::uint8_t> bytes =
            LetterBytes(encoding, utf8.substr(start, offset - start), *codePoint, replaced);
        if (bytes.size() > maxBytes - encoded.bytes.size())
        {
            encoded.cut = true;
            break;
        }
        for (const std::uint8_t byte : bytes)
        {
            encoded.bytes.push_back(ToByte(byte));
        }
        encoded.replaced += replaced;
    }
    return encoded;
}
} // namespace

std::optional<TextEncoding> TextEncodingNamed(std::string_view name)
{
    for (const EncodingName& entry : Names)
    {
        if (EqualsIgnoringAsciiCase(name, entry.name))
        {
            return entry.encoding;
        }
    }
    return std::nullopt;
}

std::string_view NameOf(TextEncoding encoding)
{
    for (const EncodingName& entry : Names)
    {
        if (entry.encoding == encoding)
        {
            return entry.name;
        }
    }
    return Names[0].name;
}

std::string Decode(TextEncoding encoding, std::span<const std::byte> bytes)
{
    if (encoding == TextEncoding::Utf8)
    {
        return DecodeUtf8(AsText(bytes));
    }
    if (const auto tables = TablesOf(encoding); tables.has_value())
    {
        return DecodeWithTable(tables->decode, bytes);
    }
    return DecodeWindows1252Bytes(bytes);
}

Expected<Encoded, std::string> Encode(TextEncoding encoding, std::string_view utf8, std::size_t maxBytes)
{
    return EncodeText(encoding, utf8, maxBytes);
}
} // namespace Client::Core

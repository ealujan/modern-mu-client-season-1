#include "ServerData/ServerScript.h"

#include "Core/Expected.h"
#include "Data/DataError.h"

#include <charconv>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::ServerData
{
namespace
{
constexpr unsigned char EndOfFile = 0xFF;
constexpr unsigned char TextEndOfFile = 0x1A;
constexpr unsigned char FirstHighByte = 0x80;
// GetToken's TempString and TokenString, with their terminating zero.
constexpr std::size_t TokenBuffer = 100;

bool IsSpace(unsigned char c)
{
    return c == ' ' || (c >= '\t' && c <= '\r');
}

bool IsDigit(unsigned char c)
{
    return c >= '0' && c <= '9';
}

bool IsAlpha(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

bool IsSymbol(unsigned char c)
{
    return c == '#' || c == ';' || c == ',' || c == '{' || c == '}';
}

bool IsNumberByte(unsigned char c)
{
    return IsDigit(c) || c == '.' || c == '-';
}

bool IsNameByte(unsigned char c)
{
    return IsAlpha(c) || IsDigit(c) || c == '.' || c == '_';
}

// _ftol's integer indefinite, what (int) of a float outside an int gives on the x87.
int TruncateAsTheServer(double value)
{
    constexpr int Indefinite = std::numeric_limits<int>::min();
    if (value > std::numeric_limits<float>::max() || value < -std::numeric_limits<float>::max())
    {
        return Indefinite;
    }
    const auto single = static_cast<float>(value);
    if (single >= static_cast<float>(std::numeric_limits<int>::max()) ||
        single < static_cast<float>(std::numeric_limits<int>::min()))
    {
        return Indefinite;
    }
    return static_cast<int>(single);
}

int NumberValue(std::string_view text)
{
    double value = 0.0;
    const std::from_chars_result parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} ? TruncateAsTheServer(value) : 0;
}

class Tokenizer
{
public:
    explicit Tokenizer(std::span<const std::byte> script) : m_script(script) {}

    Core::Expected<std::vector<ScriptToken>, Data::DataError> Run()
    {
        std::vector<ScriptToken> tokens;
        while (SkipSpaceAndComments())
        {
            std::optional<ScriptToken> token = Next();
            if (!token)
            {
                return Core::Unexpected(Data::DataError::InvalidData);
            }
            tokens.push_back(std::move(*token));
        }
        if (m_refused)
        {
            return Core::Unexpected(Data::DataError::InvalidData);
        }
        return tokens;
    }

private:
    [[nodiscard]] bool AtEnd() const
    {
        return m_at >= m_script.size();
    }

    [[nodiscard]] unsigned char Peek() const
    {
        return std::to_integer<unsigned char>(m_script[m_at]);
    }

    // False at the end of the file, or on a byte the server reads otherwise (m_refused).
    bool SkipSpaceAndComments()
    {
        while (!AtEnd())
        {
            const unsigned char c = Peek();
            if (c == '/')
            {
                if (m_at + 1 >= m_script.size() || std::to_integer<unsigned char>(m_script[m_at + 1]) != '/')
                {
                    return Refuse();
                }
                if (!SkipComment())
                {
                    return false;
                }
                continue;
            }
            if (!IsSpace(c))
            {
                return true;
            }
            ++m_at;
        }
        return false;
    }

    bool SkipComment()
    {
        while (!AtEnd() && Peek() != '\n')
        {
            if (Peek() == EndOfFile || Peek() == TextEndOfFile)
            {
                return Refuse();
            }
            ++m_at;
        }
        return true;
    }

    bool Refuse()
    {
        m_refused = true;
        return false;
    }

    std::optional<ScriptToken> Next()
    {
        const unsigned char c = Peek();
        if (IsSymbol(c))
        {
            ScriptToken token{ScriptTokenKind::Symbol, m_at, 1, 0, std::string(1, static_cast<char>(c))};
            ++m_at;
            return token;
        }
        if (IsNumberByte(c))
        {
            return NumberToken();
        }
        if (c == '"')
        {
            return QuotedName();
        }
        if (IsAlpha(c))
        {
            return Name();
        }
        return std::nullopt;
    }

    [[nodiscard]] std::string Text(std::size_t offset, std::size_t length) const
    {
        const std::span<const std::byte> bytes = m_script.subspan(offset, length);
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }

    std::optional<ScriptToken> NumberToken()
    {
        const std::size_t start = m_at;
        while (!AtEnd() && IsNumberByte(Peek()))
        {
            ++m_at;
        }
        const std::size_t length = m_at - start;
        if (length >= TokenBuffer)
        {
            return std::nullopt;
        }
        if (!AtEnd())
        {
            if (!IsLowByte(Peek()))
            {
                return std::nullopt;
            }
            ++m_at;
        }
        ScriptToken token{ScriptTokenKind::Number, start, length, 0, {}};
        token.number = NumberValue(Text(start, length));
        return token;
    }

    std::optional<ScriptToken> QuotedName()
    {
        const std::size_t start = m_at;
        ++m_at;
        while (!AtEnd() && Peek() != '"')
        {
            if (Peek() == EndOfFile || Peek() == TextEndOfFile)
            {
                return std::nullopt;
            }
            ++m_at;
        }
        if (AtEnd())
        {
            return std::nullopt;
        }
        ++m_at;
        const std::size_t length = m_at - start;
        if (length - 2 >= TokenBuffer)
        {
            return std::nullopt;
        }
        return ScriptToken{ScriptTokenKind::Name, start, length, 0, Text(start + 1, length - 2)};
    }

    std::optional<ScriptToken> Name()
    {
        const std::size_t start = m_at;
        while (!AtEnd() && IsNameByte(Peek()))
        {
            ++m_at;
        }
        const std::size_t length = m_at - start;
        if (length >= TokenBuffer || (!AtEnd() && !IsLowByte(Peek())))
        {
            return std::nullopt;
        }
        return ScriptToken{ScriptTokenKind::Name, start, length, 0, Text(start, length)};
    }

    // A byte the server's isdigit and isalnum can take, and that does not end its file.
    static bool IsLowByte(unsigned char c)
    {
        return c < FirstHighByte && c != TextEndOfFile;
    }

    std::span<const std::byte> m_script;
    std::size_t m_at = 0;
    bool m_refused = false;
};
} // namespace

Core::Expected<std::vector<ScriptToken>, Data::DataError> TokenizeServerScript(std::span<const std::byte> script)
{
    return Tokenizer(script).Run();
}
} // namespace Client::ServerData

#include "Crt/SprintfFormat.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Client::Crt
{
namespace
{
// output.c's character classes and states, as the table at 0x6bdb14 stores them (the class in the low nibble of the
// entry for character − 0x20, the next state in the high nibble of entry class · 8 + state). Read from the binary.
enum class CharClass : std::uint8_t
{
    Other,
    Percent,
    Dot,
    Star,
    Zero,
    Digit,
    Flag,
    Size,
    Type,
};

enum class State : std::uint8_t
{
    Normal,
    Percent,
    Flag,
    Width,
    Dot,
    Precision,
    Size,
    Type,
};

constexpr std::size_t StateCount = 8;
constexpr std::size_t ClassCount = 9;

// The high nibbles of 0x6bdb14 + class · 8 + state.
constexpr std::array<std::array<State, StateCount>, ClassCount> Transitions = {{
    {State::Normal, State::Normal, State::Normal, State::Normal, State::Normal, State::Normal, State::Normal,
     State::Normal},
    {State::Percent, State::Normal, State::Normal, State::Normal, State::Normal, State::Normal, State::Normal,
     State::Percent},
    {State::Normal, State::Dot, State::Dot, State::Dot, State::Normal, State::Normal, State::Normal, State::Normal},
    {State::Normal, State::Width, State::Width, State::Normal, State::Precision, State::Normal, State::Normal,
     State::Normal},
    {State::Normal, State::Flag, State::Flag, State::Width, State::Precision, State::Precision, State::Normal,
     State::Normal},
    {State::Normal, State::Width, State::Width, State::Width, State::Precision, State::Precision, State::Normal,
     State::Normal},
    {State::Normal, State::Flag, State::Flag, State::Normal, State::Normal, State::Normal, State::Normal,
     State::Normal},
    {State::Normal, State::Size, State::Size, State::Size, State::Size, State::Size, State::Size, State::Normal},
    {State::Normal, State::Type, State::Type, State::Type, State::Type, State::Type, State::Type, State::Normal},
}};

// The low nibbles of 0x6bdb14 + (character − 0x20); outside 0x20..0x78, Other (0x6a594f..0x6a5967).
CharClass ClassOf(char letter)
{
    switch (letter)
    {
    case ' ':
    case '#':
    case '+':
    case '-':
        return CharClass::Flag;
    case '%':
        return CharClass::Percent;
    case '*':
        return CharClass::Star;
    case '.':
        return CharClass::Dot;
    case '0':
        return CharClass::Zero;
    case 'F':
    case 'I':
    case 'L':
    case 'N':
    case 'h':
    case 'l':
    case 'w':
        return CharClass::Size;
    case 'B':
    case 'C':
    case 'E':
    case 'G':
    case 'S':
    case 'X':
    case 'Z':
    case 'c':
    case 'd':
    case 'e':
    case 'f':
    case 'g':
    case 'i':
    case 'n':
    case 'o':
    case 'p':
    case 's':
    case 'u':
    case 'x':
        return CharClass::Type;
    default:
        return letter >= '1' && letter <= '9' ? CharClass::Digit : CharClass::Other;
    }
}

constexpr int Decimal = 10;
constexpr std::uint32_t Octal = 8;
constexpr std::uint32_t Hexadecimal = 16;

// What a conversion collected since its '%'.
struct Spec
{
    std::size_t start = 0;
    bool left = false;
    bool sign = false;
    bool space = false;
    bool alternate = false;
    bool zero = false;
    bool shortSize = false;
    bool wideSize = false;
    int width = 0;
    int precision = -1;
};

std::string Digits(std::uint64_t number, std::uint32_t radix, int precision, bool upper)
{
    std::string reversed;
    const char* const digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    while (precision-- > 0 || number != 0)
    {
        reversed.push_back(digits[number % radix]);
        number /= radix;
    }
    return std::string(reversed.rbegin(), reversed.rend());
}

// output.c's ending: the width with spaces or zeros, the prefix (the sign or 0x) and the text.
void Pad(std::string& out, const Spec& spec, std::string_view prefix, std::string_view text)
{
    const int used = static_cast<int>(prefix.size() + text.size());
    const int padding = spec.width > used ? spec.width - used : 0;
    const auto count = static_cast<std::size_t>(padding);
    if (!spec.left && !spec.zero)
        out.append(count, ' ');
    out.append(prefix);
    if (spec.zero && !spec.left)
        out.append(count, '0');
    out.append(text);
    if (spec.left)
        out.append(count, ' ');
}

bool ConvertInteger(std::string& out, Spec spec, char type, std::uint64_t bits, const SprintfArgument* high)
{
    const bool isSigned = type == 'd' || type == 'i';
    if (spec.wideSize)
    {
        if (high == nullptr || high->IsText())
            return false;
        bits |= static_cast<std::uint64_t>(high->Bits()) << 32u;
    }
    if (spec.shortSize)
        bits = isSigned ? static_cast<std::uint64_t>(static_cast<std::uint32_t>(
                              static_cast<std::int32_t>(static_cast<std::int16_t>(bits & 0xffffu))))
                        : (bits & 0xffffu);
    std::uint32_t radix = static_cast<std::uint32_t>(Decimal);
    std::string prefix;
    if (type == 'o')
        radix = Octal;
    else if (type == 'x' || type == 'X')
    {
        radix = Hexadecimal;
        if (spec.alternate && bits != 0)
            prefix = type == 'x' ? "0x" : "0X";
    }
    bool negative = false;
    if (isSigned && (spec.wideSize ? static_cast<std::int64_t>(bits) < 0 : static_cast<std::int32_t>(bits) < 0))
    {
        negative = true;
        bits =
            spec.wideSize ? std::uint64_t{0} - bits : static_cast<std::uint32_t>(0u - static_cast<std::uint32_t>(bits));
    }
    if (spec.precision < 0)
        spec.precision = 1;
    else
        spec.zero = false;
    std::string text = Digits(bits, radix, spec.precision, type == 'X');
    if (type == 'o' && spec.alternate && (text.empty() || text.front() != '0'))
        text.insert(text.begin(), '0');
    if (isSigned)
    {
        if (negative)
            prefix = "-";
        else if (spec.sign)
            prefix = "+";
        else if (spec.space)
            prefix = " ";
    }
    Pad(out, spec, prefix, text);
    return true;
}

// false if MuRet leaves the conversion written (no argument, or one of the other kind).
bool Convert(std::string& out, Spec spec, char type, const SprintfArgument* argument, const SprintfArgument* high)
{
    if (argument == nullptr)
        return false;
    if (type == 's')
    {
        if (!argument->IsText())
            return false;
        std::string_view text = argument->Text();
        if (spec.precision >= 0 && text.size() > static_cast<std::size_t>(spec.precision))
            text = text.substr(0, static_cast<std::size_t>(spec.precision));
        Pad(out, spec, {}, text);
        return true;
    }
    if (argument->IsText())
        return false;
    const std::uint64_t bits = argument->Bits();
    if (type == 'c')
    {
        const std::array<char, 1> letter{static_cast<char>(bits & 0xffu)};
        Pad(out, spec, {}, std::string_view(letter.data(), letter.size()));
        return true;
    }
    return ConvertInteger(out, spec, type, bits, high);
}

bool IsSupportedType(char type)
{
    switch (type)
    {
    case 'c':
    case 'd':
    case 'i':
    case 'o':
    case 's':
    case 'u':
    case 'x':
    case 'X':
        return true;
    default:
        return false;
    }
}
struct SprintfOutput
{
    std::span<const SprintfArgument> arguments;
    std::string text;
    std::size_t next = 0;

    const SprintfArgument* Take()
    {
        return next < arguments.size() ? &arguments[next++] : nullptr;
    }
};

std::int32_t StarValue(const SprintfArgument* argument)
{
    return argument != nullptr && !argument->IsText() ? static_cast<std::int32_t>(argument->Bits()) : 0;
}

void SetTheFlag(Spec& spec, char letter)
{
    spec.left = spec.left || letter == '-';
    spec.sign = spec.sign || letter == '+';
    spec.space = spec.space || letter == ' ';
    spec.alternate = spec.alternate || letter == '#';
    spec.zero = spec.zero || letter == '0';
}

void ReadTheWidth(Spec& spec, char letter, SprintfOutput& output)
{
    if (letter != '*')
    {
        spec.width = spec.width * Decimal + (letter - '0');
        return;
    }
    const auto width = StarValue(output.Take());
    spec.left = spec.left || width < 0;
    spec.width = width < 0 ? -width : width;
}

void ReadThePrecision(Spec& spec, char letter, SprintfOutput& output)
{
    if (letter != '*')
    {
        spec.precision = spec.precision * Decimal + (letter - '0');
        return;
    }
    const auto precision = StarValue(output.Take());
    spec.precision = precision < 0 ? -1 : precision;
}

void ReadTheSize(Spec& spec, char letter, std::string_view format, std::size_t& i)
{
    spec.shortSize = spec.shortSize || letter == 'h';
    // VC6's _output takes I64 as one size modifier; its two DWORDs follow in low/high order.
    if (letter == 'I' && format.substr(i + 1, 2) == "64")
    {
        spec.wideSize = true;
        i += 2;
    }
}

void WriteTheType(SprintfOutput& output, const Spec& spec, char letter, std::string_view written)
{
    if (!IsSupportedType(letter))
    {
        output.text.append(written);
        return;
    }
    const std::size_t before = output.next;
    const SprintfArgument* argument = output.Take();
    const SprintfArgument* high = spec.wideSize && letter != 's' && letter != 'c' ? output.Take() : nullptr;
    if (!Convert(output.text, spec, letter, argument, high))
    {
        output.next = before;
        output.text.append(written);
    }
}
} // namespace

std::string FormatLikeSprintf(std::string_view format, std::span<const SprintfArgument> arguments)
{
    SprintfOutput output{.arguments = arguments, .text = {}, .next = 0};
    State state = State::Normal;
    Spec spec;
    for (std::size_t i = 0; i < format.size() && format[i] != '\0'; ++i)
    {
        const char letter = format[i];
        state = Transitions[static_cast<std::size_t>(ClassOf(letter))][static_cast<std::size_t>(state)];
        switch (state)
        {
        case State::Normal:
            output.text.push_back(letter);
            break;
        case State::Percent:
            spec = Spec{.start = i};
            break;
        case State::Flag:
            SetTheFlag(spec, letter);
            break;
        case State::Width:
            ReadTheWidth(spec, letter, output);
            break;
        case State::Dot:
            spec.precision = 0;
            break;
        case State::Precision:
            ReadThePrecision(spec, letter, output);
            break;
        case State::Size:
            ReadTheSize(spec, letter, format, i);
            break;
        case State::Type:
            WriteTheType(output, spec, letter, format.substr(spec.start, i + 1 - spec.start));
            break;
        }
    }
    return output.text;
}
} // namespace Client::Crt

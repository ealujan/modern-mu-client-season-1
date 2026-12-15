#include "Gui/Season1/UiImageShape.h"

#include "Gui/Season1/Season1Attributes.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string_view>
#include <system_error>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::size_t NineNumbers = 9;
constexpr std::string_view ScaleKeyword = "scale";
constexpr std::string_view ResizedWidthKeyword = "resized-width";
constexpr std::string_view ResizedHeightKeyword = "resized-height";
constexpr std::string_view UvHeightKeyword = "uv-height";
constexpr std::string_view ScreenKeyword = "screen";
constexpr std::string_view FrameKeyword = "frame";

UiImageShape FromNineNumbers(const std::vector<float>& values)
{
    UiImageShape shape;
    shape.scaleX = values[0];
    shape.scaleY = values[1];
    shape.textureWidth = values[2];
    shape.textureHeight = values[3];
    shape.resizedWidth = values[4] != 0.0f;
    shape.resizedHeight = values[5] != 0.0f;
    // -1 for none.
    if (values[6] >= 0.0f)
    {
        shape.frameTop = static_cast<int>(values[6]);
    }
    shape.frameLeft = static_cast<int>(values[7]);
    if (values[8] >= 0.0f)
    {
        shape.uvHeight = static_cast<int>(values[8]);
    }
    return shape;
}

// The next space-separated word of `text`, which it takes off.
std::string_view TakeWord(std::string_view& text)
{
    const std::size_t first = text.find_first_not_of(' ');
    if (first == std::string_view::npos)
    {
        text = {};
        return {};
    }
    text.remove_prefix(first);
    const std::size_t end = std::min(text.find(' '), text.size());
    const std::string_view word = text.substr(0, end);
    text.remove_prefix(end);
    return word;
}

std::optional<float> TakeNumber(std::string_view& text)
{
    const std::string_view word = TakeWord(text);
    float number = 0.0f;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), number);
    if (word.empty() || error != std::errc{} || end != word.data() + word.size())
    {
        return std::nullopt;
    }
    return number;
}

// One keyword and its numbers; false for one that is unknown, repeated or lacks its numbers.
bool TakeKeyword(std::string_view word, std::string_view& rest, UiImageShape& shape,
                 std::vector<std::string_view>& seen)
{
    if (std::ranges::find(seen, word) != seen.end())
    {
        return false;
    }
    seen.push_back(word);
    if (word == ScaleKeyword)
    {
        const std::optional<float> x = TakeNumber(rest);
        const std::optional<float> y = TakeNumber(rest);
        shape.scaleX = x.value_or(0.0f);
        shape.scaleY = y.value_or(0.0f);
        return x.has_value() && y.has_value();
    }
    if (word == UvHeightKeyword)
    {
        const std::optional<float> height = TakeNumber(rest);
        shape.uvHeight = static_cast<int>(height.value_or(0.0f));
        return height.has_value() && *height >= 0.0f;
    }
    if (word == FrameKeyword)
    {
        const std::optional<float> left = TakeNumber(rest);
        const std::optional<float> top = TakeNumber(rest);
        shape.frameLeft = static_cast<int>(left.value_or(0.0f));
        shape.frameTop = static_cast<int>(top.value_or(0.0f));
        return left.has_value() && top.has_value() && *left >= 0.0f && *top >= 0.0f;
    }
    if (word == ResizedWidthKeyword)
    {
        shape.resizedWidth = true;
        return true;
    }
    if (word == ResizedHeightKeyword)
    {
        shape.resizedHeight = true;
        return true;
    }
    if (word == ScreenKeyword)
    {
        shape.screen = true;
        return true;
    }
    return false;
}
} // namespace

std::optional<UiImageShape> ParseUiImageShape(std::string_view text)
{
    if (const std::vector<float> numbers = NumbersOf(text); numbers.size() == NineNumbers)
    {
        return FromNineNumbers(numbers);
    }
    UiImageShape shape;
    std::vector<std::string_view> seen;
    for (std::string_view word = TakeWord(text); !word.empty(); word = TakeWord(text))
    {
        if (!TakeKeyword(word, text, shape, seen))
        {
            return std::nullopt;
        }
    }
    return shape;
}
} // namespace Client::Gui

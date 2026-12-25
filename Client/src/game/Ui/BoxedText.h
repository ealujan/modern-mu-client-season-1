#pragma once

#include <cstdint>
#include <string>

namespace Client::Ui
{
// A text the game draws in a box (0x5542f0): `boxed` says it goes out in `width` columns from `column` (a centered
// one has the column the game measured, the others the measure of the text against the box) and not as it is.
struct BoxedText
{
    std::string text;
    bool boxed = false;
    std::int32_t column = 0;
    std::int32_t width = 0;
};
} // namespace Client::Ui

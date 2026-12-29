#pragma once

#include "Core/Letters.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <string>
#include <string_view>

namespace Client::Core
{
// One of the original's char buffers with room for `Size` letters and not bytes, whatever the text's encoding
// (Core/Letters.h): what fits in it, and where a text that runs past its part goes on in the next one, are the
// original's. A place without a letter is its '\0'.
template <std::size_t Size> class LetterBuffer
{
public:
    // strcpy to the place `at`: the text and a '\0' after it. It fits: at + LettersIn(text) < Size.
    void Put(std::size_t at, std::string_view text)
    {
        assert(at + LettersIn(text) < Size);
        for (std::size_t from = 0; from < text.size() && at + 1 < Size; ++at)
        {
            const std::size_t end = LetterEnd(text, from);
            m_letters[at] = {};
            std::ranges::copy(text.substr(from, end - from), m_letters[at].begin());
            from = end;
        }
        m_letters[at] = {};
    }

    // From the place `at` to the first '\0', which another text may have written, or to the end.
    [[nodiscard]] std::string TextFrom(std::size_t at) const
    {
        std::string text;
        for (; at < Size && m_letters[at].front() != '\0'; ++at)
        {
            const Letter& letter = m_letters[at];
            text.append(letter.begin(), std::ranges::find(letter, '\0'));
        }
        return text;
    }

    void Clear()
    {
        m_letters = {};
    }

    bool operator==(const LetterBuffer&) const = default;

private:
    // UTF-8's longest, with zeros after a shorter one.
    using Letter = std::array<char, 4>;
    std::array<Letter, Size> m_letters{};
};
} // namespace Client::Core

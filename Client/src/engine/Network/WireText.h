#pragma once

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "EngineApi.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Network
{
// A text as the wire carries it: bytes in the server's encoding. It does not convert to a string, so that whoever takes
// one says whether it wants the bytes (to compare, sort, limit or send) or the letters (to show).
class WireText
{
public:
    WireText() = default;
    explicit WireText(std::string bytes) : m_bytes(std::move(bytes)) {}

    [[nodiscard]] const std::string& Bytes() const
    {
        return m_bytes;
    }
    // To UTF-8.
    [[nodiscard]] ENGINE_API std::string Shown(Core::TextEncoding encoding) const;

    friend bool operator==(const WireText&, const WireText&) = default;

private:
    std::string m_bytes;
};

// A letter the page does not have goes as '?', and the text stops before the first letter that does not fit in
// `maxBytes`. Fails only for invalid UTF-8.
[[nodiscard]] ENGINE_API Core::Expected<WireText, std::string>
ToWire(std::string_view utf8, Core::TextEncoding encoding, std::size_t maxBytes);
} // namespace Client::Network

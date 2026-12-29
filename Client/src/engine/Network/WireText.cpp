#include "Network/WireText.h"

#include "Core/Expected.h"
#include "Core/TextCodec.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Network
{
std::string WireText::Shown(Core::TextEncoding encoding) const
{
    return Core::Decode(encoding, std::as_bytes(std::span(m_bytes)));
}

Core::Expected<WireText, std::string> ToWire(std::string_view utf8, Core::TextEncoding encoding, std::size_t maxBytes)
{
    Core::Expected<Core::Encoded, std::string> encoded = Core::Encode(encoding, utf8, maxBytes);
    if (!encoded.HasValue())
        return Core::Unexpected(std::move(encoded).Error());
    std::string bytes;
    bytes.reserve(encoded.Value().bytes.size());
    for (const std::byte value : encoded.Value().bytes)
        bytes.push_back(std::to_integer<char>(value));
    return WireText(std::move(bytes));
}
} // namespace Client::Network

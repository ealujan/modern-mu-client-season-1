#include "Protocol/Chat/ChatSend.h"

#include "Core/CStrings.h"
#include "Network/WireText.h"
#include "Network/Packet.h"
#include "Network/PacketWriter.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Opcodes.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace Client::Protocol::Chat
{
namespace
{
// The text as the original copies it: ChatTextBytes of it, with the '\0' if it fits.
Outgoing WriteSaid(Network::Opcode opcode, std::span<const std::byte, ChatNameSize> name, std::string_view text)
{
    std::string said(Core::UpToNul(text));
    said.push_back('\0');
    said.resize(ChatTextBytes(text));
    return Xor32C1(Network::PacketWriter::C1(opcode).PutBytes(name).PutBytes(std::as_bytes(std::span(said))));
}
} // namespace

std::size_t ChatTextBytes(std::string_view text)
{
    const std::size_t length = std::min(text.find('\0'), text.size());
    return std::min(length + 1, ChatTextLimit);
}

Outgoing WriteChat(std::span<const std::byte, ChatNameSize> name, const Network::WireText& text)
{
    return WriteSaid(ChatOpcode, name, text.Bytes());
}

Outgoing WriteWhisper(std::span<const std::byte, ChatNameSize> target, const Network::WireText& text)
{
    return WriteSaid(WhisperOpcode, target, text.Bytes());
}
} // namespace Client::Protocol::Chat

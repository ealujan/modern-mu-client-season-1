#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/WireText.h"
#include "Network/Packet.h"
#include "Network/ProtocolError.h"

#include <cstdint>
#include <optional>
#include <string>

// The F1 03, 04, 05 and 12 the dispatcher (0x4e2b10) still reads: each one only writes the session's state
// [0x57678c0] with a value nothing else gives it, and two of them keep a text. The 1.02 client has no page that asks
// for them and its GameServer sends none (the reconstructed protocol.cpp sends only the F1 00, 01 and 02): they are
// ported as the original has them, and only a server that sends them shows it. Their names are inferred from their
// shape (result codes, a text of 30 bytes and one of 10, a password's length): the replies to creating an account, to
// asking for a password's question, to answering it and to changing the password; the binary only has the codes. None
// looks at the encryption.
// Contract: Client/docs/research/04-protocolo.md, "Las respuestas de la cuenta".
namespace Client::Protocol::Session
{
struct AccountReply
{
    // What [0x57678c0] takes. No value with a result that has no case: the dispatcher writes nothing.
    std::optional<std::uint8_t> state;
    // The decoded text of an F1 03 or an F1 04 with result 1.
    std::optional<Network::WireText> text;

    friend bool operator==(const AccountReply&, const AccountReply&) = default;
};

// F1 12 (0x4e2d9c): C1 05 F1 12 and the result at pkt[4]: 0 gives 0x0c, 1 gives 0x0b and 2 gives 0x0d.
[[nodiscard]] GAME_API Core::Expected<AccountReply, Network::ProtocolError>
ReadAccountCreationResult(const Network::Packet& packet);

// F1 03 (0x4e2df4): the result at pkt[4]. 0 gives 0x3f. 1 gives 0x3e and the text: the 30 bytes at pkt[5] with the XOR
// of FC CF AB by their place % 3 (0x6c82e4), copied to 0x57677e4 up to their first 0 with a strlen that does not stop
// at the 30: without a 0 among them it goes on with the bytes that follow, as they came. Here it stops at the packet's
// end; the original goes on with what its buffer has.
[[nodiscard]] GAME_API Core::Expected<AccountReply, Network::ProtocolError>
ReadPasswordQuestion(const Network::Packet& packet);

// F1 04 (0x4e2e74, by the table of 0x4e5fd8): 0 gives 0x41, 2 gives 0x42 and 3 gives 0x43. 1 gives 0x40 and the text:
// the 10 bytes at pkt[5], decoded and copied to 0x57635b0 like the F1 03's.
[[nodiscard]] GAME_API Core::Expected<AccountReply, Network::ProtocolError>
ReadPasswordAnswer(const Network::Packet& packet);

// F1 05 (0x4e2f24, by the table of 0x4e5fe8): 1 gives 0x44, 0 gives 0x45, 2 gives 0x46 and 3 gives 0x47.
[[nodiscard]] GAME_API Core::Expected<AccountReply, Network::ProtocolError>
ReadPasswordChangeResult(const Network::Packet& packet);
} // namespace Client::Protocol::Session

#pragma once

#include "Core/Log.h"
#include "GameApi.h"
#include "Network/Packet.h"

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>

// The dispatch of incoming packets: a table from opcode to handler, with a second level by subcode, instead of
// 0x4e2b10's 10.5 KB switch (04-protocolo.md, "El dispatcher 0x4e2b10"; CL4.2). The original has three levels: the
// opcode, pkt[3] for F1 (and for F3 and F4, pkt[3] in a C1 and pkt[4] in a C2), and pkt[4] below. Here there are two:
// the subcode is the byte after the opcode in any type, and the handler reads the third (as ReadLoginResult does). What
// has no handler gives Unknown, with one warning line per opcode, or opcode and subcode, the first time, without the
// packet's bytes; the original drops it in the default 0x4E5B4A silently. Malformed is not logged: the caller notes it.
//
// An F1 arriving as C2 (it does not happen today): the original reads the subcode at pkt[3], which in a C2 is the
// opcode again; here it comes from pkt[4]. One Dispatcher per server (CL4.3): opcode 00 is the hello in the
// ConnectServer and the chat in the GameServer. Protocol knows nothing of the obfuscation, so 0x4e2b10's fourth
// argument (FoxAnti's flag) is not here.
namespace Client::Session
{
// What a handler receives: the whole C1/C2, with its header, already decrypted and translated.
using Handler = std::function<void(const Network::Packet& packet)>;

enum class DispatchResult : std::uint8_t
{
    Handled,
    Unknown,   // no handler: the warning is logged the first time
    Malformed, // a C3/C4, or an opcode with subcodes in a packet that ends at the opcode; the caller logs it
               // (not the dispatcher)
};

class GAME_API Dispatcher
{
public:
    // `log` must outlive the Dispatcher.
    explicit Dispatcher(Core::Log& log);
    // A handler for the whole opcode. false if one was there (for the opcode or its subcodes): it is not replaced,
    // since registering twice is the table builder's mistake. Also false, registering nothing, if `handler` is empty.
    [[nodiscard]] bool On(Network::Opcode opcode, Handler handler);
    // A handler for the opcode and the byte after it. false if one was there for both, or one for the whole opcode, or
    // if `handler` is empty.
    [[nodiscard]] bool On(Network::Opcode opcode, Network::Subcode subcode, Handler handler);
    // Calls the packet's handler, if it has one.
    DispatchResult Dispatch(const Network::Packet& packet);

private:
    // One per byte value: every possible opcode and subcode.
    static constexpr std::size_t ByteValues = 256;

    // What is registered for an opcode: a handler for the whole opcode, or one per subcode, never both. One in
    // m_opcodes has one of the two.
    struct OpcodeHandlers
    {
        Handler whole;
        std::map<std::uint8_t, Handler> bySubcode;
        // The subcodes without a handler already warned about.
        std::bitset<ByteValues> warnedSubcodes;
    };

    DispatchResult DispatchBySubcode(std::uint8_t opcode, OpcodeHandlers& handlers, const Network::Packet& packet);

    Core::Log& m_log;
    std::map<std::uint8_t, OpcodeHandlers> m_opcodes;
    // The opcodes without a handler already warned about.
    std::bitset<ByteValues> m_warnedOpcodes;
};
} // namespace Client::Session

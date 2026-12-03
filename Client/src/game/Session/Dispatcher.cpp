#include "Session/Dispatcher.h"

#include "Core/Log.h"
#include "Network/Packet.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace Client::Session
{
Dispatcher::Dispatcher(Core::Log& log) : m_log(log) {}

bool Dispatcher::On(Network::Opcode opcode, Handler handler)
{
    const std::uint8_t head = Network::ByteOf(opcode);
    if (!handler || m_opcodes.contains(head))
    {
        return false;
    }
    m_opcodes[head].whole = std::move(handler);
    return true;
}

bool Dispatcher::On(Network::Opcode opcode, Network::Subcode subcode, Handler handler)
{
    if (!handler)
    {
        return false;
    }
    const std::uint8_t head = Network::ByteOf(opcode);
    const std::uint8_t sub = Network::ByteOf(subcode);
    const auto registered = m_opcodes.find(head);
    if (registered != m_opcodes.end() && (registered->second.whole || registered->second.bySubcode.contains(sub)))
    {
        return false;
    }
    m_opcodes[head].bySubcode.emplace(sub, std::move(handler));
    return true;
}

DispatchResult Dispatcher::Dispatch(const Network::Packet& packet)
{
    // std::nullopt in a C3/C4: its opcode travels encrypted, and the Connection decrypts it first.
    const std::optional<Network::Opcode> read = packet.Opcode();
    if (!read)
    {
        return DispatchResult::Malformed;
    }
    const std::uint8_t opcode = Network::ByteOf(*read);
    const auto registered = m_opcodes.find(opcode);
    if (registered == m_opcodes.end())
    {
        if (!m_warnedOpcodes.test(opcode))
        {
            m_warnedOpcodes.set(opcode);
            m_log.Warning("un paquete con el opcode {:02X} no tiene handler: se descarta, y este aviso no se repite",
                          opcode);
        }
        return DispatchResult::Unknown;
    }
    if (registered->second.whole)
    {
        registered->second.whole(packet);
        return DispatchResult::Handled;
    }
    return DispatchBySubcode(opcode, registered->second, packet);
}

DispatchResult Dispatcher::DispatchBySubcode(std::uint8_t opcode, OpcodeHandlers& handlers,
                                             const Network::Packet& packet)
{
    // The subcode is the byte after the opcode: pkt[3] in a C1, pkt[4] in a C2.
    const std::span<const std::byte> bytes = packet.Bytes();
    const std::size_t subcodeAt = Network::MinPacketSize(packet.Type());
    if (bytes.size() <= subcodeAt)
    {
        return DispatchResult::Malformed;
    }
    const auto subcode = std::to_integer<std::uint8_t>(bytes[subcodeAt]);
    const auto registered = handlers.bySubcode.find(subcode);
    if (registered == handlers.bySubcode.end())
    {
        if (!handlers.warnedSubcodes.test(subcode))
        {
            handlers.warnedSubcodes.set(subcode);
            m_log.Warning("un paquete con el opcode {:02X} y el subcódigo {:02X} no tiene handler: se descarta, y "
                          "este aviso no se repite",
                          opcode, subcode);
        }
        return DispatchResult::Unknown;
    }
    registered->second(packet);
    return DispatchResult::Handled;
}
} // namespace Client::Session

#include "Ui/WindowSends.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Protocol/Outgoing.h"
#include "Ui/GameUiContext.h"

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Ui
{
namespace
{
constexpr std::uint32_t C3SendRandoms = 2;
} // namespace

Core::Expected<void, std::string> SendThrough(const PacketSender& send, Protocol::Outgoing packet,
                                              std::string_view what)
{
    if (!send)
        return Core::Unexpected(std::format("{} sin la sesión", what));
    return send(std::move(packet));
}

Core::Expected<void, std::string> SendToTheNpcWindow(const GameUiContext& context, Protocol::Outgoing packet,
                                                     std::string_view what)
{
    return SendThrough(context.sendNpcWindow, std::move(packet), what);
}

Core::Expected<void, std::string> SendInC3(const GameUiContext& context, Protocol::Outgoing packet,
                                           std::string_view what)
{
    context.random.Discard(C3SendRandoms);
    return SendToTheNpcWindow(context, std::move(packet), what);
}
} // namespace Client::Ui

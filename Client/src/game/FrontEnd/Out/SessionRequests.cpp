#include "FrontEnd/Out/SessionRequests.h"

#include "Core/Log.h"
#include "Core/Wipe.h"
#include "FrontEnd/Credentials.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "FrontEnd/SessionWarnings.h"
#include "Kernel/TickCount.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/FrontEnd/CharacterCreate.h"
#include "Protocol/FrontEnd/CharacterDelete.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterName.h"
#include "Protocol/FrontEnd/CharacterSelect.h"
#include "Protocol/Session/Login.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Session/ServerList.h"
#include "FrontEnd/SessionState.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace Client::FrontEnd::Out
{
// 0x645e10 sends the F4 03 with the button's code and closes the list; the log does not say which.
void ChooseServer(std::uint16_t code, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::ChoosingServer)
    {
        session.Log().Warning("se ignora la elección de un servidor: {}", NotAwaited);
        return;
    }
    session.Log().Info("se elige un servidor: se pide su dirección");
    flow.chosenServer = code;
    session.Send(Protocol::Session::WriteServerSelect(code));
    session.SetState(FrontEnd::SessionState::WaitingServerAddress);
}

namespace
{
// The tick is GetTickCount's in the original (0x641bf0): the loop clock's now. Neither the account nor the password
// goes to the log, even when they do not fit.
void SendTheLogin(const Credentials& credentials, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::WaitingCredentials)
    {
        session.Log().Warning("se ignoran la cuenta y la clave: {}", NotAwaitedPlural);
        return;
    }
    // 0x641caf: only with [0x57678c0] at 2, and an F1 03, 04, 05 or 12 leaves another value there.
    if (flow.accountReplyState)
    {
        session.Log().Warning("the account and the password are ignored: an account reply left the session state at "
                              "{:#04x} (0x641caf)",
                              *flow.accountReplyState);
        return;
    }
    // A periodic send may have closed the GS in this frame's Poll; its Closed is dispatched in the next one, so the
    // state and the result are kept until then.
    if (!session.IsOpen())
    {
        session.Log().Warning("se ignoran la cuenta y la clave: el GameServer ya no está conectado");
        return;
    }
    const Protocol::Session::LoginRequest request{credentials.account, credentials.password,
                                                  Kernel::TickCountMs(session.Now()), session.Build()};
    auto login = Protocol::Session::WriteLoginRequest(request);
    if (!login.HasValue())
    {
        session.Log().Error("no se puede escribir el login: la cuenta o la clave pasan de {} bytes",
                            Protocol::Session::CredentialSize);
        session.Fail(FrontEnd::SessionFailure::CredentialsTooLong);
        return;
    }
    session.Log().Info("se manda el login");
    flow.loginResult.reset();
    // 0x641cf5..0x641d22: [0x5767928] at 1 and the account in 0x576792c.
    flow.loginSent = true;
    flow.account = credentials.account;
    session.Send(std::move(login).Value());
    session.SetState(FrontEnd::SessionState::WaitingLoginResult);
}
} // namespace

// The password is wiped on every way out, so no copy of it outlives the request.
void SubmitCredentials(Credentials&& credentials, LoginFlow& flow, ISessionLink& session)
{
    SendTheLogin(credentials, flow, session);
    Core::Wipe(credentials.password);
}

// 0x634c60 moves to scene 4 and sends the F3 00 in the same step (0x634dce, 0x634e0e): the selection scene calls it on
// entering.
void RequestCharacterList(ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::LoggedIn)
    {
        session.Log().Warning("se ignora el pedido de la lista de personajes: {}", NotAwaitedMasculine);
        return;
    }
    session.Log().Info("se pide la lista de personajes");
    session.Send(Protocol::FrontEnd::WriteCharacterListRequest());
    session.SetState(FrontEnd::SessionState::WaitingCharacterList);
}

void ChooseCharacter(std::optional<std::uint8_t> slot, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::ChoosingCharacter)
    {
        session.Log().Warning("se ignora la elección de un personaje: {}", NotAwaited);
        return;
    }
    flow.chosenSlot = slot;
    if (ChosenCharacter(flow) == nullptr)
    {
        flow.chosenSlot.reset();
    }
}

// 0x636290 sends the F3 03 in scene 5's first step and logs the slot and the name; here, the slot: the name is the
// player's.
void EnterWorld(const LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::ChoosingCharacter)
    {
        session.Log().Warning("se ignora la entrada al mundo: {}", NotAwaited);
        return;
    }
    const Protocol::FrontEnd::CharacterEntry* chosen = ChosenCharacter(flow);
    if (chosen == nullptr)
    {
        session.Log().Warning("no se entra al mundo: no hay un personaje elegido");
        return;
    }
    session.Log().Info("se entra al mundo con el personaje del lugar {}", chosen->slot);
    session.Send(Protocol::FrontEnd::WriteCharacterSelect(chosen->name));
    session.SetState(FrontEnd::SessionState::EnteringWorld);
}

// 0x63d990 sends the F3 01 after its name checks, which are the window's: here only the packet fit is checked. The name
// is the player's and stays out of the log.
void CreateCharacter(std::string_view name, std::uint8_t characterClass, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::ChoosingCharacter)
    {
        session.Log().Warning("se ignora el pedido de crear un personaje: {}", NotAwaitedMasculine);
        return;
    }
    const std::optional<std::array<std::byte, Protocol::FrontEnd::NameSize>> bytes =
        Protocol::FrontEnd::NameFromText(name);
    if (!bytes)
    {
        session.Log().Warning("no se crea el personaje: el nombre no entra en 10 bytes");
        return;
    }
    session.Log().Info("se pide crear un personaje de la clase {}", characterClass);
    session.Send(Protocol::FrontEnd::WriteCharacterCreate(*bytes, characterClass));
    flow.createResult.reset();
    session.SetState(FrontEnd::SessionState::WaitingCreateResult);
}

// 0x643740 sends the F3 02 with the chosen one's name and the window's field. The code is like the password: unlogged.
void DeleteCharacter(std::span<const std::byte, Protocol::FrontEnd::DeleteCodeSize> code, LoginFlow& flow,
                     ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::ChoosingCharacter)
    {
        session.Log().Warning("se ignora el pedido de borrar un personaje: {}", NotAwaitedMasculine);
        return;
    }
    const Protocol::FrontEnd::CharacterEntry* chosen = ChosenCharacter(flow);
    if (chosen == nullptr)
    {
        session.Log().Warning("no se borra un personaje: no hay uno elegido");
        return;
    }
    session.Log().Info("se pide borrar el personaje del lugar {}", chosen->slot);
    session.Send(Protocol::FrontEnd::WriteCharacterDelete(chosen->name, code));
    flow.deletingSlot = chosen->slot;
    flow.deleteResult.reset();
    session.SetState(FrontEnd::SessionState::WaitingDeleteResult);
}

void RequestLogout(std::uint8_t kind, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::ChoosingCharacter &&
        session.State() != FrontEnd::SessionState::InWorld)
    {
        session.Log().Warning("se ignora el pedido de salida (F1 02 con {}): no hay un GameServer que lo espere", kind);
        return;
    }
    session.Log().Info("se pide la salida al GameServer (F1 02 con {})", kind);
    session.Send(Protocol::Session::WriteLogoutRequest(kind));
}

void ResendServerListRequest(const Kernel::IPacketSender& gameServer, Core::Log& log)
{
    log.Info("el 00 llegó en el login: se pide la lista de servidores por el GameServer");
    static_cast<void>(gameServer.Send(Protocol::Session::WriteServerListRequest()));
}
} // namespace Client::FrontEnd::Out

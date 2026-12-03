#include "FrontEnd/Out/SessionRequests.h"

#include "Core/Log.h"
#include "FrontEnd/Credentials.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "FrontEnd/SessionWarnings.h"
#include "Kernel/FaithfulPacer.h"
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
// 0x645e10 manda el F4 03 con el código del botón y cierra la lista; el log no dice cuál.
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

// El tick es el de GetTickCount en el original (0x641bf0): el del reloj del bucle en este momento.
// Ni la cuenta ni la clave van al log, tampoco cuando no entran.
void SubmitCredentials(const Credentials& credentials, LoginFlow& flow, ISessionLink& session)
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
    // Un envío periódico puede haber cerrado el GS en el Poll de este mismo frame.
    // Su Closed se despacha en el siguiente: hasta entonces se conservan estado y resultado.
    if (!session.IsOpen())
    {
        session.Log().Warning("se ignoran la cuenta y la clave: el GameServer ya no está conectado");
        return;
    }
    const Protocol::Session::LoginRequest request{credentials.account, credentials.password,
                                                  Kernel::TickCountMs(session.Now())};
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
    // 0x641cf5..0x641d22: [0x5767928] en 1 y la cuenta en 0x576792c.
    flow.loginSent = true;
    flow.account = credentials.account;
    session.Send(std::move(login).Value());
    session.SetState(FrontEnd::SessionState::WaitingLoginResult);
}

// 0x634c60 pasa a la escena 4 y manda el F3 00 en el mismo paso (0x634dce, 0x634e0e): quien llama
// es la escena de la selección, al entrar.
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

// 0x636290 manda el F3 03 en el primer paso de la escena 5 y loguea el lugar y el nombre; acá, el
// lugar: el nombre es del jugador.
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

// 0x63d990 manda el F3 01 después de sus chequeos del nombre, que son de la ventana: acá solo se mira
// que entre en el paquete. El nombre es del jugador y no va al log.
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

// 0x643740 manda el F3 02 con el nombre del elegido y el campo de la ventana. El código es como la
// clave: no va al log.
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

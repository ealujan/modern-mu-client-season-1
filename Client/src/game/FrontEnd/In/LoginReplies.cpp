#include "FrontEnd/In/LoginReplies.h"

#include "Core/Expected.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "FrontEnd/SessionWarnings.h"
#include "Kernel/FaithfulPacer.h"
#include "Network/Packet.h"
#include "Network/PacketFields.h"
#include "Network/ProtocolError.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Session/AccountReplies.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/Hello.h"
#include "Protocol/Session/Login.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Session/MainCheck.h"
#include "Protocol/Session/MapServerMove.h"
#include "FrontEnd/ServerAddress.h"
#include "FrontEnd/SessionState.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::FrontEnd::In
{
namespace
{
// La versión del saludo como texto para el log: viene del servidor, y un byte que no se ve (un \0,
// un salto de línea) sale como '?', así la línea sigue siendo una.
std::string VersionText(const std::array<char, Protocol::Session::VersionSize>& version)
{
    std::string text(version.begin(), version.end());
    std::ranges::replace_if(text, [](char value) { return value < ' ' || value > '~'; }, '?');
    return text;
}

// 0x4aec13..0x4aec8d: CreateFileA para leer, GetFileSize y un ReadFile del archivo entero. Vacío si no
// se abre (el CreateFileA que falla en 0x4aec26: tampoco abre una carpeta) o no se lee entero.
std::optional<std::vector<std::byte>> ReadWholeFile(const std::filesystem::path& path)
{
    std::error_code error;
    if (path.empty() || !std::filesystem::is_regular_file(path, error))
    {
        return std::nullopt;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        return std::nullopt;
    }
    const std::vector<char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (file.bad())
    {
        return std::nullopt;
    }
    std::vector<std::byte> image(bytes.size());
    std::ranges::transform(bytes, image.begin(), [](char byte) { return static_cast<std::byte>(byte); });
    return image;
}

// 0x4c1e2c..0x4c1e59: sin mirar el resultado, la versión ni el estado, la clave del jugador (0x57678bc), 0x412bb0 y
// 0x447ae0. 0x412bb0 sale sin nada si no hay un B1 00 pendiente; con uno, 0x510f70(−1) y 0x4c2480 (el mundo, con sus
// dos C1 03 31) y el B1 01 con la cuenta, el nombre del elegido (+0xc del objeto de 0x6eed7c, o "" de 0x6b85ec), los
// códigos y el tick, cifrado como C3. 0x447ae0 vacía las 2000 entradas de la caché de las marcas de los gremios
// (0x787aa48, de a 0x58) y +4 de 0x723c58, conservando los nombres y las marcas.
void OnGameHelloAfterLogin(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    // 0x4c1e2c: este camino no lee ni el resultado ni la versión, sólo pkt[5..6].
    const auto bytes = packet.Bytes();
    if (bytes.size() < 7)
    {
        session.Log().Warning("se ignora el saludo del GameServer (F1 00): {}", Unreadable);
        return;
    }
    flow.playerIndex = static_cast<std::uint16_t>((std::to_integer<std::uint16_t>(bytes[5]) << 8u) |
                                                  std::to_integer<std::uint16_t>(bytes[6]));
    if (!flow.mapServerMove)
    {
        static_cast<void>(session.Apply(WorldStep::ResetGuildTable));
        return;
    }
    const Protocol::FrontEnd::CharacterEntry* chosen = ChosenCharacter(flow);
    const std::string name = chosen != nullptr ? Network::TextField(chosen->name) : std::string{};
    if (!session.Apply(WorldStep::JoinTheMapServer))
        return;
    // 0x4133cb: el reloj se lee después del reseteo y sus dos cierres, antes del relleno y el serial.
    auto auth = Protocol::Session::WriteMapServerAuth(
        Protocol::Session::MapServerAuth{.account = flow.account,
                                         .character = name,
                                         .codes = flow.mapServerMove->codes,
                                         .tick = Kernel::TickCountMs(session.Now())});
    if (!auth.HasValue())
    {
        session.Log().Error("no se puede escribir el B1 01: la cuenta pasa de 10 bytes");
        session.Fail(FrontEnd::SessionFailure::CredentialsTooLong);
        return;
    }
    if (!session.Apply(WorldStep::PrepareTheMapServerLogin))
        return;
    session.Log().Info("el GameServer nuevo saludó: se le presenta el personaje (B1 01)");
    session.Send(std::move(auth).Value());
    if (!session.Apply(WorldStep::ResetGuildTable))
        return;
    session.SetState(FrontEnd::SessionState::EnteringWorld);
}

void ReturnToServerList(bool encrypted, LoginFlow& flow, ISessionLink& session)
{
    // 0x4c275c: en escena 5 la limpieza precede incluso al rechazo por falta de cifrado.
    if (!session.Apply(WorldStep::CleanUpForTheServerList))
        return;
    if (!encrypted)
    {
        session.Log().Warning(
            "la orden de volver a los servidores (F1 02 con 2) no llegó cifrada: se avisa al GameServer");
        session.Send(Protocol::Session::WriteClearLogoutReport());
        return;
    }
    // 0x4c2f0a: cierre explícito, sin procesar el Closed ni otros paquetes del mismo lote.
    session.Close();
    if (!session.Apply(WorldStep::ReturnToServerList))
        return;
    flow.characters.reset();
    flow.chosenSlot.reset();
    flow.createResult.reset();
    flow.deleteResult.reset();
    flow.deletingSlot.reset();
    flow.loginResult.reset();
    session.SetState(FrontEnd::SessionState::Idle); // 0x4c2f40: estado 0; LoginScene::Enter inicia la conexión al CS.
    session.Log().Info(
        "el GameServer ordenó volver a los servidores (F1 02 con 2): se cierra el GS y se vuelve al login");
}

// 0x4c2f5b: sin cifrar, el F1 03 00 F1 y nada más (Q-C211). Cifrado, 0x4c3626..0x4c390f: la sesión limpia el
// juego y deja la escena 4; el F3 00 sale en 0x4c3653..0x4c38e4 con el estado 0x32, que 0x4c3900 baja
// a 0 (la escena espera la lista mientras esté antes de 0x33: 06, "La vuelta a la selección"); y 0x4c2480
// manda el C1 03 31 de 0x419900 y, con la caja de 0x723c80 vacía, el de 0x4499b0 (Q-C214). El orden en el
// cable es ese; lo del mundo no gasta nada que dependa de los paquetes. La lista vieja y la elección se
// olvidan: la nueva las reemplaza (0x4c20a0), y hasta que llegue no hay qué elegir.
void ReturnToSelection(bool encrypted, LoginFlow& flow, ISessionLink& session)
{
    if (!encrypted)
    {
        session.Log().Warning("la orden de volver a la selección (F1 02 con 1) no llegó cifrada: se le avisa al "
                              "GameServer (F1 03) y se sigue igual");
        session.Send(Protocol::Session::WriteClearLogoutReport());
        return;
    }
    if (!session.Apply(WorldStep::ReturnToSelection))
    {
        return;
    }
    session.Log().Info("el GameServer ordenó volver a la selección (F1 02 con 1): se pide la lista de personajes");
    flow.characters.reset();
    flow.chosenSlot.reset();
    session.Send(Protocol::FrontEnd::WriteCharacterListRequest());
    // 0x4c3900 precede al reset; sus envíos31 se producen desde el mundo en sus sitios nativos.
    session.SetState(FrontEnd::SessionState::WaitingCharacterList);
    static_cast<void>(session.Apply(WorldStep::ResetSelectionWorld));
}

using AccountReplyReader =
    Core::Expected<Protocol::Session::AccountReply, Network::ProtocolError> (*)(const Network::Packet& packet);

// The state goes to the log; the text does not: the F1 04's is a password.
std::optional<std::string> TakeAccountReply(AccountReplyReader read, std::string_view what,
                                            const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    auto reply = read(packet);
    if (!reply.HasValue())
    {
        session.Log().Warning("ignoring {}: {}", what, Unreadable);
        return std::nullopt;
    }
    if (!reply.Value().state)
    {
        return std::nullopt;
    }
    flow.accountReplyState = reply.Value().state;
    session.Log().Info("the GameServer sent {}: the session state takes {:#04x}", what, *reply.Value().state);
    return std::move(reply).Value().text;
}
} // namespace

// 0x4c1e20 muestra "Connectting error" con otro resultado y "Version dismatch" con otra versión,
// aunque el resultado tampoco sea 1. Acá el resultado se mira primero: un saludo rechazado no
// llega a comparar la versión.
void OnGameHello(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (flow.loginSent)
    {
        OnGameHelloAfterLogin(packet, flow, session);
        return;
    }
    if (session.State() != FrontEnd::SessionState::WaitingGameHello)
    {
        session.Log().Warning("se ignora el saludo del GameServer (F1 00): {}", OutOfTurn);
        return;
    }
    const auto hello = Protocol::Session::ReadServerHello(packet);
    if (!hello.HasValue())
    {
        session.Log().Warning("se ignora el saludo del GameServer (F1 00): {}", Unreadable);
        return;
    }
    if (hello.Value().result != Protocol::Session::HelloAccepted)
    {
        session.Log().Error("el GameServer rechazó la conexión (resultado {})", hello.Value().result);
        session.Fail(FrontEnd::SessionFailure::HelloRejected);
        return;
    }
    // 0x4c1ec0 guarda la clave con el resultado 1, antes de comparar la versión.
    flow.playerIndex = hello.Value().playerIndex;
    const std::string_view version(hello.Value().version.data(), hello.Value().version.size());
    if (version != Protocol::Session::ClientVersion)
    {
        session.Log().Error("el GameServer tiene la versión {} y este cliente la {}: no se manda el login",
                            VersionText(hello.Value().version), Protocol::Session::ClientVersion);
        session.Fail(FrontEnd::SessionFailure::VersionMismatch);
        return;
    }
    // 0x4c1e20 abre la ventana de la cuenta con el GS ya conectado (DAT_057678c0 en 2).
    session.Log().Info("el GameServer saludó: se espera la cuenta y la clave");
    session.SetState(FrontEnd::SessionState::WaitingCredentials);
}

void OnLoginResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::WaitingLoginResult)
    {
        session.Log().Warning("se ignora el resultado del login (F1 01): {}", OutOfTurn);
        return;
    }
    const auto result = Protocol::Session::ReadLoginResult(packet);
    if (!result.HasValue())
    {
        session.Log().Warning("se ignora el resultado del login (F1 01): {}", Unreadable);
        return;
    }
    flow.loginResult = result.Value();
    if (result.Value() != Protocol::Session::LoginAccepted)
    {
        // El GS queda abierto: el aviso de la escena, y otra vez la cuenta (0x643560).
        session.Log().Warning("el GameServer rechazó el login (resultado {}): se espera otra vez la cuenta y la clave",
                              result.Value());
        session.SetState(FrontEnd::SessionState::WaitingCredentials);
        return;
    }
    session.Log().Info("el GameServer aceptó el login");
    session.SetState(FrontEnd::SessionState::LoggedIn);
    // 0x4ad100 manda uno inmediato, sin reiniciar el timer 1000 (04 § El flujo de conexión).
    session.SendKeepalive();
}

// 0x412b30: guarda el movimiento (0x412aa0) y, con [0x5767928] distinto de 0, cierra el GameServer (0x4c1680), guarda
// las opciones y las macros (el mundo), espera 20 ms (Sleep) y conecta con el host y el puerto del paquete (0x4c1340,
// que pone [0x5767918] en 1 si conectó). En cualquier estado, como el original.
void OnMapServerMove(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    auto move = Protocol::Session::ReadMapServerMove(packet);
    if (!move.HasValue())
    {
        session.Log().Warning("se ignora el cambio de servidor del mapa (B1 00): {}", Unreadable);
        return;
    }
    flow.mapServerMove = std::move(move).Value();
    if (!flow.loginSent)
    {
        session.Log().Info("llegó un cambio de servidor del mapa (B1 00) antes del login: se guarda");
        return;
    }
    session.Close();
    if (!session.Apply(WorldStep::LeaveTheMapServer))
    {
        return;
    }
    session.SleepFor(std::chrono::milliseconds(20)); // 0x412b72: Sleep(20), aun antes de leer el host.
    if (!flow.mapServerMove->hostEnds)
    {
        // Sin un 0 en los 0x24 bytes, 0x4c1340 lee el host fuera del objeto (Q-C1402): no se conecta, y el socket ya
        // está cerrado como en el original.
        session.Log().Warning(
            "el cambio de servidor del mapa (B1 00) trae un host sin terminar: no se conecta (Q-C1402)");
        session.Fail(FrontEnd::SessionFailure::GameServerLost);
        return;
    }
    session.Log().Info("el GameServer manda a otro servidor del mapa (B1 00): se cierra y se conecta a ese");
    session.ConnectToTheGameServer(FrontEnd::ServerAddress{flow.mapServerMove->host, flow.mapServerMove->port});
    session.SetState(FrontEnd::SessionState::ConnectingGameServer);
}

// 0x4c2710 no mira el estado ni la escena para el 0: SendMessageA(WM_DESTROY) en 0x4c391b, y el
// WM_DESTROY cierra el socket con un RST y vacía la cola de paquetes (0x4e8380), y hace
// PostQuitMessage. Acá se acepta en cualquier estado con el GS, como el original, aunque el GS
// solo la manda con el login aceptado (su cuenta corre con Connected >= 2). La conexión se cierra
// sin el Closed, y lo que quede del lote (otro paquete, o el cierre del GS si llegó en la misma
// lectura) no se recorre (Q-C106). El 1 tampoco mira el estado ni la escena (ReturnToSelection).
void OnLogoutResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    const auto result = Protocol::Session::ReadLogoutResult(packet);
    if (!result.HasValue())
    {
        session.Log().Warning("se ignora la orden de salida del GameServer (F1 02): {}", Unreadable);
        return;
    }
    session.ClearTheLogoutRequest(); // 0x4c273f, antes del switch y del guard de cifrado.
    if (result.Value() == Protocol::Session::LogoutReturnsToSelection)
    {
        ReturnToSelection(packet.WasDecrypted(), flow, session);
        return;
    }
    if (result.Value() == Protocol::Session::LogoutReturnsToServerList)
    {
        ReturnToServerList(packet.WasDecrypted(), flow, session);
        return;
    }
    if (result.Value() != Protocol::Session::LogoutQuitsTheGame)
    {
        // Con otro resultado, el original no hace nada.
        session.Log().Warning("se ignora la orden de salida del GameServer (F1 02 con {}): motivo desconocido",
                              result.Value());
        return;
    }
    session.Log().Info(
        "el GameServer ordenó cerrar el juego (F1 02 con 0): se cierra la conexión y el juego, sin aviso");
    session.Close();
    session.SetState(FrontEnd::SessionState::QuitOrdered);
}

// 0x4e2b10 → 0x4e16c0, sin guarda de escena, de estado ni del cifrado: la clave, la imagen del
// ejecutable que nombra la línea de comandos (0x4ad4a0) y la suma, que vuelve como C3. El GS la
// espera tres segundos (gObjSecondProc) y si no llega cierra la conexión. El original primero prueba
// abrirlo para escribir (0x4ad51b) y, si puede, arma otro paquete (la protección, fuera de alcance):
// un ejecutable en uso no se abre así en Windows, y MuRet sólo lo lee (Q-C319).
void OnMainCheck(const Network::Packet& packet, LoginFlow&, ISessionLink& session)
{
    const auto key = Protocol::Session::ReadMainCheckKey(packet);
    if (!key.HasValue())
    {
        session.Log().Warning("se ignora la clave de la suma del ejecutable (03): {}", Unreadable);
        return;
    }
    const std::uint16_t table = Protocol::Session::MainCheckTable(key.Value());
    std::uint32_t sum = 0;
    const std::optional<std::vector<std::byte>> image = ReadWholeFile(session.MainCheckFile());
    if (image)
    {
        const auto summed = Protocol::Session::MainCheckSum(*image, table);
        if (!summed.HasValue())
        {
            static_cast<void>(session.Check(Core::Unexpected(summed.Error())));
            return;
        }
        sum = summed.Value();
    }
    else
    {
        session.Log().Warning("la suma del ejecutable (03) va en 0: no se abre \"{}\" (0x4aec28)",
                              session.MainCheckFile().string());
    }
    session.Send(Protocol::Session::WriteMainCheckReply(sum));
    session.Log().Info("se contestó la suma del ejecutable (03)");
}
void OnAccountCreationResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    static_cast<void>(TakeAccountReply(&Protocol::Session::ReadAccountCreationResult,
                                       "the account creation's result (F1 12)", packet, flow, session));
}

void OnPasswordQuestion(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (auto text = TakeAccountReply(&Protocol::Session::ReadPasswordQuestion, "the password's question (F1 03)",
                                     packet, flow, session))
    {
        flow.passwordQuestion = std::move(*text);
    }
}

void OnPasswordAnswer(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (auto text = TakeAccountReply(&Protocol::Session::ReadPasswordAnswer, "the password's answer (F1 04)", packet,
                                     flow, session))
    {
        flow.passwordAnswer = std::move(*text);
    }
}

void OnPasswordChangeResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    static_cast<void>(TakeAccountReply(&Protocol::Session::ReadPasswordChangeResult,
                                       "the password change's result (F1 05)", packet, flow, session));
}
} // namespace Client::FrontEnd::In

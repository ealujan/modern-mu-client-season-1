#include "FrontEnd/In/LoginReplies.h"

#include "Core/Expected.h"
#include "Core/PathText.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "FrontEnd/SessionWarnings.h"
#include "Kernel/TickCount.h"
#include "Network/Packet.h"
#include "Network/PacketFields.h"
#include "Network/ProtocolError.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Session/AccountReplies.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ClientBuild.h"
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
// A version as text for the log: the hello's comes from the server, and an unprintable byte (a \0, a newline) becomes
// '?', so the line stays one.
std::string VersionText(const std::array<char, Protocol::Session::VersionSize>& version)
{
    std::string text(version.begin(), version.end());
    std::ranges::replace_if(text, [](char value) { return value < ' ' || value > '~'; }, '?');
    return text;
}

// 0x4aec13..0x4aec8d: CreateFileA for reading, GetFileSize and one ReadFile of the whole file. Empty if it does not
// open (the CreateFileA that fails at 0x4aec26: a folder does not open either) or is not read whole.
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

// 0x4c1e2c..0x4c1e59: without looking at the result, the version or the state, the player's key (0x57678bc), 0x412bb0
// and 0x447ae0. 0x412bb0 returns with no pending B1 00; with one, 0x510f70(−1) and 0x4c2480 (the world, with its two
// C1 03 31) and the B1 01 with the account, the chosen one's name (+0xc of 0x6eed7c's object, or 0x6b85ec's ""), the
// codes and the tick, encrypted as C3. 0x447ae0 clears the 2000 entries of the guild mark cache (0x787aa48, 0x58 each)
// and +4 of 0x723c58, keeping the names and the marks.
void OnGameHelloAfterLogin(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    // 0x4c1e2c: this path reads neither the result nor the version, only pkt[5..6].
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
    const std::string name = chosen != nullptr ? Network::TextField(chosen->name).Bytes() : std::string{};
    if (!session.Apply(WorldStep::JoinTheMapServer))
        return;
    // 0x4133cb: the clock is read after the reset and its two closes, before the padding and the serial.
    auto auth = Protocol::Session::WriteMapServerAuth(
        Protocol::Session::MapServerAuth{.account = flow.account,
                                         .character = name,
                                         .codes = flow.mapServerMove->codes,
                                         .tick = Kernel::TickCountMs(session.Now()),
                                         .build = session.Build()});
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
    // 0x4c275c: in scene 5 the cleanup comes even before the rejection for lack of encryption.
    if (!session.Apply(WorldStep::CleanUpForTheServerList))
        return;
    if (!encrypted)
    {
        session.Log().Warning(
            "la orden de volver a los servidores (F1 02 con 2) no llegó cifrada: se avisa al GameServer");
        session.Send(Protocol::Session::WriteClearLogoutReport());
        return;
    }
    // 0x4c2f0a: an explicit close, without handling the Closed or the batch's other packets.
    session.Close();
    if (!session.Apply(WorldStep::ReturnToServerList))
        return;
    flow.characters.reset();
    flow.chosenSlot.reset();
    flow.createResult.reset();
    flow.deleteResult.reset();
    flow.deletingSlot.reset();
    flow.loginResult.reset();
    session.SetState(FrontEnd::SessionState::Idle); // 0x4c2f40: state 0; LoginScene::Enter connects to the CS.
    session.Log().Info(
        "el GameServer ordenó volver a los servidores (F1 02 con 2): se cierra el GS y se vuelve al login");
}

// 0x4c2f5b: in clear, the F1 03 00 F1 and nothing else (Q-C211). Encrypted, 0x4c3626..0x4c390f: the session clears the
// game and leaves scene 4; the F3 00 goes out at 0x4c3653..0x4c38e4 with state 0x32, which 0x4c3900 lowers to 0 (the
// scene waits for the list while before 0x33: 06, "La vuelta a la selección"); and 0x4c2480 sends 0x419900's C1 03 31
// and, with 0x723c80's box empty, 0x4499b0's (Q-C214). That is the wire order. The old list and choice are forgotten:
// the new one replaces them (0x4c20a0), and until it arrives there is nothing to choose.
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
    // 0x4c3900 comes before the reset; its 31s are sent by the world from their own places.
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
    // Nothing shows them yet: they stay as the wire's bytes.
    if (!reply.Value().text)
        return std::nullopt;
    return reply.Value().text->Bytes();
}
} // namespace

// 0x4c1e20 shows "Connectting error" with another result and "Version dismatch" with another version, even when the
// result is not 1 either. MuRet checks the result first: a refused hello never compares the version.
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
    // 0x4c1ec0 keeps the key with result 1, before comparing the version.
    flow.playerIndex = hello.Value().playerIndex;
    const Protocol::Session::ClientBuild& build = session.Build();
    if (hello.Value().version != build.version)
    {
        session.Log().Error("el GameServer tiene la versión {} y este cliente la {}: no se manda el login",
                            VersionText(hello.Value().version), VersionText(build.version));
        session.Fail(FrontEnd::SessionFailure::VersionMismatch);
        return;
    }
    // 0x4c1e20 opens the account window with the GS already connected (DAT_057678c0 at 2).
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
        // The GS stays open: the scene's warning, and the account again (0x643560).
        session.Log().Warning("el GameServer rechazó el login (resultado {}): se espera otra vez la cuenta y la clave",
                              result.Value());
        session.SetState(FrontEnd::SessionState::WaitingCredentials);
        return;
    }
    session.Log().Info("el GameServer aceptó el login");
    session.SetState(FrontEnd::SessionState::LoggedIn);
    // 0x4ad100 sends one at once, without restarting the 1000 timer (04 § El flujo de conexión).
    session.SendKeepalive();
}

// 0x412b30: saves the movement (0x412aa0) and, with [0x5767928] non-zero, closes the GameServer (0x4c1680), saves the
// options and macros (the world), waits 20 ms (Sleep) and connects to the packet's host and port (0x4c1340, which sets
// [0x5767918] to 1 if it connected). In any state, like the original.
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
    session.SleepFor(std::chrono::milliseconds(20)); // 0x412b72: Sleep(20), even before reading the host.
    if (!flow.mapServerMove->hostEnds)
    {
        // Without a 0 in the 0x24 bytes, 0x4c1340 reads the host past the object (Q-C1402): no connection, and the
        // socket is already closed as in the original.
        session.Log().Warning(
            "el cambio de servidor del mapa (B1 00) trae un host sin terminar: no se conecta (Q-C1402)");
        session.Fail(FrontEnd::SessionFailure::GameServerLost);
        return;
    }
    session.Log().Info("el GameServer manda a otro servidor del mapa (B1 00): se cierra y se conecta a ese");
    session.ConnectToTheGameServer(FrontEnd::ServerAddress{flow.mapServerMove->host, flow.mapServerMove->port});
    session.SetState(FrontEnd::SessionState::ConnectingGameServer);
}

// 0x4c2710 checks neither the state nor the scene for the 0: SendMessageA(WM_DESTROY) at 0x4c391b, whose WM_DESTROY
// closes the socket with an RST, empties the packet queue (0x4e8380) and posts PostQuitMessage. Accepted in any state
// with the GS, like the original, though the GS only sends it after an accepted login. The connection closes without
// the Closed, and the rest of the batch is not walked (Q-C106). The 1 checks neither either (ReturnToSelection).
void OnLogoutResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    const auto result = Protocol::Session::ReadLogoutResult(packet);
    if (!result.HasValue())
    {
        session.Log().Warning("se ignora la orden de salida del GameServer (F1 02): {}", Unreadable);
        return;
    }
    session.ClearTheLogoutRequest(); // 0x4c273f, before the switch and the encryption guard.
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
        // With another result, the original does nothing.
        session.Log().Warning("se ignora la orden de salida del GameServer (F1 02 con {}): motivo desconocido",
                              result.Value());
        return;
    }
    session.Log().Info(
        "el GameServer ordenó cerrar el juego (F1 02 con 0): se cierra la conexión y el juego, sin aviso");
    session.Close();
    session.SetState(FrontEnd::SessionState::QuitOrdered);
}

// 0x4e2b10 then 0x4e16c0, with no scene, state or encryption guard: the key, the image of the executable the command
// line names (0x4ad4a0) and the sum, sent back as C3. The GS waits three seconds for it (gObjSecondProc) and closes the
// connection if it does not come. The original first tries to open it for writing (0x4ad51b) and, if it can, builds
// another packet (the protection, out of scope): a running executable does not open so on Windows (Q-C319).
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
                              Core::PathText(session.MainCheckFile()));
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

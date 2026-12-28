#pragma once

#include "FrontEnd/Credentials.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "Chat/IChatRoomLinks.h"
#include "GameApi.h"
#include "Session/Connection.h"
#include "Kernel/IPacketSender.h"
#include "FrontEnd/ServerAddress.h"
#include "Session/SessionPacketSender.h"
#include "FrontEnd/SessionState.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/IntervalTimer.h"
#include "Core/Log.h"
#include "Network/Connection.h"
#include "Network/IObfuscation.h"
#include "Network/ISocket.h"
#include "Network/Packet.h"
#include "Protocol/FrontEnd/CharacterDelete.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterSelectResult.h"
#include "Protocol/Items/InventoryList.h"
#include "Protocol/Session/ClientBuild.h"
#include "Protocol/Session/ServerList.h"
#include "Session/Dispatcher.h"
#include "Session/OpcodeTable.h"
#include "Protocol/Outgoing.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

// The session with the game's servers: with the ConnectServer up to the GameServer's address (CL4.3); with the
// GameServer up to the login (CL4.4) and the keepalive while connected (CL4.5); since CL5.5 it waits for the UI (or
// AutoLogin) in ChoosingServer and WaitingCredentials; since CL6.3, the character list and the world entry the
// selection scene asks for (04-protocolo.md, "El flujo de conexión" and "La selección de personaje (F3)").
//
// The loop polls it once per frame. It walks the Connection's events in order and dispatches each packet in the
// Dispatcher of the server it talks to: opcode 00 is the hello in the ConnectServer and the chat in the GameServer.
// Each state waits for a packet; one out of turn is ignored with a warning, and so is a UI call out of turn. A closed
// connection is Failed. Some receptions do not depend on the state: the F1 02 with 0 (below) and the world's. F3 03 and
// F3 10 apply to the world with the GS in any state, even before the hello and the login, if they arrive encrypted and
// read; unreadable ones are dropped with a warning; in clear, both warn the GameServer with F1 03 00 F3, and the F3 10
// first applies its common reset (0x4c55a0). Each reception applies to the world before the next event, characters'
// too, in order; no payload is kept for another frame. A readable 0F weather applies without a state or encryption
// guard either.
//
//   Idle or any --Start: opens the CS--> ConnectingConnectServer
//   ConnectingConnectServer --Opened: sends the A9--> WaitingConnectHello
//   WaitingConnectHello --00: sends F4 02--> WaitingServerList
//   WaitingServerList --F4 06: keeps the list--> ChoosingServer; empty: closes--> Failed (EmptyServerList)
//   ChoosingServer --ChooseServer: sends F4 03 with the code--> WaitingServerAddress
//   WaitingServerAddress --F4 03: closes the CS and opens the GS with the keys--> ConnectingGameServer
//   WaitingServerAddress --F4 05: sends F4 02 (Q-C71)--> WaitingServerList
//   ConnectingGameServer --Opened--> WaitingGameHello
//   WaitingGameHello --F1 00 accepted, same version--> WaitingCredentials; another result--> Failed
//     (HelloRejected); another version--> Failed (VersionMismatch)
//   WaitingCredentials --SubmitCredentials: sends the login--> WaitingLoginResult; too long--> Failed
//   WaitingLoginResult --F1 01 with 1: sends a keepalive at once--> LoggedIn; another--> WaitingCredentials
//   LoggedIn --RequestCharacterList: sends F3 00--> WaitingCharacterList
//   WaitingCharacterList --F3 00: keeps the list, even empty--> ChoosingCharacter
//   ChoosingCharacter --EnterWorld with one chosen: sends F3 03--> EnteringWorld
//   ChoosingCharacter --CreateCharacter: sends F3 01--> WaitingCreateResult --F3 01: 1 adds the new one
//     unequipped, 0 or 2 keeps the result--> ChoosingCharacter; another: a warning, stays (Q-C114)
//   ChoosingCharacter --DeleteCharacter with one chosen: sends F3 02--> WaitingDeleteResult --F3 02: 1 removes
//     the one sent (Q-C104), another keeps the result--> ChoosingCharacter
//   with the GS open --each KeepalivePeriod of the global timer: sends the keepalive--> same state
//   with the GS --F3 03 or F3 10 encrypted and readable: applies to the world--> same state
//   with the GS --F3 10 in clear: applies the reset and sends F1 03--> same state
//   applying an F3 03 --PublishWorldEntry, at the 0x3d store (0x4c4854)--> InWorld
//   an application error --closes and cuts the batch--> Failed (ApplicationFailed), after InWorld too
//   with the GS --F1 02 with 0: closes, no warning--> QuitOrdered (Q-C106)
//   with the GS --F1 02 with 1 encrypted: goes back to the selection, sends F3 00 and two C1 03 31-->
//     WaitingCharacterList (Q-C211 to Q-C215); in clear: sends F1 03 00 F1--> same state (Q-C211)
//   with the GS --F1 02 with 2: clears the game in scene 5; encrypted, closes the GS and orders the login
//     with Idle (LoginScene::Enter connects to the CS); in clear, only reports F1 03 after the clear
//   a Waiting* state waiting for a server --ReplyTimeout: closes--> Failed (NoReply); those waiting for the
//     player have no limit, nor EnteringWorld (06 § La entrada al mundo, step 4), and InWorld waits for none
//   with the CS --Closed--> Failed (ConnectServerLost); with the GS --Closed--> Failed (GameServerLost)
//
// The F1 02 with 0 is the GS's order to quit: the original sends WM_DESTROY (0x4c391b) silently in any scene, and
// main.cpp quits with QuitOrdered at the frame's end. The GS sends it at the end of its 5 s count (gObjCloseSet) and
// then closes the connection, which is no longer GameServerLost: the session closed first and drops the rest of the
// batch, like the original, which empties its packet queue on closing (0x4e8380). QuitOrdered is final: not even Start
// leaves it. With 2 it goes back to the server list, through the login scene (Q-C79).
//
// The F1 02 with 1 goes back to the selection, also in any state with the GS and without looking at the scene
// (0x4c2710). Encrypted, the session clears the game and leaves scene 4's order (Session::ApplyReturnToSelection),
// forgets the list and the choice, asks for the new list (0x4c3653's F3 00) and sends 0x419900's C1 03 31 and
// 0x4499b0's, in that order, like the original; the selection waits for the list (WaitingCharacterList, with its
// ReplyTimeout). In clear it does not change scene: only F1 03 00 F1 (06, "La vuelta a la selección").
//
// The keepalive timer starts with the session and keeps its phase across states, login results and reconnections,
// except for the application abort below. Each expiry sends only if the GS is open, even while waiting for the hello,
// the account or the result, minimized too. An accepted login also sends one at once without restarting the timer, like
// the original (04 § El flujo de conexión). The session never reconnects on its own: the login scene shows the close
// warning. ApplicationFailed also suspends the timer until the first Poll after Start, which resumes
// IntervalTimer::Due: a lost period or more makes the next one due from now.
//
// A refused login leaves the GS open, like the original, which on the warning's OK goes back to state 2 and opens the
// account again (0x643560): the next login uses the same connection. A GS C3/C4 with a bad checksum gets F1 03 in any
// state, like the original; one that is not whole blocks too, since the original reads past the last block and that
// checksum almost always fails (03, "C3/C4"). The others that do not decrypt only leave the connection's warning. A
// handler that changes the connection (the F4 03) or closes it (an empty list, an F1 02 with 0, a failed Send) leaves
// the rest of the batch unwalked: it belongs to a connection that is gone. If the other side closed it, what came
// before the close is dispatched, then the Closed.
namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Messenger
{
struct ChatRoomClosed;
} // namespace Client::Messenger

namespace Client::Models
{
struct Skeleton;
} // namespace Client::Models

namespace Client::Session
{
// Timer 1002 of 15,000 ms (0x48e5a0..0x48e5f7, in the old windows' constructor, 0x48e470, which runs in WinMain after
// timer 1000): the ping of the friend chat rooms (0x4a6550).
inline constexpr Core::Duration ChatRoomPingPeriod = std::chrono::seconds{15};

// Since CL5.5 the account and the password are not here: they come with SubmitCredentials, from the account window or
// AutoLogin.
struct SessionSettings
{
    FrontEnd::ServerAddress connectServer; // from the config or /u /p (CL3.4)
    // The executable the reply to the GS's 03 sums: the name 0x4ad270 takes from the command line
    // (Protocol::Session::MainCheckFileName), relative to the current folder like 0x4aec13's CreateFileA. Empty, or if
    // it does not open, the sum is 0, as at 0x4aec28.
    std::filesystem::path mainCheckFile{};
    // The version its GameServer must have, and what the login and the B1 01 carry.
    Protocol::Session::ClientBuild build{};
};

// What the friend chat rooms' connections need (IChatRoomLinks.h): a new socket per room and the GameServer
// connection's obfuscation (FoxAnti's goes in the process's send and recv, *inferred*). They outlive the session.
struct ChatRoomSockets
{
    std::function<std::unique_ptr<Network::ISocket>()> make;
    const Network::IObfuscation* obfuscation = nullptr;
    std::uint32_t paddingSeed = 0;
};

// The routing and the send queue: the rows of both servers' dispatchers, the world's packets and the chat rooms. The
// link with the servers is Session::Connection, and the login and the selection are FrontEnd's (In/ and Out/), on the
// flow this session keeps; its public calls of the login and the selection go to FrontEnd/Out.
class GAME_API ServerSession final : public Chat::IChatRoomLinks, private FrontEnd::ISessionLink
{
public:
    // The connection, clock, log and world belong to the builder and outlive the session. The clock gives the login's
    // tick; `keys` are the GameServer connection's (Enc1.dat and Dec2.dat): the ConnectServer opens without keys. The
    // global 20 s timer starts with the session. Without a world, the routed rows' packets are read and dropped and
    // nothing is applied.
    ServerSession(Network::Connection& connection, Core::IClock& clock, Core::Log& log, Network::ConnectionKeys keys,
                  SessionSettings settings, const Kernel::WorldEntryResources* world);

    // The handlers keep this: it is neither copied nor moved.
    ServerSession(const ServerSession&) = delete;
    ServerSession& operator=(const ServerSession&) = delete;
    ~ServerSession() override = default;

    // Connects to the config's ConnectServer from any state but QuitOrdered: what was there is closed and forgotten
    // (the failure, the list, the choice, the GameServer and the login result). With the quit order, a warning and
    // nothing: the game quits in that frame.
    void Start();

    // Once per frame, from ILoopClient::Poll: dispatches what arrived, consumes the timer's expiry even without a GS,
    // checks the state's limit and sends the keepalive if due and the GS is open, so what arrived during a long frame
    // is read before the limit is checked. The first application error is returned by the following Polls too, until
    // Start, without timer or keepalive.
    Core::Expected<void, std::string> Poll();

    [[nodiscard]] FrontEnd::SessionState State() const override;

    // The F3 03 reply's 0x3d store (0x4c4854, row 9 of 0x4c3940's table in 06): moves to InWorld. Applying an F3 03
    // (Session::ApplyWorldEntry) calls it after loading the map and building the hero (rows 1 to 8), and the rest of
    // the reply runs in InWorld. It does not look at the previous state, like 0x4c3940: a reply applied again publishes
    // again. Outside that application (another moment, or the F3 10, which does not write the 0x3d), a warning and
    // nothing.
    void PublishWorldEntry();

    // Whether the session is InWorld: the applied F3 03 published the 0x3d.
    [[nodiscard]] bool JoinedWorld() const;

    // DAT_057678bc, the player's key: the accepted F1 00's (0x4c1ec0, before checking the version) until the next. 0
    // before, like the .bss. The F3 03 reply puts it on the hero.
    [[nodiscard]] std::uint16_t PlayerIndex() const;

    // What a routed row (Session/Route.h) needs: the world its handler takes its parts from, nullptr without one; the
    // session's log; the warning when its packet cannot be read; the warning and the F1 03 when a packet that must
    // arrive encrypted arrives in clear; and the end of its reception, the chat rooms' orders and then the result, as
    // after every application to the world.
    [[nodiscard]] const Kernel::WorldEntryResources* RoutedWorld() const;
    [[nodiscard]] Core::Log& Log() const override;
    // What a row of FrontEnd's (Session/Route.h, Flow) does: its handler, with the session's flow and the session.
    void HandleFlow(FrontEnd::SessionHandler handle, const Network::Packet& packet);
    void IgnoreUnreadable(std::string_view ignored);
    void ReportInClear(std::string_view warning, Protocol::Outgoing report);
    void FinishRoutedReception(Core::Expected<void, std::string> applied);

    // The modules' requests (their Out/) send through it: never through the ConnectServer's socket nor a closed one,
    // where a world packet leaves a warning and the error.
    [[nodiscard]] const Kernel::IPacketSender& WorldSender();
    // 0x641203 and 0x63f9a0, opening and closing the credits: C1 04 F4 06 in clear through whichever socket is open
    // (0x6c82a0, the ConnectServer's while the list shows). Closed, nothing: the original does not send with the socket
    // at −1.
    void SendCreditsNotice();

    // The friend chat rooms (P-C211). Without this (tests that do not look at them, no network), opening one leaves a
    // warning and the room is not recorded: what is sent to it is dropped with another.
    void EnableChatRooms(ChatRoomSockets sockets);
    // IChatRoomLinks. Each room is a Network::Connection with the GameServer's keys (what arrives through it takes the
    // same path, 0x4e1d50); Poll walks them after the GameServer, in the rooms' order, as 0x49e510 walks its map, and
    // applies each packet to the room's chat (Messenger::In::ApplyRoomPacket) and its close
    // (Messenger::In::ApplyChatRoomClosed). A packet shorter than its handler reads is ignored with a warning
    // (Protocol::Messenger::CheckRoomPacket). One that never opened is forgotten; an open one that closed stays
    // recorded until CloseChatRoom (what is sent to it is dropped). Every ChatRoomPingPeriod from construction, with
    // some room recorded, the rooms' ping (0x4a6550).
    void OpenChatRoom(std::uint32_t room, std::int32_t window, std::string_view address) override;
    void SendToChatRoom(std::uint32_t room, Protocol::Outgoing packet) override;
    void CloseChatRoom(std::uint32_t room) override;
    // The noted rooms, for the tests.
    [[nodiscard]] std::size_t ChatRoomCount() const;
    // The exit (0x4be644 → 0x4aeda0, 0x4af1f7 → 0x48e710 → 0x48e830 → 0x48e860 → 0x48ea50): the old windows go with
    // their destructors, and each chat that still has its room leaves it with a C1 03 01 before its connection
    // closes (0x493160, 0x49318c → 0x493a70). WM_DESTROY (0x4b32be) closed only the GameServer's.
    void ReleaseTheOldWindowsOnExit();

    // How many times Start was called: what an outsider chooses or sends (AutoLogin) belongs to one round, and a Start
    // begins another.
    [[nodiscard]] std::uint32_t StartCount() const;

    // The F4 06 list, in arrival order, from its arrival to the next Start or list. Empty before.
    [[nodiscard]] std::span<const Protocol::Session::ServerEntry> ServerList() const;

    // In ChoosingServer, sends the F4 03 with `code` (0x645e10, a click on a server of the list). The code is not
    // checked against the list: the window gives it, and it only has the list's. In another state, a warning and
    // nothing.
    void ChooseServer(std::uint16_t code);

    // The last F4 03's code, from ChooseServer to the next Start or an F4 05 (a busy server, back to the list).
    [[nodiscard]] std::optional<std::uint16_t> ChosenServer() const;

    // In WaitingCredentials, sends the login with `credentials` and the clock's tick now (0x641bf0). With ones that do
    // not fit, Failed (CredentialsTooLong). In another state, a warning without them, and nothing. If the GS already
    // closed and its Closed is pending, neither the state nor the previous result changes. It does not keep them.
    // The password of `credentials` is wiped before it returns, whatever happened.
    void SubmitCredentials(FrontEnd::Credentials&& credentials);

    // What an F1 03, 04, 05 or 12 left in [0x57678c0] (0x0b..0x0d and 0x3e..0x47), until the next write of the state:
    // with it the login does not go out (0x641caf), the login does not move on to the selection (0x634daf) and the
    // selection steps and draws by it and not by its list (0x6342cb and 0x63469c).
    [[nodiscard]] std::optional<std::uint8_t> AccountReplyState() const;
    // 0x6435ff: the OK of a notice that opens the account again writes the 2. Here the state already is
    // WaitingCredentials, so it only takes away what an account reply left; in another state, nothing.
    void AwaitCredentialsAgain();

    // Why it failed; std::nullopt if not Failed.
    [[nodiscard]] std::optional<FrontEnd::SessionFailure> Failure() const;

    // The F4 03's address, from its arrival to the next Start.
    [[nodiscard]] std::optional<FrontEnd::ServerAddress> GameServer() const;

    // The last F1 01's result, accepted or not, from its arrival to the next Start or SubmitCredentials. With
    // WaitingCredentials, the refused one: the login scene's warning (Ui::NoticeOfLoginResult).
    [[nodiscard]] std::optional<std::uint8_t> LoginResult() const;

    // The speeds of the next keepalives. Until called, an empty KeepaliveSpeeds's. They hold after a Start too: they
    // are the character holder's (CL6).
    void SetKeepaliveSpeeds(const App::KeepaliveSpeeds& speeds);

    // In LoggedIn, sends the F3 00 (0x634e0e, when 0x634c60 moves to scene 4) and waits for the list. In another state,
    // a warning and nothing.
    void RequestCharacterList();

    // The last F3 00's view, from its arrival to Start; std::nullopt before the list. A repeated slot keeps its last
    // entry, during the application and after an application failure too. The selection gets each raw construction of
    // the packet, in order, without deduplication.
    [[nodiscard]] const std::optional<Protocol::FrontEnd::CharacterList>& Characters() const;

    // In ChoosingCharacter, chooses `slot`'s if it is in the list; with std::nullopt or a slot not there, none
    // (0x6342c0's -1). Sends nothing. In another state, a warning and nothing.
    void ChooseCharacter(std::optional<std::uint8_t> slot);

    // The chosen one, from the list; nullptr if none. Valid until the next Start.
    [[nodiscard]] const Protocol::FrontEnd::CharacterEntry* ChosenCharacter() const;

    // In ChoosingCharacter with one chosen, sends the F3 03 with its name (0x636290) and waits for the entry. Without
    // one, or in another state, a warning and nothing.
    void EnterWorld();

    // In ChoosingCharacter, sends the F3 01 with `name` and class `characterClass` (0 to 4, the preview's: 0x63d990)
    // and waits for the reply. The name stays out of the log. Over 10 bytes or with a zero, or in another state, a
    // warning and nothing: the earlier name checks (length and filters) are the create window's.
    void CreateCharacter(std::string_view name, std::uint8_t characterClass);

    // The last F3 01 reply's pkt[4] (Protocol::FrontEnd::CharacterCreated, or a warning's), from its arrival to the
    // next CreateCharacter or Start. std::nullopt before.
    [[nodiscard]] std::optional<std::uint8_t> CreateResult() const;

    // In ChoosingCharacter with one chosen, sends the F3 02 with its name and the delete window's field bytes
    // (0x643740), and waits for the reply. The code stays out of the log. Without one, or in another state, a warning
    // and nothing.
    void DeleteCharacter(std::span<const std::byte, Protocol::FrontEnd::DeleteCodeSize> code);

    // In ChoosingCharacter or InWorld, sends the F1 02 logout request with `kind` (0x647f60, the C3 the Esc window
    // builds) and stays in the state: the reply changes it (OnLogoutResult). The caller draws 0x647f60's CRT rand()
    // calls. In another state, a warning and nothing.
    void RequestLogout(std::uint8_t kind);

    // The last F3 02 reply's pkt[4] (Protocol::FrontEnd::CharacterDeleted, or a warning's), from its arrival to the
    // next DeleteCharacter or Start. std::nullopt before.
    [[nodiscard]] std::optional<std::uint8_t> DeleteResult() const;

private:
    // Each row with a handler, and its copy to the ring before it.
    void RegisterTheRows(Session::Dispatcher& dispatcher, std::span<const Session::OpcodeRow> rows);

    // The dispatcher of the server the state talks to.
    void OnPacket(const Network::Packet& packet);

    // FrontEnd::ISessionLink, for FrontEnd's handlers and requests.
    void SetState(FrontEnd::SessionState state) override;
    void Fail(FrontEnd::SessionFailure failure) override;
    [[nodiscard]] bool IsOpen() const override;
    void Send(Protocol::Outgoing outgoing) override;
    void SendKeepalive() override;
    void ConnectToTheGameServer(const FrontEnd::ServerAddress& address) override;
    void Close() override;
    [[nodiscard]] Core::Duration Now() const override;
    void SleepFor(Core::Duration duration) override;
    [[nodiscard]] const std::filesystem::path& MainCheckFile() const override;
    [[nodiscard]] const Protocol::Session::ClientBuild& Build() const override;
    [[nodiscard]] bool Check(Core::Expected<void, std::string> applied) override;
    [[nodiscard]] bool Apply(FrontEnd::WorldStep step) override;
    [[nodiscard]] bool ApplyCharacterList(Protocol::FrontEnd::CharacterList list) override;
    [[nodiscard]] bool ApplyCreatedCharacter(Protocol::FrontEnd::CharacterEntry entry) override;
    [[nodiscard]] bool ApplyDeletedCharacter(std::uint8_t slot) override;
    [[nodiscard]] bool ApplyWorldEntry(Protocol::FrontEnd::CharacterSelectResult reply) override;
    [[nodiscard]] bool ApplyInventory(Protocol::Items::InventoryList list) override;
    void ClearTheLogoutRequest() override;

    // Keeps the first diagnosis and cuts the batch with the current generation.
    bool CheckApplication(Core::Expected<void, std::string> applied);
    // What follows each application to the world: the orders the chat windows left for their rooms (a chat that was
    // let go leaves its own).
    void FlushTheChatRoomOrders();
    // The dispatcher's copy to the queue at 0x77f27b4 (Actors::ActorsState::viewportPackets). Without the modules'
    // states, an error.
    [[nodiscard]] Core::Expected<void, std::string> CopyToPacketRing(std::span<const std::byte> packet);
    [[nodiscard]] Core::Expected<void, std::string> ApplyTheStep(FrontEnd::WorldStep step,
                                                                 const Kernel::WorldEntryResources& world);
    // What arrives through a chat room, and its close, to the room's chat.
    bool ApplyToTheChatRoom(std::int32_t window, const Network::Packet& packet);
    bool ApplyTheChatRoomClose(const Messenger::ChatRoomClosed& closed);
    // Player.bmd's skeleton, which the selection's characters take.
    [[nodiscard]] const Models::Skeleton* PlayerSkeleton() const;
    // Queues no game messages on the ConnectServer's socket or on a closed connection.
    [[nodiscard]] Core::Expected<void, std::string> SendWorldPacket(Protocol::Outgoing outgoing);
    friend class Session::SessionPacketSender;

    Core::IClock& m_clock;
    Core::Log& m_log;
    const Kernel::WorldEntryResources* m_world;
    SessionSettings m_settings;
    Session::Connection m_link;
    Session::SessionPacketSender m_worldSender{*this};
    FrontEnd::LoginFlow m_flow;
    Session::Dispatcher m_connectServer;
    Session::Dispatcher m_gameServer;
    std::optional<std::string> m_applicationFailure;
    // Only while applying an F3 03: PublishWorldEntry is valid there.
    bool m_applyingWorldEntry = false;
    struct ChatRoomLink
    {
        std::int32_t window = 0;
        bool opened = false;
        std::unique_ptr<Network::ISocket> socket;
        std::unique_ptr<Network::Connection> connection;
    };
    // What arrived through each room, in order.
    void PollTheChatRooms();
    ChatRoomSockets m_chatRoomSockets;
    std::map<std::uint32_t, ChatRoomLink> m_chatRooms;
    Core::IntervalTimer m_chatRoomPing{ChatRoomPingPeriod};
};
} // namespace Client::Session

#pragma once

#include "FrontEnd/Credentials.h"
#include "Chat/IChatRoomLinks.h"
#include "GameApi.h"
#include "Session/ServerAddress.h"
#include "Session/SessionState.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/IntervalTimer.h"
#include "Core/Log.h"
#include "Network/CloseReason.h"
#include "Network/Connection.h"
#include "Network/IObfuscation.h"
#include "Network/ISocket.h"
#include "Network/Packet.h"
#include "Protocol/FrontEnd/CharacterDelete.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Session/MapServerMove.h"
#include "Protocol/Session/ServerList.h"
#include "Session/Dispatcher.h"
#include "Session/OpcodeTable.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/Movement/Movement.h"
#include "Protocol/Player/OptionData.h"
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
#include <vector>

// La sesión con los servidores del juego: con el ConnectServer, hasta la dirección del GameServer
// (CL4.3); con el GameServer, hasta el login (CL4.4), y el keepalive mientras esté conectado
// (CL4.5). Desde la CL5.5 no elige ni manda la cuenta sola: espera a la UI (o al AutoLogin) en ChoosingServer y en
// WaitingCredentials. Desde la CL6.3, la lista de personajes y la entrada al mundo, que pide la
// escena de la selección. Contrato: el plan de la CL4, "Contrato" y el diagrama de estados de la
// CL4.3, paso 1, y "Contrato" de la CL4.4 y de la CL4.5; el de la CL5.5 en el plan de la CL5; el de
// la CL6.3 en el plan de la CL6; 04-protocolo.md, "El flujo de conexión" y "La selección de
// personaje (F3)".
//
// La consulta el bucle una vez por frame (Poll). Recorre los eventos de la Connection en orden, y
// despacha cada paquete en el Dispatcher del servidor con el que habla: el opcode 00 es el saludo
// en el ConnectServer y el chat en el GameServer. Cada estado espera un paquete; uno que llega
// fuera de turno se ignora con un aviso. Una llamada de la UI fuera de turno (ChooseServer o
// SubmitCredentials en otro estado) también se ignora con un aviso. Un cierre de la conexión es
// Failed. Hay recepciones que no dependen del estado, como el F1 02 con 0 (abajo) y las de mundo:
// F3/03 y F3/10 se entregan al sink con el GS en cualquier estado, incluso WaitingGameHello,
// antes del saludo y del login, si llegaron cifradas (C3/C4) y se leen. Ilegibles se descartan con un
// aviso; en claro, el F3 03 y el F3 10 le avisan al GameServer con el F1 03 00 F3, y el F3 10 antes le
// entrega al sink su inicialización común (ClearInventoryReceived). El sink aplica cada recepción antes
// del siguiente evento, con el contexto vivo; también recibe en orden las de personajes. La sesión no
// retiene payloads para otro frame.
// El clima 0F legible también va al sink sin guarda de estado ni de cifrado; no escribe la cuenta
// actual ni cambia el estado de sesión. Un 0F corto o con otro contenedor se descarta con aviso.
//
//   Idle o cualquiera --Start: abre el CS--> ConnectingConnectServer
//   ConnectingConnectServer --Opened: manda el A9--> WaitingConnectHello
//   WaitingConnectHello --00: manda F4 02--> WaitingServerList
//   WaitingServerList --F4 06: guarda la lista--> ChoosingServer
//   WaitingServerList --F4 06 vacía: cierra--> Failed (EmptyServerList)
//   ChoosingServer --ChooseServer: manda F4 03 con el código--> WaitingServerAddress
//   WaitingServerAddress --F4 03: cierra el CS y abre el GS con las claves--> ConnectingGameServer
//   WaitingServerAddress --F4 05: manda F4 02 (Q-C71)--> WaitingServerList
//   ConnectingGameServer --Opened--> WaitingGameHello
//   WaitingGameHello --F1 00 aceptado y con la versión--> WaitingCredentials
//   WaitingGameHello --F1 00 con otro resultado--> Failed (HelloRejected)
//   WaitingGameHello --F1 00 con otra versión--> Failed (VersionMismatch)
//   WaitingCredentials --SubmitCredentials: manda el login--> WaitingLoginResult
//   WaitingCredentials --SubmitCredentials con unas que no entran--> Failed (CredentialsTooLong)
//   WaitingLoginResult --F1 01 con 1: manda un keepalive inmediato--> LoggedIn
//   WaitingLoginResult --F1 01 con otro: guarda el resultado--> WaitingCredentials
//   LoggedIn --RequestCharacterList: manda F3 00--> WaitingCharacterList
//   WaitingCharacterList --F3 00: guarda la lista, aunque venga vacía--> ChoosingCharacter
//   ChoosingCharacter --EnterWorld con uno elegido: manda F3 03 con su nombre--> EnteringWorld
//   ChoosingCharacter --CreateCharacter: manda F3 01 con el nombre y la clase--> WaitingCreateResult
//   WaitingCreateResult --F3 01 con 1: suma al nuevo, sin equipo--> ChoosingCharacter
//   WaitingCreateResult --F3 01 con 0 o 2: guarda el resultado--> ChoosingCharacter
//   WaitingCreateResult --F3 01 con otro: un aviso (el original se queda, Q-C114)--> el mismo
//   ChoosingCharacter --DeleteCharacter con uno elegido: manda F3 02 con su nombre y el código-->
//     WaitingDeleteResult
//   WaitingDeleteResult --F3 02 con 1: saca al que se mandó (Q-C104)--> ChoosingCharacter
//   WaitingDeleteResult --F3 02 con otro: guarda el resultado--> ChoosingCharacter
//   con el GS abierto --cada KeepalivePeriod del timer global: manda el keepalive-->
//     el mismo estado
//   con el GS --F3 03 o F3 10 cifrado y legible: aplica en el sink--> el mismo estado
//   con el GS --F3 10 en claro: aplica en el sink el vaciado y manda F1 03--> el mismo estado
//   aplicando un F3 03 --PublishWorldEntry, en el store del 0x3d (0x4c4854)--> InWorld
//   un error del sink --cierra y corta el lote--> Failed (ApplicationFailed), también después de
//     publicar InWorld
//   con el GS --F1 02 con 0: cierra, sin aviso--> QuitOrdered (Q-C106)
//   con el GS --F1 02 con 1 cifrado: aplica en el sink la vuelta a la selección y manda F3 00 y dos
//     C1 03 31--> WaitingCharacterList (Q-C211 a Q-C215)
//   con el GS --F1 02 con 1 en claro: manda F1 03 00 F1--> el mismo estado (Q-C211)
//   con el GS --F1 02 con 2: limpia el juego en escena 5; cifrado, cierra el GS y ordena login con
//     estado Idle. LoginScene::Enter conecta al CS. En claro, sólo reporta F1 03 después de la limpieza.
//   cualquier Waiting* que espera un servidor --ReplyTimeout sin su respuesta: cierra--> Failed
//     (NoReply); ChoosingServer, WaitingCredentials y ChoosingCharacter esperan al jugador y no
//     tienen tope; EnteringWorld tampoco, como el mosaico del original mientras no llega la
//     respuesta (06 § La entrada al mundo, paso 4), e InWorld no espera ninguna respuesta
//   con el CS --Closed--> Failed (ConnectServerLost)
//   con el GS --Closed--> Failed (GameServerLost)
//
// El F1 02 con 0 es la orden del GS de cerrar el juego: el original hace WM_DESTROY (0x4c391b), sin
// aviso y en cualquier escena, y main.cpp cierra con QuitOrdered al terminar el frame. El GS la
// manda al final de su cuenta de 5 s (gObjCloseSet) y justo después cierra la conexión: ese cierre
// ya no es GameServerLost, porque la sesión cerró antes y deja el resto del lote, como el original,
// que al cerrar vacía su cola de paquetes (0x4e8380). QuitOrdered es el final: ni Start la saca. Con
// 2 vuelve a la lista de servidores, por la escena de login (Q-C79).
//
// El F1 02 con 1 vuelve a la selección, también en cualquier estado con el GS y sin mirar la escena
// (0x4c2710). Cifrado, el sink limpia el juego y deja la orden de la escena 4 (Scenes::ApplyReturnToSelection),
// la sesión olvida la lista y la elección, pide la lista nueva (el F3 00 de 0x4c3653) y manda el C1 03 31
// de 0x419900 y el de 0x4499b0, en ese orden, como el original; la selección espera la lista
// (WaitingCharacterList, con su ReplyTimeout) y no la vuelve a pedir. Sin cifrar no cambia de escena:
// solo el F1 03 00 F1 (06, "La vuelta a la selección").
//
// El timer del keepalive empieza al construir la sesión y conserva su fase al cambiar de estado,
// aceptar/rechazar el login y reconectar, salvo el aborto de aplicación descrito abajo. En cada
// vencimiento manda solo si el GS está abierto, aunque se espere el saludo, la cuenta o el resultado,
// también minimizada. El login aceptado manda
// además uno inmediato sin reiniciar el timer, como el original (04 § El flujo de conexión). La
// sesión no se reconecta sola: la escena de login muestra el aviso de cierre.
// ApplicationFailed suspende también el consumo del timer hasta el primer Poll posterior a Start.
// Ese Poll retoma IntervalTimer::Due: si perdió un periodo o más, el próximo vence desde ahora;
// no se promete la misma fase que habría tenido al seguir consumiendo durante el fallo.
//
// Un login rechazado deja el GS abierto, como el original, que con el OK del aviso vuelve al
// estado 2 y abre otra vez la cuenta (0x643560): el próximo login sale por la misma conexión.
//
// Un C3/C4 del GS con el checksum malo se contesta con el F1 03, en cualquier estado, como el
// original. Uno que no mide bloques enteros, también: el original lee de más para el último
// bloque, y ese checksum casi siempre falla, así que es probable que conteste igual (03, "C3/C4").
// Los otros que no se descifran solo dejan el aviso de la conexión.
//
// Un handler que cambia de conexión (el F4 03) o que la cierra (una lista vacía, un F1 02 con 0, un
// Send que falla) deja el resto del lote sin recorrer: es de una conexión que ya no está, y lo que
// quedaba del CS no llega nunca al dispatcher del GS. Si la cerró el otro lado, lo que llegó antes
// del cierre se despacha, y después el Closed.
namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::App
{
// 04 § El flujo de conexión: el timer 1000 de 20.000 ms del original, y 156 keepalives, uno cada
// 20 s, en el cable (02 § Una discrepancia entre documentos).
inline constexpr Core::Duration KeepalivePeriod = std::chrono::seconds{20};
// El timer 1002 de 15.000 ms (0x48e5a0..0x48e5f7, en el constructor de las ventanas viejas, 0x48e470, que corre en
// WinMain después del 1000): el de las salas del chat con un amigo (ChatRoomPingDue).
inline constexpr Core::Duration ChatRoomPingPeriod = std::chrono::seconds{15};

// Lo que espera cada estado Waiting* su respuesta. No sale del original: el research no le vio un
// tope, y sin uno, un servidor que acepta y no contesta deja la sesión esperando para siempre, sin
// un error. Los Connecting* tienen el ConnectTimeout de la Connection, y LoggedIn no tiene tope:
// el GS puede no mandar nada por un rato.
inline constexpr Core::Duration ReplyTimeout = std::chrono::seconds{30};

// Las velocidades del keepalive: las del personaje antes de su ajuste, y los bits de
// personaje+0x3C que eligen el ajuste (KeepaliveSpeed, CL2.5). Un struct y no tres argumentos,
// para que las dos velocidades no se cambien de lugar sin que se note. Sin personaje, 0 y 0, sin
// ajuste, como el original (CL4.R, paso 6).
struct KeepaliveSpeeds
{
    std::uint16_t attackSpeed = 0;
    std::uint16_t magicSpeed = 0;
    std::uint8_t characterFlags = 0;
};

// Desde la CL5.5 la cuenta y la clave no están acá: llegan con SubmitCredentials, de la ventana de
// la cuenta o del AutoLogin.
struct SessionSettings
{
    Session::ServerAddress connectServer; // de la config o de /u /p (CL3.4)
    // El ejecutable que suma la respuesta al 03 del GS: el nombre que 0x4ad270 saca de la línea de
    // comandos (Protocol::Session::MainCheckFileName), relativo a la carpeta actual como el
    // CreateFileA de 0x4aec13. Vacío, o si no se abre, la suma va en 0, como en 0x4aec28.
    std::filesystem::path mainCheckFile{};
};

class ISessionEventSink;

// Lo que necesitan las conexiones de las salas del chat con un amigo (IChatRoomLinks.h): un socket nuevo por sala y la
// ofuscación de la conexión del GameServer (la de FoxAnti va en el send y el recv del proceso, *inferido*). Viven más
// que la sesión.
struct ChatRoomSockets
{
    std::function<std::unique_ptr<Network::ISocket>()> make;
    const Network::IObfuscation* obfuscation = nullptr;
    std::uint32_t paddingSeed = 0;
};

class GAME_API ServerSession final : public Chat::IChatRoomLinks
{
public:
    // La conexión, el reloj, el log y el sink son de quien la arma y viven más que ella. El reloj
    // da el tick del login; `keys` son las de la conexión con el GameServer (Enc1.dat y Dec2.dat):
    // el ConnectServer abre sin claves. El timer global de 20 s empieza al construir la sesión.
    ServerSession(Network::Connection& connection, Core::IClock& clock, Core::Log& log, Network::ConnectionKeys keys,
                  SessionSettings settings, ISessionEventSink& eventSink);

    // Los handlers guardan this: no se copia ni se mueve.
    ServerSession(const ServerSession&) = delete;
    ServerSession& operator=(const ServerSession&) = delete;
    ~ServerSession() override = default;

    // Conecta al ConnectServer de la config, desde cualquier estado menos QuitOrdered: lo que había
    // se cierra y se olvida (la falla, la lista, la elección, el GameServer y el resultado del
    // login). Con la orden de cerrar el juego, un aviso y nada: el juego se cierra en ese frame.
    void Start();

    // Una vez por frame, desde ILoopClient::Poll: despacha lo que llegó, consume el vencimiento
    // del timer aun sin GS, comprueba el tope del estado y manda el keepalive si toca y el GS sigue
    // abierto. Así lo que llegó durante un frame largo se lee antes de mirar el tope. El primer error
    // de aplicación se devuelve también en los Poll siguientes, hasta Start, sin timer ni keepalive.
    Core::Expected<void, std::string> Poll();

    [[nodiscard]] Session::SessionState State() const;

    // El store del 0x3d de la respuesta del F3 03 (0x4c4854, fila 9 de la tabla de 0x4c3940 en 06):
    // pasa a InWorld. Lo llama el sink desde el ApplyWorld de un F3 03, después de cargar el mapa y
    // de armar al héroe (filas 1 a 8), y lo que sigue de la respuesta corre ya en InWorld. No mira
    // el estado anterior, como 0x4c3940: una respuesta que se vuelve a aplicar lo vuelve a publicar.
    // Fuera de esa aplicación (otro momento o el F3 10, que no escribe el 0x3d), un aviso y nada.
    void PublishWorldEntry();

    // Si la sesión está en InWorld: el F3 03 aplicado publicó el 0x3d.
    [[nodiscard]] bool JoinedWorld() const;

    // DAT_057678bc, la clave del jugador: la que trae el F1 00 aceptado (0x4c1ec0, antes de mirar la
    // versión) hasta el próximo. 0 antes, como la .bss. La respuesta del F3 03 la pone en el héroe.
    [[nodiscard]] std::uint16_t PlayerIndex() const;

    // What a routed row (Session/Route.h) needs: the world its handler takes its parts from, nullptr if the sink has
    // none; the session's log; the warning when its packet cannot be read; the warning and the F1 03 when a packet that
    // must arrive encrypted arrives in clear; and the end of its reception, the sink's AfterWorldReception and then the
    // result, as after ApplyWorld.
    [[nodiscard]] const Kernel::WorldEntryResources* RoutedWorld() const;
    [[nodiscard]] Core::Log& Log() const;
    void IgnoreUnreadable(std::string_view ignored);
    void ReportInClear(std::string_view warning, Protocol::Outgoing report);
    void FinishRoutedReception(Core::Expected<void, std::string> applied);

    // 04 § Caminar y pegar y § Los cambios de mapa. El caller decide cuándo corresponde;
    // la sesión sólo exige un GameServer abierto, nunca manda estos paquetes al ConnectServer.
    [[nodiscard]] Core::Expected<void, std::string> SendWalk(std::span<const Protocol::Movement::Cell> path,
                                                             Protocol::Movement::Cell target, float angle);
    [[nodiscard]] Core::Expected<void, std::string> SendFacing(std::uint8_t direction);
    // CL9 hito 3: el D7 de pegar (0x5650c0, Protocol::Combat::WriteAttack), XOR32, que FoxAnti saca como A4.
    [[nodiscard]] Core::Expected<void, std::string> SendAttack(std::uint16_t key, std::uint8_t action,
                                                               std::uint8_t direction);
    // CL9 hito 3: el DF de la celda del elfo que camina antes de pegar (0x59cf88, Protocol::Combat::WriteElfCell).
    [[nodiscard]] Core::Expected<void, std::string> SendElfCell(std::uint8_t x, std::uint8_t y);
    // El C1 18 de sentarse (0x4f2416..0x4f2bea) y del emote (0x576a60 y los casos de 0x576eb0), con
    // Protocol::Movement::WriteAction: como el original con el socket en −1, sin un GameServer abierto un aviso y nada.
    void SendAction(std::uint8_t direction, std::uint8_t action);
    // 0x61c210: el C1 1C F3 30 con las opciones (Protocol::Player::WriteOptionData), en claro. Lo piden el menú
    // de Esc (0x624036, 0x6247ee y 0x624eec) y la entrada a los mapas 30 y 31.
    [[nodiscard]] Core::Expected<void, std::string> SendOptionData(const Protocol::Player::OptionBody& body);
    void RequestGate(std::uint8_t gate);
    void ConfirmTeleport();
    void RequestCrywolfState();
    // El chat (C1 00) y el susurro (C1 02) que arma la entrada del chat (Protocol::Chat), como los demás de mundo: sin
    // un GameServer abierto, un aviso y nada. Lo que lleva no va al log.
    void SendChat(Protocol::Outgoing packet);
    // El B9 02 de 0x42a760 al cargar el 30 (Protocol::Movement::WriteCastleSiegeState).
    void RequestCastleSiegeState();
    // El 24 del ítem del cursor (Protocol::Items::WriteItemMove), en C3. Los dos rand() del envío los saca la
    // escena antes.
    [[nodiscard]] Core::Expected<void, std::string> SendItemMove(const Protocol::Items::ItemMove& move);
    // CL9 hito 5: el C1 05 22 (0x5650c0), el C1 06 23 (0x5dfe27) y el C1 06 26 (0x59ff10 y 0x5c4110), en C3. Los dos
    // rand() del envío los saca la escena antes.
    [[nodiscard]] Core::Expected<void, std::string> SendPickUp(std::uint16_t index);
    [[nodiscard]] Core::Expected<void, std::string> SendDrop(const Protocol::Items::Drop& drop);
    [[nodiscard]] Core::Expected<void, std::string> SendUseItem(const Protocol::Items::UseItem& use);
    // El C1 03 42 de 0x6599a0(4), al abrir la ventana de la party (Protocol::Party::WritePartyListRequest), en claro.
    void RequestPartyList();
    // Los C1 del castillo (Protocol::CastleSiege; CL9 hito 12), como los demás de mundo: sin un GameServer abierto, un
    // aviso y nada.
    void SendCastlePacket(Protocol::Outgoing packet);
    // Los C1 del gremio, de la alianza y de la guerra (Protocol::Guild; CL9 hito 8), como los demás de mundo: sin un
    // GameServer abierto, un aviso y nada.
    void SendGuildPacket(Protocol::Outgoing packet);
    // Los paquetes de las ventanas de los NPC (Protocol::Npc, CL9 hito 6), como los demás de mundo. Los rand()
    // del C3 los saca la escena antes.
    [[nodiscard]] Core::Expected<void, std::string> SendNpcWindowPacket(Protocol::Outgoing packet);
    // Las misiones y los NPC (CL9 hito 2), por el GS en el mundo. Los rand() del relleno y del serial de los C3 los
    // saca la escena antes. El C3 A0 de 0x63693a y 0x5676a6 (Protocol::Quests::WriteQuestListRequest).
    void RequestQuestList();
    // El C3 A2 de 0x419bd0 y 0x41a9e0 (Protocol::Quests::WriteSetQuest).
    void SendSetQuest(std::uint8_t quest, std::uint8_t state);
    // El C3 30 de la llegada a un NPC (0x5650c0, Protocol::Quests::WriteTalk).
    void SendTalk(std::int16_t key);
    // El C1 03 31 en claro de 0x419900, al cerrar la ventana de las misiones, y de cerrar un NPC de evento (0x658a18
    // y 0x658c0e, CL9 hito 11) (Protocol::Session::WriteWindowClose).
    void SendWindowClose();
    // CL9 hito 11: el C1 03 97 de SendMove con 0x78abb00 en 1 o 2 (Protocol::Events::WriteEventWindowLeave), en claro,
    // y el C1 06 AF 02 x y de 0x4fbee8 en Chaos Castle (Protocol::Events::WriteChaosCastleReposition), con el XOR
    // de 32.
    [[nodiscard]] Core::Expected<void, std::string> SendEventWindowLeave();
    [[nodiscard]] Core::Expected<void, std::string> SendChaosCastleReposition(std::uint8_t x, std::uint8_t y);
    // El C0 y los C1..C4 que mandan la ventana de amigos y sus cajas (Protocol::Messenger), como los demás de mundo.
    void SendFriendPacket(Protocol::Outgoing packet);
    // Los paquetes de mundo que arman los pasos de la UI para el comercio, la party y el duelo (CL9 hito 7), como los
    // demás de mundo: sin un GameServer abierto, un aviso y nada.
    void SendGamePacket(Protocol::Outgoing packet);
    // 0x4c609f: el 00 con la escena 2 (el login) pide la lista de servidores, C1 04 F4 02, por el socket que esté
    // abierto, sin mirar cuál es. En el CS es el saludo (OnConnectHello); acá, el que llega por el GS (Q-C511).
    void ResendServerListRequest();
    // 0x641203 y 0x63f9a0, al abrir y al cerrar los créditos: C1 04 F4 06 en claro por el socket que esté
    // abierto (0x6c82a0, el del ConnectServer mientras se ve la lista), sin mirar cuál es. Cerrado, nada:
    // el original no manda con el socket en −1.
    void SendCreditsNotice();

    // Las salas del chat con un amigo (P-C211). Sin esto (los tests que no las miran, sin red), abrir una deja un aviso
    // y la sala no se anota: lo que se le manda se descarta con otro.
    void EnableChatRooms(ChatRoomSockets sockets);
    // IChatRoomLinks. Cada sala es una Network::Connection con las claves del GameServer (lo que llega por ella pasa
    // por el mismo camino, 0x4e1d50); Poll las recorre después del GameServer, en el orden de las salas, como 0x49e510
    // recorre su mapa, y le da al sink un ChatRoomPacket por paquete y un ChatRoomClosed al cerrarse. Un paquete más
    // corto que lo que lee su handler se ignora con un aviso (Protocol::Messenger::CheckRoomPacket). Una que no llegó
    // a abrir se olvida; una abierta que se cerró queda anotada hasta CloseChatRoom (lo que se le manda, se descarta).
    // Cada ChatRoomPingPeriod desde la construcción, con alguna sala anotada, le da un ChatRoomPingDue.
    void OpenChatRoom(std::uint32_t room, std::int32_t window, std::string_view address) override;
    void SendToChatRoom(std::uint32_t room, Protocol::Outgoing packet) override;
    void CloseChatRoom(std::uint32_t room) override;
    // Las salas anotadas, para los tests.
    [[nodiscard]] std::size_t ChatRoomCount() const;

    // Cuántas veces se llamó a Start: lo que elige o manda alguien de afuera (el AutoLogin) es de
    // una vuelta, y con un Start empieza otra.
    [[nodiscard]] std::uint32_t StartCount() const;

    // La lista del F4 06, en el orden en que llegó, desde que llega hasta el próximo Start o la
    // próxima lista. Vacía antes.
    [[nodiscard]] std::span<const Protocol::Session::ServerEntry> ServerList() const;

    // En ChoosingServer, manda el F4 03 con `code` (0x645e10, el clic en un servidor de la lista).
    // El código no se mira contra la lista: lo da la ventana, que solo tiene los de la lista. En
    // otro estado, un aviso y nada.
    void ChooseServer(std::uint16_t code);

    // El código del último F4 03, desde ChooseServer hasta el próximo Start o un F4 05 (el servidor
    // ocupado, que vuelve a la lista).
    [[nodiscard]] std::optional<std::uint16_t> ChosenServer() const;

    // En WaitingCredentials, manda el login con `credentials` y el tick del reloj de ahora
    // (0x641bf0). Con unas que no entran, Failed (CredentialsTooLong). En otro estado, un aviso
    // sin ellas, y nada. Si el GS ya cerró y falta despachar Closed, tampoco cambia el estado ni
    // el resultado anterior. No las guarda.
    void SubmitCredentials(const FrontEnd::Credentials& credentials);

    // Por qué falló; std::nullopt si no está en Failed.
    [[nodiscard]] std::optional<Session::SessionFailure> Failure() const;

    // La dirección que dio el F4 03, desde que llegó hasta el próximo Start.
    [[nodiscard]] std::optional<Session::ServerAddress> GameServer() const;

    // El resultado del último F1 01, aceptado o no, desde que llegó hasta el próximo Start o el
    // próximo SubmitCredentials. Con WaitingCredentials, el rechazado: el aviso de la escena de
    // login (Ui::NoticeOfLoginResult).
    [[nodiscard]] std::optional<std::uint8_t> LoginResult() const;

    // Las velocidades de los keepalives que siguen. Hasta que se llame, las de un KeepaliveSpeeds
    // vacío. Valen también después de un Start: son de quien tiene el personaje (CL6).
    void SetKeepaliveSpeeds(const KeepaliveSpeeds& speeds);

    // En LoggedIn, manda el F3 00 (0x634e0e, cuando 0x634c60 pasa a la escena 4) y espera la lista.
    // En otro estado, un aviso y nada.
    void RequestCharacterList();

    // La vista del último F3 00, desde que llega hasta Start. Un slot repetido conserva su última
    // entrada, también durante el callback y después de un fallo de aplicación. El sink recibe
    // cada construcción cruda del paquete, en orden, sin deduplicar el evento.
    // std::nullopt antes de recibir la lista.
    [[nodiscard]] const std::optional<Protocol::FrontEnd::CharacterList>& Characters() const;

    // En ChoosingCharacter, elige al de `slot` si está en la lista; con std::nullopt o un lugar que
    // no está, a ninguno (el -1 de 0x6342c0). No manda nada. En otro estado, un aviso y nada.
    void ChooseCharacter(std::optional<std::uint8_t> slot);

    // El elegido, de la lista; nullptr si no hay. Vale hasta el próximo Start.
    [[nodiscard]] const Protocol::FrontEnd::CharacterEntry* ChosenCharacter() const;

    // En ChoosingCharacter con uno elegido, manda el F3 03 con su nombre (0x636290) y espera la
    // entrada. Sin elegido, o en otro estado, un aviso y nada.
    void EnterWorld();

    // En ChoosingCharacter, manda el F3 01 con `name` y la clase `characterClass` (de 0 a 4, la de la
    // vista previa: 0x63d990) y espera la respuesta. El nombre no va al log. Uno de más de 10 bytes o
    // con un cero, o en otro estado, un aviso y nada: los chequeos del nombre de antes (el largo y los
    // filtros) son de la ventana de crear.
    void CreateCharacter(std::string_view name, std::uint8_t characterClass);

    // El pkt[4] de la última respuesta del F3 01 (Protocol::FrontEnd::CharacterCreated, o el de un
    // aviso), desde que llega hasta el próximo CreateCharacter o Start. std::nullopt antes.
    [[nodiscard]] std::optional<std::uint8_t> CreateResult() const;

    // En ChoosingCharacter con uno elegido, manda el F3 02 con su nombre y los bytes del campo de la
    // ventana de borrar (0x643740), y espera la respuesta. El código no va al log. Sin elegido, o en
    // otro estado, un aviso y nada.
    void DeleteCharacter(std::span<const std::byte, Protocol::FrontEnd::DeleteCodeSize> code);

    // En ChoosingCharacter o InWorld, manda el pedido de salida F1 02 con `kind` (0x647f60, el C3 que arma
    // la ventana de Esc) y sigue en el mismo estado: lo que cambia es la respuesta (OnLogoutResult). Los
    // rand() de la CRT de 0x647f60 los saca quien lo pide. En otro estado, un aviso y nada.
    void RequestLogout(std::uint8_t kind);

    // El pkt[4] de la última respuesta del F3 02 (Protocol::FrontEnd::CharacterDeleted, o el de un
    // aviso), desde que llega hasta el próximo DeleteCharacter o Start. std::nullopt antes.
    [[nodiscard]] std::optional<std::uint8_t> DeleteResult() const;

private:
    // The rows name the handlers below.
    friend std::span<const Session::OpcodeRow> Session::GameServerOpcodes();
    friend std::span<const Session::OpcodeRow> Session::ConnectServerOpcodes();

    // Each row with a handler, and its copy to the ring before it.
    void RegisterTheRows(Protocol::Dispatcher& dispatcher, std::span<const Session::OpcodeRow> rows);

    // Los eventos de la conexión, en orden, hasta que un handler cambie o cierre la conexión.
    void HandleEvents();

    void OnOpened();
    void OnPacket(const Network::Packet& packet);
    void OnUndecryptable(const Network::Undecryptable& undecryptable);
    void OnClosed(Network::CloseReason reason);

    void OnConnectHello(const Network::Packet& packet);
    void OnServerList(const Network::Packet& packet);
    void OnServerAddress(const Network::Packet& packet);
    void OnServerBusy(const Network::Packet& packet);

    void OnGameHello(const Network::Packet& packet);
    void OnLoginResult(const Network::Packet& packet);
    void OnCharacterList(const Network::Packet& packet);
    void OnCreateResult(const Network::Packet& packet);
    void OnDeleteResult(const Network::Packet& packet);
    void OnWorldEntryReply(const Network::Packet& packet);
    void OnInventoryReply(const Network::Packet& packet);
    // CL9 hito 13: el B1 00, el cambio de servidor del mapa (0x4e5056 → 0x412b30).
    void OnMapServerMove(const Network::Packet& packet);
    // 0x4c1e20 con [0x5767928] distinto de 0: el saludo de un GameServer con el login ya mandado.
    void OnGameHelloAfterLogin(const Network::Packet& packet);
    void OnLogoutResult(const Network::Packet& packet);
    void ReturnToServerList(bool encrypted);
    void OnMainCheck(const Network::Packet& packet);
    // El F1 02 con 1, con `encrypted` en el flag del paquete.
    void ReturnToSelection(bool encrypted);
    // El keepalive con el tick de `now` y las velocidades de SetKeepaliveSpeeds.
    void SendKeepalive(Core::Duration now);

    // Abre la conexión a `address`, que cierra la que hubiera, con `keys` o sin claves.
    void Connect(const Session::ServerAddress& address, const std::optional<Network::ConnectionKeys>& keys);
    // Cierra la conexión, si no estaba cerrada, y pasa a Failed.
    void Fail(Session::SessionFailure failure);
    // Conserva el primer diagnóstico y corta el lote con la generación existente.
    bool CheckApplication(Core::Expected<void, std::string> applied);
    // No encola mensajes de juego en el socket del ConnectServer ni en una conexión cerrada.
    [[nodiscard]] Core::Expected<void, std::string> SendWorldPacket(Protocol::Outgoing outgoing);
    // Pasa a `state` desde ahora, para el tope de los Waiting*; no reinicia el timer global.
    void SetState(Session::SessionState state);

    // Si el estado es de los que hablan con el ConnectServer.
    [[nodiscard]] bool WithConnectServer() const;
    // "ConnectServer" o "GameServer", para el log, según con cuál habla el estado.
    [[nodiscard]] std::string_view ServerName() const;

    Network::Connection& m_connection;
    Core::IClock& m_clock;
    Core::Log& m_log;
    ISessionEventSink& m_eventSink;
    Network::ConnectionKeys m_keys;
    SessionSettings m_settings;
    std::uint32_t m_starts = 0;
    Protocol::Dispatcher m_connectServer;
    Protocol::Dispatcher m_gameServer;
    Session::SessionState m_state = Session::SessionState::Idle;
    Core::Duration m_stateSince{}; // desde cuándo está en m_state
    std::optional<Session::SessionFailure> m_failure;
    std::vector<Protocol::Session::ServerEntry> m_serverList;
    std::optional<std::uint16_t> m_chosenServer;
    std::optional<Session::ServerAddress> m_gameServerAddress;
    std::optional<std::uint8_t> m_loginResult;
    std::uint16_t m_playerIndex = 0;
    // [0x5767928] distinto de 0: 0x641cf5 lo pone en 1 al mandar el login y 0x4c2f46, 0x642810 lo vuelven a 0 (aquí,
    // Start). Con él, el B1 00 conecta con el otro servidor y el F1 00 toma el camino de 0x4c1e2c.
    bool m_loginSent = false;
    // 0x576792c: la cuenta del login, que vuelve en el B1 01. No va al log.
    std::string m_account;
    // +4 y +0x18 del objeto de 0x6eed7c: el último B1 00 (0x412aa0), hasta Start (0x4129d0 desde 0x4c2f4c).
    std::optional<Protocol::Session::MapServerMove> m_mapServerMove;
    std::optional<Protocol::FrontEnd::CharacterList> m_characters;
    std::optional<std::string> m_applicationFailure;
    // Solo durante el ApplyWorld de un F3 03: ahí vale PublishWorldEntry.
    bool m_applyingWorldEntry = false;
    std::optional<std::uint8_t> m_chosenSlot; // un lugar de m_characters
    std::optional<std::uint8_t> m_createResult;
    std::optional<std::uint8_t> m_deleteResult;
    std::optional<std::uint8_t> m_deletingSlot; // el lugar del F3 02 que salió
    struct ChatRoomLink
    {
        std::int32_t window = 0;
        bool opened = false;
        std::unique_ptr<Network::ISocket> socket;
        std::unique_ptr<Network::Connection> connection;
    };
    // Lo que llegó por cada sala, en orden.
    void PollTheChatRooms();
    ChatRoomSockets m_chatRoomSockets;
    std::map<std::uint32_t, ChatRoomLink> m_chatRooms;
    // Cambia con cada Connect y cada Fail: Poll deja de recorrer el lote si cambió.
    std::uint32_t m_generation = 0;
    Core::IntervalTimer m_keepalive{KeepalivePeriod};
    Core::IntervalTimer m_chatRoomPing{ChatRoomPingPeriod};
    KeepaliveSpeeds m_speeds;
};
} // namespace Client::App

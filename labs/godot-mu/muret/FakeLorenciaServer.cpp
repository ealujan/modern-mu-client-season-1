// A ConnectServer and a GameServer that only take MuRet's client into Lorencia, for the lab's video of MuRet's own
// engine (labs/godot-mu/README.md). They follow the script of Client/tests/support/FakeServers.cpp (the lab's wire,
// with FoxAnti's 0xAA on what the GameServer sends) and add the world entry of support/WorldEntryPackets.h. Each walk
// the client sends (the D3 of Protocol/Movement, A3 on the lab's wire) is printed as a line "walk {json}" with its Unix
// time and its cells, which the Godot project replays; everything else is dropped. Linux only: POSIX sockets.
// With a fifth argument "catalogo" (the interface catalog, capture_catalog.sh) the hero is a level 150 Dark Knight with
// gear, potions and zen, the chat is echoed back, and a few chat lines open the windows an NPC or the server opens
// ("abrir baul", "abrir tienda", "abrir caos", "abrir entrenador", "abrir evento", "abrir evento2", "abrir sangre",
// "abrir asedio", "abrir asedio2", "abrir mision", "abrir mision2", "abrir caballo", "abrir gremio",
// "abrir fichas" (to "abrir fichas4"), "aviso", "abrir inscripcion", "abrir caza" (to "abrir caza4"), "abrir arma",
// "abrir arma2", "abrir puerta", "pedir grupo", "pedir comercio", "en grupo", "chat en ventana", "con amigos", "abrir
// carta", "abrir chat", "con habilidades"); "soy maestro" makes
// the hero the master of a guild "MuRet" (and its member list answers the guild window), "con alianza" the same with
// "MuRet" heading an alliance of three guilds (the union list answers the guild window's alliance tab), "en guerra"
// the same at war with the guild "Aliados" (3 to 1).
#include "Core/Expected.h"
#include "Crypto/CryptoError.h"
#include "Crypto/SimpleModulusKeyFile.h"
#include "Network/Connection.h"
#include "Network/EncryptedPacket.h"
#include "Network/Packet.h"
#include "Network/PacketReader.h"
#include "Network/PacketSerials.h"
#include "Network/Xor32Packet.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Opcodes.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/Opcodes.h"

#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using Client::Network::ByteOf;
using Client::Network::Packet;
using Client::Network::PacketType;
namespace Protocol = Client::Protocol;
namespace FrontEnd = Client::Protocol::FrontEnd;

constexpr std::string_view Loopback = "127.0.0.1";
constexpr std::uint16_t DefaultConnectPort = 44405;
constexpr int PollMilliseconds = 20;
constexpr std::size_t ReadChunk = 4096;
constexpr std::size_t AddressHostSize = 16;
constexpr std::size_t OpcodeIndex = 2;
constexpr std::size_t SubcodeIndex = 3;
constexpr std::byte FoxAntiXor{0xAA};
constexpr std::uint8_t PlayerIndex = 5;
constexpr std::uint8_t DarkKnightClass = 0x20;
constexpr std::uint8_t NoEquipment = 0xFF;
constexpr std::uint8_t LorenciaMap = 0;
constexpr std::uint8_t CharacterLevel = 1;
// A character entry (support/CharacterPackets.h): the name, the level, the class and the equipment.
constexpr std::size_t EntryNameIndex = 1;
constexpr std::size_t EntryLevelIndex = 0xC;
constexpr std::size_t EntryClassIndex = 0xF;
constexpr std::size_t EntryEquipmentIndex = 0x10;
constexpr std::size_t EntryGuildIndex = 0x21;
// main.exe's D3, which the lab's FoxAnti layer sends as A3 (Client/src/app/App/LabXorRemapTables.h).
constexpr std::uint8_t LabWalkOpcode = 0xA3;
constexpr std::size_t WalkCellIndex = 3;
constexpr std::size_t WalkPathIndex = 5;
constexpr std::uint8_t NibbleMask = 0x0F;
constexpr unsigned int NibbleShift = 4;
constexpr std::uint8_t DirectionMask = 7;
// Protocol/Movement/Movement.cpp: the eight headings, 0 to 7, as cell steps.
constexpr std::array<std::array<int, 2>, 8> Directions{
    {{-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}}};

std::vector<std::byte> Bytes(std::initializer_list<int> values)
{
    std::vector<std::byte> bytes;
    bytes.reserve(values.size());
    for (const int value : values)
        bytes.push_back(static_cast<std::byte>(value));
    return bytes;
}

void Append(std::vector<std::byte>& bytes, std::string_view text)
{
    for (const char value : text)
        bytes.push_back(static_cast<std::byte>(value));
}

struct Options
{
    std::filesystem::path keys;
    std::uint16_t connectPort = DefaultConnectPort;
    std::uint8_t x = 0;
    std::uint8_t y = 0;
    std::string name = "MuRet";
    bool catalog = false;
};

// The catalog's hero: level 150, with level 150's experience bounds (GameHud.cpp DrawTheExperience) and 62 % of it.
constexpr std::uint8_t CatalogLevel = 150;
constexpr std::uint32_t CatalogExperienceBase = 35'077'580; // (149 + 9) x 149 x 149 x 10
constexpr std::uint32_t CatalogNextExperience = 35'775'000; // (150 + 9) x 150 x 150 x 10
constexpr std::uint32_t CatalogExperience = CatalogExperienceBase + 432'400;

void PutU16(std::vector<std::byte>& bytes, std::size_t at, std::uint32_t value)
{
    bytes[at] = static_cast<std::byte>(value & 0xFF);
    bytes[at + 1] = static_cast<std::byte>((value >> 8) & 0xFF);
}

void PutU32(std::vector<std::byte>& bytes, std::size_t at, std::uint32_t value)
{
    PutU16(bytes, at, value & 0xFFFF);
    PutU16(bytes, at + 2, value >> 16);
}

// The guild "MuRet"'s members, the 52 (0x4d7b60) the guild window asks for (C1 03 52): a C2 with the count at 5, the
// score at 8, the guild's name at 0xd and 0xd bytes a member from 0x18 (the name, the number, the server with bit 7
// when connected and the rank: 0x80 the master, 0x40 the assistant, 0x20 the battle master, 0 a member).
constexpr std::uint8_t GuildMembersOpcode = 0x52;
// The alliance list the guild window's alliance tab asks for (C1 03 E9, 0x4d9e50): a C2 with the count at 4, the result
// at 5 and 0x29 bytes a guild from 8 (a byte, the 32-byte mark and the 8-byte name).
constexpr std::uint8_t UnionListOpcode = 0xE9;
// The party window's list request (C1 03 42) and the party list the GS answers with.
constexpr std::uint8_t PartyListOpcode = 0x42;

std::vector<std::byte> GuildMembers()
{
    struct Member
    {
        std::string_view name;
        int server;
        int rank;
    };
    constexpr std::array<Member, 6> Members{{{"MuRet", 0x80, 0x80},
                                             {"Guerrera", 0x80, 0x40},
                                             {"Arquera", 0x81, 0x20},
                                             {"Mago", 0x00, 0x00},
                                             {"Caballero", 0x82, 0x00},
                                             {"Sanadora", 0x00, 0x00}}};
    constexpr std::size_t EntriesAt = 0x18;
    constexpr std::size_t EntrySize = 0x0D;
    std::vector<std::byte> packet = Bytes({0xC2, 0x00, 0x00, GuildMembersOpcode, 0x01, Members.size()});
    packet.resize(EntriesAt + EntrySize * Members.size());
    PutU32(packet, 8, 1250);
    for (std::size_t at = 0; at < 5; ++at)
        packet[0x0D + at] = static_cast<std::byte>(std::string_view("MuRet")[at]);
    for (std::size_t index = 0; index < Members.size(); ++index)
    {
        const std::size_t entry = EntriesAt + EntrySize * index;
        for (std::size_t at = 0; at < Members[index].name.size(); ++at)
            packet[entry + at] = static_cast<std::byte>(Members[index].name[at]);
        packet[entry + 0x0A] = static_cast<std::byte>(index);
        packet[entry + 0x0B] = static_cast<std::byte>(Members[index].server);
        packet[entry + 0x0C] = static_cast<std::byte>(Members[index].rank);
    }
    packet[1] = static_cast<std::byte>(packet.size() >> 8);
    packet[2] = static_cast<std::byte>(packet.size() & 0xFF);
    return packet;
}

// The alliance of "MuRet": its three guilds, each with its own striped mark (two colors of the palette).
std::vector<std::byte> UnionList()
{
    struct Guild
    {
        std::string_view name;
        int count;
        int colors;
    };
    constexpr std::array<Guild, 3> Guilds{{{"MuRet", 6, 0x5A}, {"Aliados", 9, 0x13}, {"Lorencia", 4, 0x7C}}};
    constexpr std::size_t EntriesAt = 8;
    constexpr std::size_t EntrySize = 0x29;
    std::vector<std::byte> packet = Bytes({0xC2, 0x00, 0x00, UnionListOpcode, Guilds.size(), 0x01, 0x00, 0x00});
    packet.resize(EntriesAt + EntrySize * Guilds.size());
    for (std::size_t index = 0; index < Guilds.size(); ++index)
    {
        const std::size_t entry = EntriesAt + EntrySize * index;
        packet[entry] = static_cast<std::byte>(Guilds[index].count);
        for (std::size_t at = 0; at < 32; ++at)
            packet[entry + 1 + at] = static_cast<std::byte>(at % 4 == 0 || at % 4 == 3 ? 0x22 : Guilds[index].colors);
        for (std::size_t at = 0; at < Guilds[index].name.size(); ++at)
            packet[entry + 0x21 + at] = static_cast<std::byte>(Guilds[index].name[at]);
    }
    packet[1] = static_cast<std::byte>(packet.size() >> 8);
    packet[2] = static_cast<std::byte>(packet.size() & 0xFF);
    return packet;
}

// An item's 7 bytes (Protocol/Items/InventoryList.cpp): type = group x 512 + index, its bit 8 in byte 3's 0x80 and the
// group in byte 5's high nibble; byte 1 holds the skill (0x80), the level (bits 3..6), the luck (4) and the option.
std::array<std::byte, 7> Item(int group, int index, int level = 0, int durability = 255, bool skill = false,
                              bool luck = false, int option = 0, int excellent = 0)
{
    const int type = group * 512 + index;
    return {static_cast<std::byte>(type & 0xFF),
            static_cast<std::byte>((skill ? 0x80 : 0) | ((level & 0xF) << 3) | (luck ? 4 : 0) | (option & 3)),
            static_cast<std::byte>(durability),
            static_cast<std::byte>((excellent & 0x3F) | ((type & 0x100) != 0 ? 0x80 : 0)),
            std::byte{0},
            static_cast<std::byte>((type >> 9) << 4),
            std::byte{0}};
}

struct Placed
{
    int slot;
    std::array<std::byte, 7> item;
};

// A list of placed items after a head: count at `countAt`, then the slot and the 7 bytes of each one.
std::vector<std::byte> PlacedList(std::vector<std::byte> head, std::size_t countAt, std::initializer_list<Placed> items)
{
    head[countAt] = static_cast<std::byte>(items.size());
    for (const Placed& placed : items)
    {
        head.push_back(static_cast<std::byte>(placed.slot));
        head.insert(head.end(), placed.item.begin(), placed.item.end());
    }
    // A C2's size, big-endian at 1 and 2.
    head[1] = static_cast<std::byte>((head.size() >> 8) & 0xFF);
    head[2] = static_cast<std::byte>(head.size() & 0xFF);
    return head;
}

// The world entry (F3 03) of support/WorldEntryPackets.h: 0x34 bytes, the cell, map 0, direction 0 and level-1 stats.
std::vector<std::byte> WorldEntry(const Options& options)
{
    constexpr std::size_t EntrySize = 0x34;
    constexpr std::size_t LifeOffset = 0x1A;
    constexpr std::size_t ManaOffset = 0x1E;
    constexpr std::uint8_t Points = 60;
    std::vector<std::byte> bytes(EntrySize, std::byte{0});
    const std::vector<std::byte> head =
        Bytes({0xC1, EntrySize, ByteOf(Protocol::CharacterOpcode), ByteOf(Protocol::Character::SelectSubcode),
               options.x, options.y, LorenciaMap, 0});
    std::ranges::copy(head, bytes.begin());
    for (const std::size_t offset : {LifeOffset, LifeOffset + 2, ManaOffset, ManaOffset + 2})
        bytes[offset] = std::byte{Points};
    if (options.catalog)
    {
        // support/WorldEntryPackets.h: experience 8, next 12, points 16, strength 18, agility 20, vitality 22,
        // energy 24, life 26 and 28, mana 30 and 32, AG 34 and 36, zen 40.
        PutU32(bytes, 8, CatalogExperience);
        PutU32(bytes, 12, CatalogNextExperience);
        PutU16(bytes, 16, 25);
        PutU16(bytes, 18, 380);
        PutU16(bytes, 20, 160);
        PutU16(bytes, 22, 220);
        PutU16(bytes, 24, 60);
        PutU16(bytes, 26, 2610);
        PutU16(bytes, 28, 3512);
        PutU16(bytes, 30, 410);
        PutU16(bytes, 32, 604);
        PutU16(bytes, 34, 2100);
        PutU16(bytes, 36, 2637);
        PutU32(bytes, 40, 1'234'567);
    }
    return bytes;
}

// The hero's inventory (F3 10, a C2 sent as C4): the Dragon set, a sword and shield, wings, a guardian angel (or a
// Dark Horse), two rings, potions for Q, W and E, jewels and a scroll.
std::vector<std::byte> CatalogInventory(bool horse = false)
{
    namespace Character = Protocol::Character;
    return PlacedList(
        Bytes({0xC2, 0x00, 0x06, ByteOf(Protocol::CharacterOpcode), ByteOf(Character::InventoryListSubcode), 0x00}), 5,
        {{0, Item(0, 14, 9, 80, true, true, 2)},  // Lightning Sword +9
         {1, Item(6, 13, 7, 80, false, true, 1)}, // Dragon Shield +7
         {2, Item(7, 1, 7, 70, false, false, 1)}, // Dragon set +7
         {3, Item(8, 1, 7, 70, false, true, 1)},
         {4, Item(9, 1, 7, 70, false, false, 1)},
         {5, Item(10, 1, 7, 70, false, false, 1, 1)},
         {6, Item(11, 1, 7, 70, false, false, 1)},
         {7, Item(12, 2, 0, 200, false, true, 1)}, // Wings of Satan
         {8, horse ? Item(13, 4, 0, 200) : Item(13, 0, 0, 200)}, // Dark Horse or Guardian Angel
         {10, Item(13, 8, 0, 200)},
         {11, Item(13, 9, 0, 200)},
         {12, Item(14, 3, 0, 3)}, // healing, mana, antidote
         {13, Item(14, 6, 0, 3)},
         {14, Item(14, 8, 0, 3)},
         {15, Item(14, 10, 0, 1)}, // Town Portal
         {20, Item(14, 13, 0, 1)}, // Bless, Soul, Chaos
         {21, Item(14, 14, 0, 1)},
         {22, Item(12, 15, 0, 1)}});
}

std::vector<std::byte> CharacterList(const Options& options)
{
    constexpr std::size_t ListHeaderSize = 7;
    std::vector<std::byte> entry(FrontEnd::EntrySize, std::byte{0});
    for (std::size_t index = 0; index < options.name.size() && index < FrontEnd::NameSize; ++index)
        entry[EntryNameIndex + index] = static_cast<std::byte>(options.name[index]);
    entry[EntryLevelIndex] = std::byte{options.catalog ? CatalogLevel : CharacterLevel};
    entry[EntryClassIndex] = std::byte{DarkKnightClass};
    const auto equipment = entry.begin() + EntryEquipmentIndex;
    std::fill(equipment, equipment + FrontEnd::EquipmentSize, std::byte{NoEquipment});
    entry[EntryGuildIndex] = std::byte{FrontEnd::NoGuildStatus};
    std::vector<std::byte> bytes =
        Bytes({0xC1, static_cast<int>(ListHeaderSize + entry.size()), ByteOf(Protocol::CharacterOpcode),
               ByteOf(Protocol::Character::ListSubcode), 0, 0, 1});
    bytes.insert(bytes.end(), entry.begin(), entry.end());
    return bytes;
}

// The lab's list (FakeServers.cpp): one server, code 0, which the client's FoxAnti layer turns into main.exe's F4 06.
std::vector<std::byte> LabServerList()
{
    return Bytes({0xC2, 0x00, 0x0A, ByteOf(Protocol::Session::ServerListOpcode),
                  ByteOf(Protocol::Session::ServerListRequestSubcode), 0x01, 0x00, 0x00, 0x00, 0xCC});
}

std::vector<std::byte> AddressReply(std::uint16_t port)
{
    std::vector<std::byte> bytes = Bytes(
        {0xC1, 0x16, ByteOf(Protocol::Session::ServerListOpcode), ByteOf(Protocol::Session::ServerSelectSubcode)});
    Append(bytes, Loopback);
    bytes.resize(bytes.size() + AddressHostSize - Loopback.size());
    const std::vector<std::byte> portBytes = Bytes({port & 0xFF, port >> 8});
    bytes.insert(bytes.end(), portBytes.begin(), portBytes.end());
    return bytes;
}

std::vector<std::byte> GameHello()
{
    std::vector<std::byte> bytes = Bytes({0xC1, 0x0C, ByteOf(Protocol::JoinOpcode), 0x00, 0x01, 0x00, PlayerIndex});
    Append(bytes, Client::Protocol::Session::ClientVersion);
    return bytes;
}

class Socket
{
public:
    Socket() = default;
    explicit Socket(int descriptor) : m_descriptor(descriptor) {}
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& other) noexcept : m_descriptor(std::exchange(other.m_descriptor, -1)) {}
    Socket& operator=(Socket&& other) noexcept
    {
        Close();
        m_descriptor = std::exchange(other.m_descriptor, -1);
        return *this;
    }
    ~Socket()
    {
        Close();
    }

    [[nodiscard]] int Descriptor() const
    {
        return m_descriptor;
    }
    [[nodiscard]] bool Open() const
    {
        return m_descriptor >= 0;
    }
    void Close()
    {
        if (m_descriptor >= 0)
            ::close(m_descriptor);
        m_descriptor = -1;
    }

private:
    int m_descriptor = -1;
};

std::optional<Socket> Listen(std::uint16_t port)
{
    Socket socket{::socket(AF_INET, SOCK_STREAM, 0)};
    const int yes = 1;
    ::setsockopt(socket.Descriptor(), SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    ::inet_pton(AF_INET, Loopback.data(), &address.sin_addr);
    if (::bind(socket.Descriptor(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 ||
        ::listen(socket.Descriptor(), 1) != 0)
        return std::nullopt;
    return socket;
}

// One connection: its bytes in, cut into packets.
struct Peer
{
    Socket socket;
    Client::Network::PacketReader reader;

    // Waits for room when the socket is full: a packet goes whole or the peer is closed.
    void Send(std::span<const std::byte> bytes)
    {
        std::size_t sent = 0;
        while (sent < bytes.size() && socket.Open())
        {
            const ssize_t now = ::send(socket.Descriptor(), bytes.data() + sent, bytes.size() - sent, MSG_NOSIGNAL);
            if (now > 0)
            {
                sent += static_cast<std::size_t>(now);
                continue;
            }
            pollfd room{socket.Descriptor(), POLLOUT, 0};
            if (now < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && ::poll(&room, 1, -1) > 0)
                continue;
            std::perror("send");
            socket.Close();
        }
    }

    // False when the client closed.
    bool Receive()
    {
        std::array<std::byte, ReadChunk> chunk{};
        const ssize_t read = ::recv(socket.Descriptor(), chunk.data(), chunk.size(), 0);
        if (read <= 0)
            return false;
        reader.Feed(std::span(chunk).first(static_cast<std::size_t>(read)));
        return true;
    }

    // A stream that does not cut into packets closes the peer.
    std::optional<Packet> Next()
    {
        auto next = reader.Next();
        if (next.HasValue())
            return std::move(next).Value();
        std::fputs("the client sent bytes that are not a packet: closing it\n", stderr);
        socket.Close();
        return std::nullopt;
    }
};

std::uint8_t ByteAt(const Packet& packet, std::size_t index)
{
    const std::span<const std::byte> bytes = packet.Bytes();
    return index < bytes.size() ? std::to_integer<std::uint8_t>(bytes[index]) : std::uint8_t{0xFF};
}

// The D3's cells as JSON: the first, then one per packed heading (WriteWalk's layout: the count in the low nibble of
// the first byte, then two headings a byte, high nibble first).
std::string WalkCells(const Packet& walk)
{
    int x = ByteAt(walk, WalkCellIndex);
    int y = ByteAt(walk, WalkCellIndex + 1);
    std::string cells = "[[" + std::to_string(x) + "," + std::to_string(y) + "]";
    const std::size_t steps = ByteAt(walk, WalkPathIndex) & NibbleMask;
    for (std::size_t step = 1; step <= steps; ++step)
    {
        const std::uint8_t packed = ByteAt(walk, WalkPathIndex + (step + 1) / 2);
        const unsigned int shift = step % 2 == 1 ? NibbleShift : 0u;
        const auto& delta = Directions[(packed >> shift) & DirectionMask];
        x += delta[0];
        y += delta[1];
        cells += ",[" + std::to_string(x) + "," + std::to_string(y) + "]";
    }
    return cells + "]";
}

class Servers
{
public:
    Servers(Options options, Client::Network::ConnectionKeys keys, Socket connectListener, Socket gameListener)
        : m_options(std::move(options)), m_keys(keys), m_connectListener(std::move(connectListener)),
          m_gameListener(std::move(gameListener))
    {
    }

    void Run()
    {
        while (true)
        {
            std::vector<pollfd> watched{{m_connectListener.Descriptor(), POLLIN, 0},
                                        {m_gameListener.Descriptor(), POLLIN, 0}};
            if (m_connect.socket.Open())
                watched.push_back({m_connect.socket.Descriptor(), POLLIN, 0});
            if (m_game.socket.Open())
                watched.push_back({m_game.socket.Descriptor(), POLLIN, 0});
            if (::poll(watched.data(), watched.size(), PollMilliseconds) < 0)
                return;
            if ((watched[0].revents & POLLIN) != 0)
                Accept(m_connectListener, m_connect, "ConnectServer");
            if ((watched[1].revents & POLLIN) != 0 && Accept(m_gameListener, m_game, "GameServer"))
                SendEncrypted(GameHello());
            Drain(m_connect, [this](const Packet& packet) { OnConnectPacket(packet); });
            Drain(m_game, [this](const Packet& packet) { OnGamePacket(packet); });
        }
    }

private:
    static bool Accept(const Socket& listener, Peer& peer, std::string_view who)
    {
        const int client = ::accept(listener.Descriptor(), nullptr, nullptr);
        if (client < 0)
            return false;
        ::fcntl(client, F_SETFL, ::fcntl(client, F_GETFL) | O_NONBLOCK);
        peer = Peer{Socket{client}, {}};
        std::printf("%.*s: client connected\n", static_cast<int>(who.size()), who.data());
        return true;
    }

    template <typename Handle> void Drain(Peer& peer, Handle handle)
    {
        if (!peer.socket.Open())
            return;
        pollfd ready{peer.socket.Descriptor(), POLLIN, 0};
        if (::poll(&ready, 1, 0) <= 0)
            return;
        if (!peer.Receive())
        {
            peer.socket.Close();
            return;
        }
        while (peer.socket.Open())
        {
            const std::optional<Packet> packet = peer.Next();
            if (!packet)
                return;
            handle(*packet);
        }
    }

    void OnConnectPacket(const Packet& packet)
    {
        namespace Session = Protocol::Session;
        const std::uint8_t opcode = ByteAt(packet, OpcodeIndex);
        const std::uint8_t subcode = ByteAt(packet, SubcodeIndex);
        if (opcode == ByteOf(Protocol::PetInfoOpcode))
            m_connect.Send(Bytes({0xC1, 0x04, 0x00, 0x01}));
        else if (opcode == ByteOf(Session::ServerListOpcode) && subcode == ByteOf(Session::ServerListRequestSubcode))
            m_connect.Send(LabServerList());
        else if (opcode == ByteOf(Session::ServerListOpcode) && subcode == ByteOf(Session::ServerSelectSubcode))
            m_connect.Send(AddressReply(static_cast<std::uint16_t>(m_options.connectPort + 1)));
    }

    // A C3/C4 decrypted, and a C1/C2 as it came; both without their XOR32.
    std::optional<Packet> Plain(const Packet& packet)
    {
        if (packet.Type() != PacketType::C3 && packet.Type() != PacketType::C4)
            return Client::Network::Xor32Decode(packet);
        auto decrypted = Client::Network::DecryptPacket(packet, m_keys.decryption, m_serials);
        if (!decrypted.HasValue())
        {
            std::fputs("a packet of the client does not decrypt with Dec1.dat: closing it\n", stderr);
            m_game.socket.Close();
            return std::nullopt;
        }
        return Client::Network::Xor32Decode(std::move(decrypted).Value().packet);
    }

    void OnGamePacket(const Packet& packet)
    {
        namespace Character = Protocol::Character;
        const std::optional<Packet> plain = Plain(packet);
        if (!plain)
            return;
        const std::uint8_t opcode = ByteAt(*plain, OpcodeIndex);
        const std::uint8_t subcode = ByteAt(*plain, SubcodeIndex);
        const bool character = opcode == ByteOf(Protocol::CharacterOpcode);
        if (opcode == ByteOf(Protocol::JoinOpcode) && subcode == ByteOf(Protocol::Join::LoginSubcode))
        {
            std::puts("GameServer: login accepted");
            SendEncrypted(
                Bytes({0xC1, 0x05, ByteOf(Protocol::JoinOpcode), ByteOf(Protocol::Join::LoginSubcode), 0x01}));
        }
        else if (character && subcode == ByteOf(Character::ListSubcode))
        {
            SendClear(CharacterList(m_options));
        }
        else if (opcode == ByteOf(Protocol::WalkOpcode) || opcode == LabWalkOpcode)
        {
            const std::chrono::duration<double> now = std::chrono::system_clock::now().time_since_epoch();
            std::printf("walk {\"epoch\": %.3f, \"cells\": %s}\n", now.count(), WalkCells(*plain).c_str());
        }
        else if (character && subcode == ByteOf(Character::SelectSubcode))
        {
            std::printf("GameServer: entering Lorencia at (%u, %u)\n", m_options.x, m_options.y);
            SendEncrypted(WorldEntry(m_options));
            // An empty inventory (F3 10): the hero wears the class's own parts.
            if (m_options.catalog)
                SendEncrypted(CatalogInventory());
            else
                SendEncrypted(Bytes({0xC2, 0x00, 0x06, ByteOf(Protocol::CharacterOpcode),
                                     ByteOf(Character::InventoryListSubcode), 0x00}));
        }
        else if (m_options.catalog && opcode == ByteOf(Protocol::ChatOpcode))
        {
            OnCatalogChat(*plain);
        }
        else if (m_options.catalog && m_guildMaster && opcode == GuildMembersOpcode)
        {
            SendClear(GuildMembers());
        }
        else if (m_options.catalog && m_inUnion && opcode == UnionListOpcode)
        {
            SendClear(UnionList());
        }
        else if (m_options.catalog && m_inParty && opcode == PartyListOpcode)
        {
            SendParty();
        }
        std::fflush(stdout);
    }

    // 42 (0x4d67e0): a party of four, the hero first (0x18 bytes a member: the name, the number, the map, the cell, the
    // life and the maximum at +0x10 and +0x14); then the 44 (0x4e4174) with each one's life in tenths.
    void SendParty()
    {
        struct Member
        {
            std::string_view name;
            int x;
            int y;
            std::uint32_t life;
            std::uint32_t maxLife;
        };
        constexpr std::array<Member, 4> Members{{{"MuRet", 170, 128, 2610, 2610},
                                                 {"Guerrera", 168, 130, 900, 1500},
                                                 {"Arquera", 172, 125, 300, 1200},
                                                 {"Mago", 140, 110, 1100, 1100}}};
        constexpr std::size_t MemberSize = 0x18;
        std::vector<std::byte> party = Bytes({0xC1, 0x00, PartyListOpcode, 0x01, Members.size()});
        party.resize(5 + MemberSize * Members.size());
        for (std::size_t index = 0; index < Members.size(); ++index)
        {
            const std::size_t at = 5 + MemberSize * index;
            for (std::size_t letter = 0; letter < Members[index].name.size(); ++letter)
                party[at + letter] = static_cast<std::byte>(Members[index].name[letter]);
            party[at + 0x0A] = static_cast<std::byte>(index);
            party[at + 0x0C] = static_cast<std::byte>(Members[index].x);
            party[at + 0x0D] = static_cast<std::byte>(Members[index].y);
            PutU32(party, at + 0x10, Members[index].life);
            PutU32(party, at + 0x14, Members[index].maxLife);
        }
        party[1] = static_cast<std::byte>(party.size());
        SendClear(party);
        std::vector<std::byte> life = Bytes({0xC1, 0x00, 0x44, Members.size()});
        for (std::size_t index = 0; index < Members.size(); ++index)
            life.push_back(static_cast<std::byte>((index << 4) | (Members[index].life * 10 / Members[index].maxLife)));
        life[1] = static_cast<std::byte>(life.size());
        SendClear(life);
    }

    // The catalog's chat: a few lines open what an NPC or the server opens; the rest comes back as the hero's chat.
    void OnCatalogChat(const Packet& packet)
    {
        constexpr std::size_t NameAt = 3;
        constexpr std::size_t NameSize = 10;
        constexpr std::size_t TextAt = NameAt + NameSize;
        const std::span<const std::byte> bytes = packet.Bytes();
        std::string text;
        for (std::size_t index = TextAt; index < bytes.size() && bytes[index] != std::byte{0}; ++index)
            text.push_back(static_cast<char>(bytes[index]));
        std::printf("GameServer: chat \"%s\"\n", text.c_str());
        const auto talk = [this](std::initializer_list<int> tail)
        {
            std::vector<std::byte> packet = Bytes({0xC1, 0x00, 0x30});
            for (const int value : tail)
                packet.push_back(static_cast<std::byte>(value));
            packet[1] = static_cast<std::byte>(packet.size());
            SendEncrypted(std::move(packet));
        };
        const auto list = [this](int grid, std::initializer_list<Placed> items)
        { SendClear(PlacedList(Bytes({0xC2, 0x00, 0x06, 0x31, grid, 0x00}), 5, items)); };
        if (text == "abrir baul")
        {
            talk({2});
            list(0, {{0, Item(7, 3, 5, 60)},
                     {2, Item(10, 3, 5, 60)},
                     {4, Item(11, 3, 5, 60)},
                     {16, Item(14, 13, 0, 1)},
                     {17, Item(14, 13, 0, 1)},
                     {18, Item(14, 14, 0, 1)},
                     {19, Item(12, 15, 0, 1)},
                     {24, Item(14, 3, 0, 3)},
                     {25, Item(14, 6, 0, 3)}});
            std::vector<std::byte> money = Bytes({0xC1, 0x0C, 0x81, 0x01});
            money.resize(0x0C);
            PutU32(money, 4, 3'500'000);
            PutU32(money, 8, 1'234'567);
            SendClear(money);
        }
        else if (text == "abrir tienda")
        {
            talk({0});
            list(0, {{0, Item(14, 0, 0, 1)},
                     {1, Item(14, 1, 0, 1)},
                     {2, Item(14, 2, 0, 1)},
                     {3, Item(14, 3, 0, 1)},
                     {4, Item(14, 4, 0, 1)},
                     {5, Item(14, 5, 0, 1)},
                     {6, Item(14, 6, 0, 1)},
                     {7, Item(14, 8, 0, 1)},
                     {8, Item(14, 10, 0, 1)},
                     {16, Item(7, 0, 0, 30)},
                     {18, Item(8, 0, 0, 30)},
                     {21, Item(9, 0, 0, 30)}});
        }
        else if (text == "abrir caos")
        {
            talk({3, 60, 40, 40, 40, 40, 40});
            list(3, {});
        }
        else if (text == "abrir entrenador")
        {
            talk({7});
            list(5, {});
        }
        else if (text == "abrir evento")
            talk({4});
        else if (text == "abrir evento2")
            talk({6});
        else if (text == "abrir sangre")
            talk({9});
        else if (text == "abrir asedio")
            talk({12, 1});
        else if (text == "abrir inscripcion")
        {
            // B2 00 (0x4e50bd), result 1: the siege's state 1 (registration open), its three dates (big-endian year,
            // month, day, hour, minute), the owner guild and master, and the seconds left (big-endian).
            std::vector<std::byte> state = Bytes({0xC1, 0x2E, 0xB2, 0x00, 0x01, 0x01});
            for (const int day : {10, 14, 18})
                for (const int value : {0x07, 0xEA, 12, day, 20, 0})
                    state.push_back(static_cast<std::byte>(value));
            state.resize(0x2E);
            for (std::size_t at = 0; at < 6; ++at)
                state[0x18 + at] = static_cast<std::byte>(std::string_view("Leones")[at]);
            for (std::size_t at = 0; at < 6; ++at)
                state[0x20 + at] = static_cast<std::byte>(std::string_view("Arthas")[at]);
            for (const auto& [at, value] : {std::pair{0x2A, 0x00}, {0x2B, 0x00}, {0x2C, 0x30}, {0x2D, 0x16}})
                state[static_cast<std::size_t>(at)] = static_cast<std::byte>(value);
            SendClear(state);
        }
        else if (text.starts_with("abrir caza"))
        {
            // B9 03 (0x4e07f0): the hunting zone's window, mode 3 (the castle's master), 1 allowed, 1 closed or 2, from
            // "abrir caza" to "abrir caza4"; the fee, the maximum and the step, little-endian.
            const int which = text.size() > 10 ? text.back() - '1' : 0;
            const int mode = which == 0 ? 3 : which == 3 ? 2 : 1;
            std::vector<std::byte> hunt = Bytes({0xC1, 0x14, 0xB9, 0x03, mode, which == 2 ? 0 : 1, 0x00, 0x00});
            hunt.resize(0x14);
            PutU32(hunt, 8, 30'000);
            PutU32(hunt, 0x0C, 300'000);
            PutU32(hunt, 0x10, 10'000);
            SendClear(hunt);
        }
        else if (text == "abrir arma" || text == "abrir arma2")
            // B7 00 (0x4e08a0), result 1: the siege weapon's window in mode 1 or 2, for a weapon with the hero's key.
            SendClear(Bytes({0xC1, 0x08, 0xB7, 0x00, 0x01, text == "abrir arma" ? 1 : 2, 0x00, PlayerIndex}));
        else if (text == "abrir puerta")
            // B2 11 (0x4e55c5), result 1: the gate lever's window, the gate being the hero (its key) for the lab.
            SendClear(Bytes({0xC1, 0x07, 0xB2, 0x11, 0x01, 0x00, PlayerIndex}));
        else if (text == "pedir grupo")
            // 40 (0x4e3f41): a party invitation, the inviter being the hero (its key, big-endian) for the lab.
            SendClear(Bytes({0xC1, 0x05, 0x40, 0x00, PlayerIndex}));
        else if (text == "chat en ventana")
        {
            // F3 30 (0x4dd570): the saved options with the chat log in its window, 6 lines (2 · 3) and 0.5 of
            // transparency; no skill on the keys and Q, W and E as the client starts (apple, small mana, antidote).
            std::vector<std::byte> options = Bytes({0xC1, 0x13, 0xF3, 0x30});
            options.resize(0x13, std::byte{0xFF});
            options[0x0E] = std::byte{0x00};
            options[0x0F] = std::byte{0x00};
            options[0x10] = std::byte{0x04};
            options[0x11] = std::byte{0x08};
            options[0x12] = std::byte{0x25};
            SendClear(std::move(options));
        }
        else if (text == "en grupo")
        {
            // The hero in a party of four: the 42 and the 44 now, and again for each list the party window asks for
            // (opening it empties the list and sends C1 03 42).
            m_inParty = true;
            SendParty();
        }
        else if (text == "pedir comercio")
        {
            // 36 (0x4d4af0), which must come encrypted: a trade request from "Guerrera" (10 bytes of name).
            std::vector<std::byte> request = Bytes({0xC1, 0x0D, 0x36});
            request.resize(0x0D);
            for (std::size_t at = 0; at < std::string_view("Guerrera").size(); ++at)
                request[3 + at] = static_cast<std::byte>(std::string_view("Guerrera")[at]);
            SendEncrypted(std::move(request));
        }
        else if (text == "soy maestro" || text == "con alianza" || text == "en guerra")
        {
            // The hero (key 5) as the master of the guild "MuRet": 65 (0x4d9260) with its guild and rank, then the 66
            // (0x4e42c7) with the guild's names and mark, which the 65 asks for.
            constexpr int GuildKey = 0x1234;
            std::vector<std::byte> viewport = Bytes({0xC2, 0x00, 0x11, 0x65, 0x01, GuildKey & 0xFF, GuildKey >> 8, 0x00,
                                                     0x00, 0x80, 0x00, 0x00, 0x80, PlayerIndex, 0x00, 0x00, 0x00});
            SendClear(viewport);
            std::vector<std::byte> info = Bytes({0xC1, 0x39, 0x66, 0x00, GuildKey & 0xFF, GuildKey >> 8, 0x00, 0x00});
            info.resize(0x39);
            m_inUnion = text == "con alianza";
            for (std::size_t at = 0; at < 5; ++at)
            {
                info[0x11 + at] = static_cast<std::byte>(std::string_view("MuRet")[at]);
                // The alliance's name at 9: the guild's own, so "MuRet" heads it.
                if (m_inUnion)
                    info[0x09 + at] = info[0x11 + at];
            }
            for (std::size_t at = 0; at < 32; ++at)
                info[0x19 + at] = static_cast<std::byte>(at % 4 == 0 || at % 4 == 3 ? 0x22 : 0x5A);
            SendClear(info);
            m_guildMaster = true;
            if (text == "en guerra")
            {
                // The rival's 66 (its name and mark, so the scoreboard finds its mark), then the war: 62 (0x4d8260)
                // with the rival's name at 3, the type at 0xb and the team at 0xc, and the score 64 (0x4e4400).
                constexpr int RivalKey = 0x2345;
                std::vector<std::byte> rival = Bytes({0xC1, 0x39, 0x66, 0x00, RivalKey & 0xFF, RivalKey >> 8, 0x00, 0x00});
                rival.resize(0x39);
                std::vector<std::byte> war = Bytes({0xC1, 0x0D, 0x62});
                war.resize(0x0D);
                for (std::size_t at = 0; at < 7; ++at)
                {
                    rival[0x11 + at] = static_cast<std::byte>(std::string_view("Aliados")[at]);
                    war[3 + at] = rival[0x11 + at];
                }
                for (std::size_t at = 0; at < 32; ++at)
                    rival[0x19 + at] = static_cast<std::byte>(at % 4 == 0 || at % 4 == 3 ? 0x22 : 0x13);
                SendClear(rival);
                SendClear(war);
                SendClear(Bytes({0xC1, 0x05, 0x64, 3, 1}));
            }
        }
        else if (text == "abrir asedio2")
        {
            // The Senior window with the castle's gates and statues alive (B3, 0x4dfc60): type, index, defense,
            // recovery, maximum life and life; the fifth gate is down.
            talk({12, 1});
            const auto npcs = [](int type, std::initializer_list<std::array<int, 6>> records)
            {
                std::vector<std::byte> npcList = Bytes({0xC2, 0x00, 0x00, 0xB3, 0x01, 0x00, 0x00, 0x00});
                npcList.resize(0x0C);
                PutU32(npcList, 8, static_cast<std::uint32_t>(records.size()));
                int index = 0;
                for (const auto& [defense, recovery, maximum, life, alive, unused] : records)
                {
                    const std::size_t at = npcList.size();
                    npcList.resize(at + 0x1C);
                    PutU32(npcList, at, static_cast<std::uint32_t>(type));
                    PutU32(npcList, at + 4, static_cast<std::uint32_t>(++index));
                    PutU32(npcList, at + 8, static_cast<std::uint32_t>(defense));
                    PutU32(npcList, at + 0xC, static_cast<std::uint32_t>(recovery));
                    PutU32(npcList, at + 0x10, static_cast<std::uint32_t>(maximum));
                    PutU32(npcList, at + 0x14, static_cast<std::uint32_t>(life));
                    npcList[at + 0x1A] = static_cast<std::byte>(alive);
                    static_cast<void>(unused);
                }
                npcList[1] = static_cast<std::byte>(npcList.size() >> 8U);
                npcList[2] = static_cast<std::byte>(npcList.size() & 0xFFU);
                return npcList;
            };
            // B2 08 (0x4e537b): the chaos and store taxes and the castle's money, big-endian.
            std::vector<std::byte> taxes = Bytes({0xC1, 0x0F, 0xB2, 0x08, 0x01, 0x03, 0x02});
            for (const int value : {0x00, 0x00, 0x00, 0x00, 0x05, 0xF5, 0xE1, 0x00})
                taxes.push_back(static_cast<std::byte>(value));
            SendClear(taxes);
            SendClear(npcs(0x115, {{1, 0, 800000, 560000, 1, 0},
                                   {0, 0, 500000, 500000, 1, 0},
                                   {2, 0, 1500000, 300000, 1, 0},
                                   {0, 0, 500000, 120000, 1, 0},
                                   {0, 0, 500000, 0, 0, 0},
                                   {3, 0, 1500000, 1500000, 1, 0}}));
            SendClear(npcs(0x11B, {{1, 2, 750000, 400000, 1, 0},
                                   {0, 0, 400000, 400000, 1, 0},
                                   {2, 1, 1300000, 900000, 1, 0},
                                   {3, 3, 1300000, 1300000, 1, 0}}));
        }
        else if (text.starts_with("abrir fichas"))
        {
            // 94 (0x4dd8a0): the event chip window of type 0 (Rena), 1 (stones), 2 (serial number) or 3 (Muto, with its
            // three numbers), from "abrir fichas", "abrir fichas2", "abrir fichas3" and "abrir fichas4".
            const int type = text.size() > 12 ? text.back() - '1' : 0;
            if (type == 3)
                SendClear(Bytes({0xC1, 0x0C, 0x94, 0x03, 0x07, 0x00, 0x0C, 0x00, 0x22, 0x00, 0x38, 0x00}));
            else
                SendClear(Bytes({0xC1, 0x06, 0x94, type, 0x07, 0x00}));
        }
        else if (text == "abrir gremio")
            SendClear(Bytes({0xC1, 0x03, 0x54})); // 54 (0x4e4279): the guild master's question.
        else if (text == "abrir caballo")
            SendEncrypted(CatalogInventory(true));
        else if (text == "abrir mision" || text == "abrir mision2")
        {
            // A0 (0x4ddad0): the quests' states, which also give the window the hero's class; then A1 (0x4ddb00): quest
            // 0's state, which opens the quest NPC's dialog: 3 asks for the zen, 1 for the items.
            SendClear(Bytes({0xC1, 0x05, 0xA0, 0x01, 0xFF}));
            SendClear(Bytes({0xC1, 0x05, 0xA1, 0x00, text == "abrir mision" ? 0xFF : 0xFD}));
        }
        else if (text == "con amigos")
        {
            // C0 (0x4dc010), C2: 2 letters of 50, three friends with their name (10) and place (server 0, offline
            // 0xff, server 3); then two letters in the list, C6 (0x4dc9e0): index, sender (6), date (0x10), time
            // (0x1b), subject (0x2e) and type (0x4e: 0 new, 1 read).
            const auto put = [](std::vector<std::byte>& out, std::size_t at, std::string_view name)
            {
                for (std::size_t index = 0; index < name.size(); ++index)
                    out[at + index] = static_cast<std::byte>(name[index]);
            };
            constexpr std::array<std::pair<std::string_view, int>, 3> Friends{
                {{"Guerrera", 0x00}, {"Mago", 0xFF}, {"Elfa", 0x03}}};
            std::vector<std::byte> friends =
                Bytes({0xC2, 0x00, 0x00, 0xC0, 0x02, 0x32, static_cast<int>(Friends.size())});
            for (const auto& [name, place] : Friends)
            {
                const std::size_t at = friends.size();
                friends.resize(at + 11);
                put(friends, at, name);
                friends[at + 10] = static_cast<std::byte>(place);
            }
            friends[1] = static_cast<std::byte>(friends.size() >> 8);
            friends[2] = static_cast<std::byte>(friends.size() & 0xFF);
            SendClear(std::move(friends));
            const auto letter = [&](std::uint32_t index, std::string_view from, std::string_view subject, int type)
            {
                std::vector<std::byte> row = Bytes({0xC1, 0x4F, 0xC6, 0x00});
                row.resize(0x4F);
                PutU16(row, 4, index);
                put(row, 6, from);
                put(row, 0x10, "2026-12-10");
                put(row, 0x1B, "21:30:00");
                put(row, 0x2E, subject);
                row[0x4E] = static_cast<std::byte>(type);
                SendClear(std::move(row));
            };
            letter(1, "Guerrera", "Vamos a Devias", 0);
            letter(2, "Elfa", "Gracias por la ayuda", 1);
        }
        else if (text == "con habilidades")
        {
            // F3 11 (0x4c5070): three skills of the Dark Knight in slots 0 to 2 (Falling Slash, Lunge, Uppercut);
            // each entry is the slot, the skill and a byte the client does not read.
            SendClear(Bytes({0xC1, 0x0F, 0xF3, 0x11, 0x03, 0x00, 0x00, 19, 0x00, 0x01, 20, 0x00, 0x02, 21, 0x00}));
        }
        else if (text == "abrir chat")
        {
            // CA (0x4dce10): the chat with "Guerrera" is open, room 1 at 127.0.0.1 (the lab has no chat server, so
            // its connection fails and the window stays empty), ticket 0, type 0 and result 1.
            std::vector<std::byte> answer = Bytes({0xC1, 0x24, 0xCA});
            answer.resize(0x24);
            const std::string_view address = "127.0.0.1";
            for (std::size_t at = 0; at < address.size(); ++at)
                answer[3 + at] = static_cast<std::byte>(address[at]);
            PutU16(answer, 0x12, 1);
            const std::string_view name = "Guerrera";
            for (std::size_t at = 0; at < name.size(); ++at)
                answer[0x19 + at] = static_cast<std::byte>(name[at]);
            answer[0x23] = std::byte{0x01};
            SendClear(std::move(answer));
        }
        else if (text == "abrir carta")
        {
            // C7 (0x4dcb70), C2: letter 1 from a Dark Knight (class 0x20, no gear, angle 0x10) with two lines.
            const std::string_view body = "Hola! Nos vemos en Devias a las 22.\nTrae pociones.";
            std::vector<std::byte> read = Bytes({0xC2, 0x00, 0x00, 0xC7});
            read.resize(0x1C + body.size());
            PutU16(read, 4, 1);
            PutU16(read, 6, static_cast<std::uint32_t>(body.size()));
            read[8] = std::byte{0x20};
            for (std::size_t at = 9; at < 0x1A; ++at)
                read[at] = std::byte{0xFF};
            read[0x1A] = std::byte{0x10};
            read[0x1B] = std::byte{0x00};
            for (std::size_t at = 0; at < body.size(); ++at)
                read[0x1C + at] = static_cast<std::byte>(body[at]);
            read[1] = static_cast<std::byte>(read.size() >> 8);
            read[2] = static_cast<std::byte>(read.size() & 0xFF);
            SendClear(std::move(read));
        }
        else if (text == "abrir comercio")
        {
            // 37 with 1: another player accepted (name at 4, level at 0x0E, guild at 0x10); then the other's items
            // (39: slot of the 8 x 4 grid at 3, the item at 4) and zen (3B: u32 at 4).
            std::vector<std::byte> accepted = Bytes({0xC1, 0x14, 0x37, 0x01});
            accepted.resize(0x14);
            const std::string_view other = "Guerrera";
            for (std::size_t index = 0; index < other.size(); ++index)
                accepted[4 + index] = static_cast<std::byte>(other[index]);
            PutU16(accepted, 0x0E, 142);
            SendClear(accepted);
            const auto offer = [this](int slot, const std::array<std::byte, 7>& item)
            {
                std::vector<std::byte> added = Bytes({0xC1, 0x0B, 0x39, slot});
                added.insert(added.end(), item.begin(), item.end());
                SendClear(added);
            };
            offer(0, Item(0, 13, 7, 70, true, true, 2)); // Double Blade +7
            offer(2, Item(14, 13, 0, 1));
            offer(3, Item(14, 14, 0, 1));
            offer(4, Item(12, 0, 0, 200, false, false, 1)); // Wings of Elf
            std::vector<std::byte> money = Bytes({0xC1, 0x08, 0x3B, 0x00});
            money.resize(0x08);
            PutU32(money, 4, 250'000);
            SendClear(money);
        }
        else if (text == "con estados")
        {
            // 19 (0x4cce2f), which must come encrypted, succeeded, the hero (its key) on itself: the skills that leave
            // a status icon (0x42a660) in its +0x78 (0x4b 0x200, 0x35 0x400, 0x40 0x800, 0x45 0x2000 on the source,
            // 0x46 0x4000).
            for (const int skill : {0x4b, 0x35, 0x40, 0x45, 0x46})
                SendEncrypted(Bytes({0xC1, 0x08, 0x19, skill, 0x00, PlayerIndex, 0x80, PlayerIndex}));
        }
        else if (text == "en duelo")
        {
            // AA (0x4dac90), accepted, with "Guerrera" (key 6), then AD (0x4e4dd1): the hero 3, she 1.
            std::vector<std::byte> start = Bytes({0xC1, 0x10, 0xAA, 0x01, 0x00, 0x06});
            Append(start, "Guerrera");
            start.resize(0x10);
            SendClear(std::move(start));
            SendClear(Bytes({0xC1, 0x09, 0xAD, 0x00, PlayerIndex, 0x00, 0x06, 0x03, 0x01}));
        }
        else if (text == "pedir duelo")
        {
            // AC (0x4e4d75): "Guerrera" (key 6) asks the hero for a duel.
            std::vector<std::byte> request = Bytes({0xC1, 0x0F, 0xAC, 0x00, 0x06});
            Append(request, "Guerrera");
            request.resize(0x0F);
            SendClear(std::move(request));
        }
        else if (text == "aviso")
        {
            std::vector<std::byte> notice = Bytes({0xC1, 0x00, 0x0D, 0x00});
            Append(notice, "Bienvenidos a MuRet: aviso del servidor");
            notice.push_back(std::byte{0});
            notice[1] = static_cast<std::byte>(notice.size());
            SendClear(notice);
        }
        else
        {
            std::vector<std::byte> echo = Bytes({0xC1, 0x00, 0x00});
            echo.insert(echo.end(), bytes.begin() + NameAt, bytes.begin() + TextAt);
            Append(echo, text);
            echo.push_back(std::byte{0});
            echo[1] = static_cast<std::byte>(echo.size());
            SendClear(echo);
        }
    }

    void SendClear(std::vector<std::byte> bytes)
    {
        for (std::byte& value : bytes)
            value ^= FoxAntiXor;
        m_game.Send(bytes);
    }

    void SendEncrypted(std::vector<std::byte> plain)
    {
        auto packet = Packet::FromBytes(std::move(plain));
        if (!packet.HasValue())
        {
            std::fputs("the GameServer built a packet that is not one\n", stderr);
            return;
        }
        auto encrypted = Client::Network::EncryptPacket(packet.Value(), m_keys.encryption, m_serials);
        if (!encrypted.HasValue())
        {
            const std::string_view error = Client::Crypto::CryptoErrorText(encrypted.Error());
            std::fprintf(stderr, "the GameServer cannot encrypt: %.*s\n", static_cast<int>(error.size()), error.data());
            return;
        }
        SendClear(std::move(encrypted).Value().TakeBytes());
    }

    Options m_options;
    Client::Network::ConnectionKeys m_keys;
    Socket m_connectListener;
    Socket m_gameListener;
    Peer m_connect;
    Peer m_game;
    Client::Network::PacketSerials m_serials;
    // "soy maestro" was said: the guild window's member list request (52) gets the guild's members.
    bool m_guildMaster = false;
    // "con alianza" was said: the alliance list request (E9) gets the alliance.
    bool m_inUnion = false;
    // "en grupo" was said: the party window's list request (42) gets the party.
    bool m_inParty = false;
};

std::vector<std::byte> ReadFile(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> chars{std::istreambuf_iterator<char>(file), {}};
    std::vector<std::byte> bytes(chars.size());
    std::ranges::transform(chars, bytes.begin(), [](char value) { return static_cast<std::byte>(value); });
    return bytes;
}

std::optional<Client::Network::ConnectionKeys> LoadServerKeys(const std::filesystem::path& folder)
{
    auto encryption = Client::Crypto::LoadEncryptionKey(ReadFile(folder / "Enc2.dat"));
    auto decryption = Client::Crypto::LoadDecryptionKey(ReadFile(folder / "Dec1.dat"));
    if (!encryption.HasValue() || !decryption.HasValue())
        return std::nullopt;
    return Client::Network::ConnectionKeys{encryption.Value(), decryption.Value()};
}

template <typename T> bool ParseNumber(std::string_view text, T& value)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size();
}

std::optional<Options> ParseOptions(int argc, char** argv)
{
    constexpr int ExpectedArguments = 5;
    if (argc < ExpectedArguments)
        return std::nullopt;
    Options options;
    options.keys = argv[1];
    if (!ParseNumber(std::string_view(argv[2]), options.connectPort) ||
        !ParseNumber(std::string_view(argv[3]), options.x) || !ParseNumber(std::string_view(argv[4]), options.y))
        return std::nullopt;
    options.catalog = argc > ExpectedArguments && std::string_view(argv[ExpectedArguments]) == "catalogo";
    return options;
}
} // namespace

int main(int argc, char** argv)
{
    const std::optional<Options> options = ParseOptions(argc, argv);
    if (!options)
    {
        std::fputs(
            "usage: GodotMuFakeServer <folder with Enc2.dat and Dec1.dat> <ConnectServer port> <x> <y> [catalogo]\n",
            stderr);
        return 2;
    }
    const auto keys = LoadServerKeys(options->keys);
    if (!keys)
    {
        std::fputs("cannot load Enc2.dat and Dec1.dat\n", stderr);
        return 1;
    }
    auto connectListener = Listen(options->connectPort);
    auto gameListener = Listen(static_cast<std::uint16_t>(options->connectPort + 1));
    if (!connectListener || !gameListener)
    {
        std::fputs("cannot listen on the two ports\n", stderr);
        return 1;
    }
    std::printf("listening on %u (ConnectServer) and %u (GameServer)\n", options->connectPort,
                options->connectPort + 1);
    std::fflush(stdout);
    Servers servers(*options, *keys, std::move(*connectListener), std::move(*gameListener));
    servers.Run();
    return 0;
}

// A ConnectServer and a GameServer that take MuRet's client into Lorencia with a crowd: 150 of Lorencia's monsters
// stand around the hero, sent as one C2 13 (Client/tests/support/ViewportPackets.h) right after the world entry. It is
// the scene whose frame costs Client/tools/crowd/crowd_stats.sh measures (Client/tools/crowd/README.md). It follows the
// script of Client/tests/support/FakeServers.cpp (the lab's wire, with FoxAnti's 0xAA on what the GameServer sends) and
// adds the world entry of support/WorldEntryPackets.h; everything else the client sends is dropped. Linux only: POSIX
// sockets.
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
#include "Tables/ItemCode.h"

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
constexpr std::uint8_t NoEquipment = 0xFF;
constexpr std::uint8_t LorenciaMap = 0;
constexpr std::uint8_t CharacterLevel = 1;
// A character entry (support/CharacterPackets.h): the name, the level and the equipment; its class byte stays 0.
constexpr std::size_t EntryNameIndex = 1;
constexpr std::size_t EntryLevelIndex = 0xC;
constexpr std::size_t EntryEquipmentIndex = 0x10;
constexpr std::size_t EntryGuildIndex = 0x21;
constexpr unsigned int NibbleShift = 4;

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
    // Items dropped around the hero after the crowd (--floor-items), for the frame cost of their names with Alt.
    std::uint16_t floorItems = 0;
};

// The entry cell, the GameServer's F3 03 for Lorencia's spawn.
constexpr std::uint8_t EntryX = 133;
constexpr std::uint8_t EntryY = 127;

// The world entry (F3 03) of support/WorldEntryPackets.h: 0x34 bytes, the cell, map 0, direction 0 and level-1 stats.
std::vector<std::byte> WorldEntry()
{
    constexpr std::size_t EntrySize = 0x34;
    constexpr std::size_t LifeOffset = 0x1A;
    constexpr std::size_t ManaOffset = 0x1E;
    constexpr std::uint8_t Points = 60;
    std::vector<std::byte> bytes(EntrySize, std::byte{0});
    const std::vector<std::byte> head =
        Bytes({0xC1, EntrySize, ByteOf(Protocol::CharacterOpcode), ByteOf(Protocol::Character::SelectSubcode), EntryX,
               EntryY, LorenciaMap, 0});
    std::ranges::copy(head, bytes.begin());
    for (const std::size_t offset : {LifeOffset, LifeOffset + 2, ManaOffset, ManaOffset + 2})
        bytes[offset] = std::byte{Points};
    return bytes;
}

// The crowd: Lorencia's monster types (Bull Fighter, Hound, Budge Dragon, Spider, Elite Bull Fighter, Lich, Giant,
// Skeleton) on the cells of a square around the hero, the hero's own cell left free, each facing another way.
constexpr std::size_t CrowdSize = 150;
constexpr int CrowdReach = 9;
constexpr std::uint16_t CrowdFirstKey = 0x0100;
constexpr std::size_t MonsterRecordSize = 0x10;
constexpr std::size_t ViewportHeaderSize = 5;
constexpr std::array<std::uint8_t, 8> CrowdTypes{0, 1, 2, 3, 4, 6, 7, 14};

std::vector<std::byte> CrowdMonsters()
{
    std::vector<std::array<int, 2>> cells;
    for (int dy = -CrowdReach; dy <= CrowdReach && cells.size() < CrowdSize; ++dy)
        for (int dx = -CrowdReach; dx <= CrowdReach && cells.size() < CrowdSize; ++dx)
            if ((dx != 0 || dy != 0) && (dx + dy) % 2 == 0)
                cells.push_back({EntryX + dx, EntryY + dy});
    const std::size_t size = ViewportHeaderSize + cells.size() * MonsterRecordSize;
    std::vector<std::byte> bytes(size);
    bytes[0] = std::byte{0xC2};
    bytes[1] = std::byte{static_cast<std::uint8_t>(size >> 8)};
    bytes[2] = std::byte{static_cast<std::uint8_t>(size & 0xFF)};
    bytes[3] = std::byte{0x13};
    bytes[4] = std::byte{static_cast<std::uint8_t>(cells.size())};
    for (std::size_t index = 0; index < cells.size(); ++index)
    {
        const std::size_t at = ViewportHeaderSize + index * MonsterRecordSize;
        const auto key = static_cast<std::uint16_t>((CrowdFirstKey + index) | 0x8000U);
        bytes[at] = std::byte{static_cast<std::uint8_t>(key >> 8)};
        bytes[at + 1] = std::byte{static_cast<std::uint8_t>(key & 0xFF)};
        bytes[at + 3] = std::byte{CrowdTypes[index % CrowdTypes.size()]};
        const auto x = static_cast<std::uint8_t>(cells[index][0]);
        const auto y = static_cast<std::uint8_t>(cells[index][1]);
        bytes[at + 8] = std::byte{x};
        bytes[at + 9] = std::byte{y};
        bytes[at + 0xA] = std::byte{x};
        bytes[at + 0xB] = std::byte{y};
        bytes[at + 0xC] = std::byte{static_cast<std::uint8_t>((index % 8) << NibbleShift)};
    }
    return bytes;
}

// A 20 with `count` items from the entry `first` on, on the cells around the hero: zen piles of different amounts, and
// one in ten a Jewel of Bless or a sword (support/WorldLabelScenes.cpp writes the same entries).
std::vector<std::byte> FloorItems(std::size_t first, std::size_t count)
{
    constexpr std::size_t Columns = 16;
    const std::uint16_t zen = Client::Tables::Word(Client::Tables::ItemCodes::Zen);
    const std::uint16_t jewel = Client::Tables::Word(Client::Tables::ItemCodes::JewelOfBless);
    const std::uint16_t sword = Client::Tables::Word(Client::Tables::ItemCodeOf(Client::Tables::ItemGroup::Swords, 0));
    std::vector<std::byte> bytes = Bytes({0xC2, 0x00, 0x00, 0x20, static_cast<int>(count)});
    for (std::size_t index = first; index < first + count; ++index)
    {
        const std::uint16_t item = index % 10 != 9 ? zen : (index % 20 == 9 ? jewel : sword);
        const bool isZen = item == zen;
        const std::size_t amount = 1000 + index;
        const int x = EntryX - static_cast<int>(Columns / 2) + static_cast<int>(index % Columns);
        const int y = EntryY - static_cast<int>(Columns / 2) + static_cast<int>(index / Columns % Columns);
        const std::vector<std::byte> entry =
            Bytes({static_cast<int>(index >> 8), static_cast<int>(index & 0xff), x, y, item & 0xff,
                   isZen ? static_cast<int>(amount >> 16 & 0xff) : 0, isZen ? static_cast<int>(amount >> 8 & 0xff) : 20,
                   (item >> 1) & 0x80, isZen ? static_cast<int>(amount & 0xff) : 0, (item >> 5) & 0xf0, 0});
        bytes.insert(bytes.end(), entry.begin(), entry.end());
    }
    bytes[1] = static_cast<std::byte>(bytes.size() >> 8);
    bytes[2] = static_cast<std::byte>(bytes.size() & 0xff);
    return bytes;
}

std::vector<std::byte> CharacterList()
{
    constexpr std::size_t ListHeaderSize = 7;
    constexpr std::string_view HeroName = "MuRet";
    std::vector<std::byte> entry(FrontEnd::EntrySize, std::byte{0});
    for (std::size_t index = 0; index < HeroName.size() && index < FrontEnd::NameSize; ++index)
        entry[EntryNameIndex + index] = static_cast<std::byte>(HeroName[index]);
    entry[EntryLevelIndex] = std::byte{CharacterLevel};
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
            SendClear(CharacterList());
        }
        else if (character && subcode == ByteOf(Character::SelectSubcode))
        {
            std::printf("GameServer: entering Lorencia at (%u, %u)\n", EntryX, EntryY);
            SendEncrypted(WorldEntry());
            // An empty inventory (F3 10): the hero wears the class's own parts.
            SendClear(CrowdMonsters());
            std::puts("GameServer: the crowd is in");
            DropTheFloorItems();
        }
        std::fflush(stdout);
    }

    // The count of a 20 is one byte.
    void DropTheFloorItems()
    {
        constexpr std::size_t InAPacket = 200;
        const std::size_t all = m_options.floorItems;
        for (std::size_t first = 0; first < all; first += InAPacket)
            SendClear(FloorItems(first, std::min(InAPacket, all - first)));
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
    constexpr int RequiredArguments = 3;
    constexpr int WithFloorItems = 5;
    // The floor's table (0x77f46c8) holds 1000.
    constexpr std::uint16_t MaxFloorItems = 1000;
    if (argc != RequiredArguments && argc != WithFloorItems)
        return std::nullopt;
    Options options;
    options.keys = argv[1];
    if (!ParseNumber(std::string_view(argv[2]), options.connectPort))
        return std::nullopt;
    if (argc == WithFloorItems &&
        (std::string_view(argv[3]) != "--floor-items" || !ParseNumber(std::string_view(argv[4]), options.floorItems) ||
         options.floorItems > MaxFloorItems))
        return std::nullopt;
    return options;
}
} // namespace

int main(int argc, char** argv)
{
    const std::optional<Options> options = ParseOptions(argc, argv);
    if (!options)
    {
        std::fputs("uso: CrowdServer <carpeta con Enc2.dat y Dec1.dat> <puerto del ConnectServer> "
                   "[--floor-items <0 a 1000>]\n",
                   stderr);
        return 2;
    }
    const auto keys = LoadServerKeys(options->keys);
    if (!keys)
    {
        std::fputs("no se pueden cargar Enc2.dat y Dec1.dat\n", stderr);
        return 1;
    }
    auto connectListener = Listen(options->connectPort);
    auto gameListener = Listen(static_cast<std::uint16_t>(options->connectPort + 1));
    if (!connectListener || !gameListener)
    {
        std::fputs("no se pueden abrir los dos puertos\n", stderr);
        return 1;
    }
    std::printf("listening on %u (ConnectServer) and %u (GameServer)\n", options->connectPort,
                options->connectPort + 1);
    std::fflush(stdout);
    Servers servers(*options, *keys, std::move(*connectListener), std::move(*gameListener));
    servers.Run();
    return 0;
}

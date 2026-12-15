#include "Gui/BarWindows.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Kernel/ActorState.h"
#include "Kernel/DuelState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/WorldState.h"
#include "Movement/GameMovementState.h"
#include "Network/Packet.h"
#include "Kernel/WindowLayouts.h"
#include "Party/PartyView.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Ui/ChatInput.h"
#include "Ui/PanelRegistry.h"
#include "Ui/GameUiState.h"
#include "support/BarArt.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PartyScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/ViewportPackets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// The party, the commands and the duel in a game scene (social Task 2): the presses on their buttons and the packets
// they send, as the ported rectangles did them.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::Gesture;
using Client::Tests::ScenePress;

std::filesystem::path PartyData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "party" / name;
}

constexpr std::string_view PressesHeader =
    "social Task 2, Step 1: each frame of the presses on the party, the commands and the duel "
    "(test_party_scenes.cpp's\n"
    "stretches) at 1920 x 1080 (the Right canvas, and the Hud's for the duel request), recorded with the ported\n"
    "rectangles at 1a5b02bc: the state after the step, the rand() after the draw with the texts it drew, the packets\n"
    "the GameServer got, and the probe.";

// The party window's corner is (450, 0): the kick button of slot s is (590, 55 + 35 s) and 24 square, the close button
// (475, 395) and 24 square. The commands' corner is the same: command c's button is (495, 53 + 28 c), 108 by 20 (the
// step takes it between its edges). The player is picked with the mouse at (280, 240) of the Right canvas.
constexpr float KickLeft = 590.0f;
constexpr float KickTop = 55.0f;
constexpr float KickStep = 35.0f;
constexpr float KickSize = 24.0f;
constexpr float CloseLeft = 475.0f;
constexpr float CloseTop = 395.0f;
constexpr float ButtonLeft = 495.0f;
constexpr float ButtonTop = 53.0f;
constexpr float ButtonStep = 28.0f;
constexpr float ButtonWidth = 108.0f;
constexpr float ButtonHeight = 20.0f;
constexpr float PlayerX = 280.0f;
constexpr float PlayerY = 240.0f;
constexpr std::uint16_t PlayerKey = 0x0456;
// The duel request's buttons, in the Hud canvas: yes 0xed..0x133 and no 0x14c..0x192 across, 0xfa..0x10f down.
constexpr float YesLeft = 237.0f;
constexpr float NoLeft = 332.0f;
constexpr float DuelButtonTop = 250.0f;
constexpr float DuelButtonWidth = 70.0f;
constexpr float DuelButtonHeight = 21.0f;

ScenePress At(Gesture gesture, float x, float y, const char* note, Key key = Key{})
{
    return {gesture, Canvas::Right, {x, y}, key, note};
}

ScenePress AtTheHud(Gesture gesture, float x, float y, const char* note)
{
    return {gesture, Canvas::Hud, {x, y}, Key{}, note};
}

// The middle of command c's button.
ScenePress Button(Gesture gesture, int command, const char* note)
{
    return At(gesture, ButtonLeft + 20.0f, ButtonTop + ButtonStep * static_cast<float>(command) + 10.0f, note);
}

// A server packet the scene is given between presses.
struct Packet
{
    std::vector<std::byte> bytes;
    const char* note = "";
};

using Beat = std::variant<ScenePress, Packet>;

std::vector<std::byte> BytesOf(std::initializer_list<int> values)
{
    std::vector<std::byte> bytes;
    for (const int value : values)
        bytes.push_back(static_cast<std::byte>(value));
    return bytes;
}

// The C1 42 with the three members Tejon, Brezal and Zorzal, numbered 1, 2 and 3, in the order of PartyScenes.h.
Packet ThePartyList()
{
    struct Member
    {
        std::string_view name;
        std::uint8_t map;
        std::uint8_t x;
        std::uint8_t y;
        std::uint32_t life;
        std::uint32_t maxLife;
    };
    constexpr std::array<Member, 3> Members{
        {{"Tejon", 0, 130, 120, 50, 100}, {"Brezal", 2, 5, 7, 300, 200}, {"Zorzal", 10, 200, 9, 1, 3}}};
    constexpr int MemberSize = 24;
    std::vector<std::byte> bytes = BytesOf({0xc1, 5 + MemberSize * 3, 0x42, 1, 3});
    std::uint8_t number = 1;
    for (const Member& member : Members)
    {
        std::array<std::byte, MemberSize> record{};
        for (std::size_t at = 0; at < member.name.size(); ++at)
            record[at] = static_cast<std::byte>(member.name[at]);
        record[0xa] = static_cast<std::byte>(number++);
        record[0xb] = static_cast<std::byte>(member.map);
        record[0xc] = static_cast<std::byte>(member.x);
        record[0xd] = static_cast<std::byte>(member.y);
        for (std::size_t byte = 0; byte < 4; ++byte)
        {
            record[0x10 + byte] = static_cast<std::byte>((member.life >> (8 * byte)) & 0xffu);
            record[0x14 + byte] = static_cast<std::byte>((member.maxLife >> (8 * byte)) & 0xffu);
        }
        bytes.insert(bytes.end(), record.begin(), record.end());
    }
    return {std::move(bytes), "list-arrives"};
}

Packet TheInvitation()
{
    return {BytesOf({0xc1, 5, 0x40, PlayerKey >> 8, PlayerKey & 0xff}), "invitation-arrives"};
}

std::vector<std::byte> WithName(std::vector<std::byte> head, std::string_view name)
{
    constexpr std::size_t NameSize = 10;
    for (std::size_t at = 0; at < NameSize; ++at)
        head.push_back(at < name.size() ? static_cast<std::byte>(name[at]) : std::byte{0});
    return head;
}

Packet TheDuelRequest()
{
    return {WithName(BytesOf({0xc1, 15, 0xac, PlayerKey >> 8, PlayerKey & 0xff}), "Brezal"), "duel-request-arrives"};
}

Packet TheDuelStarts()
{
    return {WithName(BytesOf({0xc1, 16, 0xaa, 1, PlayerKey >> 8, PlayerKey & 0xff}), "Brezal"), "duel-starts"};
}

Packet TheDuelScoreArrives()
{
    return {BytesOf({0xc1, 9, 0xad, PlayerKey >> 8, PlayerKey & 0xff, 0x01, 0x00, 3, 1}), "duel-score-arrives"};
}

// How the hero and the player stand for the guild commands.
enum class Guilds : std::uint8_t
{
    None,
    Join,
    Masters,
};

// A stretch: what the world is like at its start and what is played. Each from a world of its own, one after the other.
struct Stretch
{
    std::string name;
    Guilds guilds = Guilds::None;
    // The hero is the second of the party, not its leader.
    bool second = false;
    // The corners the windows have as the frame starts: never drawn (0, 0).
    bool neverDrawn = false;
    std::vector<Beat> beats;
};

// The party: P, the list, the hovers, the kick of the second, the close button, the closed list's rows and P again.
Stretch TheParty()
{
    return {
        "party",
        Guilds::None,
        false,
        false,
        {At(Gesture::Hover, 200.0f, 200.0f, "world"), At(Gesture::Key, 200.0f, 200.0f, "open-with-p", Key::P),
         At(Gesture::Hover, 500.0f, 250.0f, "window-empty"), ThePartyList(),
         At(Gesture::Hover, 500.0f, 250.0f, "window"), At(Gesture::Hover, KickLeft + 5.0f, 60.0f, "kick-0"),
         At(Gesture::Hover, KickLeft + 5.0f, 95.0f, "kick-1"), At(Gesture::Hover, KickLeft + 5.0f, 130.0f, "kick-2"),
         At(Gesture::Left, KickLeft + 5.0f, 95.0f, "kick-the-second"),
         At(Gesture::Hover, CloseLeft + 5.0f, CloseTop + 5.0f, "close-help"),
         At(Gesture::Left, CloseLeft + 5.0f, CloseTop + 5.0f, "close"), At(Gesture::Hover, 600.0f, 15.0f, "list-row-0"),
         At(Gesture::Hover, 600.0f, 34.0f, "list-row-1"), At(Gesture::Hover, 600.0f, 53.0f, "list-row-2"),
         At(Gesture::Hover, 200.0f, 200.0f, "world-again"), At(Gesture::Key, 200.0f, 200.0f, "open-again", Key::P),
         At(Gesture::Key, 200.0f, 200.0f, "close-with-p", Key::P)}};
}

// The hero is the second of the party: only the own kick button is there, and it leaves.
Stretch TheSecond()
{
    return {"second",
            Guilds::None,
            true,
            false,
            {At(Gesture::Key, 200.0f, 200.0f, "open-with-p", Key::P), ThePartyList(),
             At(Gesture::Hover, KickLeft + 5.0f, 60.0f, "kick-0-not-mine"),
             At(Gesture::Left, KickLeft + 5.0f, 60.0f, "press-kick-0"),
             At(Gesture::Hover, KickLeft + 5.0f, 95.0f, "kick-1-mine"),
             At(Gesture::Left, KickLeft + 5.0f, 130.0f, "press-kick-2"),
             At(Gesture::Left, KickLeft + 5.0f, 95.0f, "leave")}};
}

// A press one unit inside and one outside each side of a box of `width` by `height` at (left, top): the mouse takes the
// pixel the point maps to, truncated, and the game's unit is that pixel back, truncated, so a whole unit x lands one
// unit lower on the Right canvas at 1920 x 1080 and the x of an edge is given as the .5 that lands on its own unit.
// `first` is the first unit inside by each side: 0 for a box that takes its edges (left <= x < left + width) and 1 for
// the commands' strict sides (left < x < left + width).
struct Edge
{
    float x;
    float y;
    std::string note;
};

std::vector<Edge> EdgesOf(float left, float top, float width, float height, float first)
{
    const float midX = left + width / 2.0f + 0.5f;
    const float midY = top + height / 2.0f + 0.5f;
    return {{left + first + 0.5f, midY, "left-in"},   {left + first - 0.5f, midY, "left-out"},
            {left + width - 0.5f, midY, "right-in"},  {left + width + 0.5f, midY, "right-out"},
            {midX, top + first + 0.5f, "top-in"},     {midX, top + first - 0.5f, "top-out"},
            {midX, top + height - 0.5f, "bottom-in"}, {midX, top + height + 0.5f, "bottom-out"}};
}

// Each edge of two kick buttons and of the close button pressed from an open party with its list, each from a world of
// its own.
std::vector<Stretch> ThePartyEdges()
{
    std::vector<Stretch> stretches;
    const auto add = [&stretches](const std::string& name, const Edge& edge)
    {
        stretches.push_back(
            {std::format("party-edge {} {}", name, edge.note),
             Guilds::None,
             false,
             false,
             {At(Gesture::Key, 200.0f, 200.0f, "open-with-p", Key::P), ThePartyList(),
              At(Gesture::Hover, 200.0f, 200.0f, "away"), At(Gesture::Left, edge.x, edge.y, edge.note.c_str())}});
    };
    for (const Edge& edge : EdgesOf(KickLeft, KickTop, KickSize, KickSize, 0.0f))
        add("kick-0", edge);
    for (const Edge& edge : EdgesOf(KickLeft, KickTop + 2.0f * KickStep, KickSize, KickSize, 0.0f))
        add("kick-2", edge);
    for (const Edge& edge : EdgesOf(CloseLeft, CloseTop, KickSize, KickSize, 0.0f))
        add("close", edge);
    return stretches;
}

// D, the command chosen and used on the player two cells away with the right click.
Stretch TheCommand(int command, Guilds guilds)
{
    return {std::format("command-{}", command),
            guilds,
            false,
            false,
            {At(Gesture::Hover, 200.0f, 200.0f, "world"), At(Gesture::Key, 200.0f, 200.0f, "open-with-d", Key::D),
             At(Gesture::Hover, 550.0f, 300.0f, "window"), Button(Gesture::Left, command, "choose"),
             At(Gesture::Hover, PlayerX, PlayerY, "over-the-player"),
             At(Gesture::Right, PlayerX, PlayerY, "use-on-the-player"), At(Gesture::Hover, 200.0f, 200.0f, "away")}};
}

std::vector<Stretch> TheCommands()
{
    std::vector<Stretch> stretches;
    for (int command = 1; command <= 11; ++command)
    {
        Guilds guilds = Guilds::None;
        if (command == 5)
            guilds = Guilds::Join;
        if (command >= 6 && command <= 8)
            guilds = Guilds::Masters;
        stretches.push_back(TheCommand(command, guilds));
    }
    // Command 5 again with the hero already in a guild (the notice and the command back to none), and 6 without
    // masters (the 0xff notice).
    stretches.push_back(TheCommand(5, Guilds::Masters));
    stretches.push_back(TheCommand(6, Guilds::None));
    return stretches;
}

// Each edge of the strict buttons of commands 3 and 11 and of the close button, pressed with the window open.
std::vector<Stretch> TheCommandEdges()
{
    std::vector<Stretch> stretches;
    const auto add = [&stretches](const std::string& name, const Edge& edge)
    {
        stretches.push_back(
            {std::format("command-edge {} {}", name, edge.note),
             Guilds::None,
             false,
             false,
             {At(Gesture::Key, 200.0f, 200.0f, "open-with-d", Key::D), At(Gesture::Hover, 200.0f, 200.0f, "away"),
              At(Gesture::Left, edge.x, edge.y, edge.note.c_str())}});
    };
    for (const int command : {3, 11})
    {
        const float top = ButtonTop + ButtonStep * static_cast<float>(command);
        for (const Edge& edge : EdgesOf(ButtonLeft, top, ButtonWidth, ButtonHeight, 1.0f))
            add(std::format("button-{}", command), edge);
    }
    for (const Edge& edge : EdgesOf(CloseLeft, CloseTop, KickSize, KickSize, 0.0f))
        add("close", edge);
    return stretches;
}

// An invitation answered with Enter.
Stretch TheInvitationStretch()
{
    return {"invitation",
            Guilds::None,
            false,
            false,
            {At(Gesture::Hover, 200.0f, 200.0f, "world"), TheInvitation(),
             At(Gesture::Key, 200.0f, 200.0f, "answer-with-enter", Key::Enter),
             At(Gesture::Hover, 200.0f, 200.0f, "away")}};
}

// A duel request from the server, the hover over yes and yes; then another with no.
Stretch TheDuelStretch()
{
    return {"duel",
            Guilds::None,
            false,
            false,
            {AtTheHud(Gesture::Hover, 50.0f, 50.0f, "world"), TheDuelRequest(),
             AtTheHud(Gesture::Hover, 250.0f, 255.0f, "over-yes"), AtTheHud(Gesture::Left, 250.0f, 255.0f, "yes"),
             AtTheHud(Gesture::Hover, 50.0f, 50.0f, "away"), TheDuelRequest(),
             AtTheHud(Gesture::Hover, 350.0f, 255.0f, "over-no"), AtTheHud(Gesture::Left, 350.0f, 255.0f, "no")}};
}

// Each edge of the duel request's buttons, pressed with the request up.
std::vector<Stretch> TheDuelEdges()
{
    std::vector<Stretch> stretches;
    const auto add = [&stretches](const std::string& name, const Edge& edge)
    {
        stretches.push_back({std::format("duel-edge {} {}", name, edge.note),
                             Guilds::None,
                             false,
                             false,
                             {AtTheHud(Gesture::Hover, 50.0f, 50.0f, "away"), TheDuelRequest(),
                              AtTheHud(Gesture::Left, edge.x, edge.y, edge.note.c_str())}});
    };
    for (const Edge& edge : EdgesOf(YesLeft, DuelButtonTop, DuelButtonWidth, DuelButtonHeight, 0.0f))
        add("yes", edge);
    for (const Edge& edge : EdgesOf(NoLeft, DuelButtonTop, DuelButtonWidth, DuelButtonHeight, 0.0f))
        add("no", edge);
    return stretches;
}

// The duel starts and the score arrives: shown for 30 frames.
Stretch TheScoreStretch()
{
    return {"score",
            Guilds::None,
            false,
            false,
            {At(Gesture::Hover, 200.0f, 200.0f, "world"), TheDuelStarts(), TheDuelScoreArrives()}};
}

// P opens the party with the mouse at (100, 100) before the first draw: the step of the frame sees the window at (0,
// 0).
Stretch TheOpeningFrame()
{
    return {"opening-frame", Guilds::None, false, true, {}};
}

class PartyScenesTest : public Client::Tests::GuiScene
{
protected:
    Client::Kernel::ActorState m_heroHome;
    Client::Kernel::ActorState m_playerHome;
    decltype(Client::Kernel::WorldState{}.States().movement) m_movementHome;

    void TheWorld() override
    {
        m_world->OwnCharacter().level = 50;
        Client::Tests::PutName(m_world->Hero().name, "Tejon");
        AddThePlayer();
        m_heroHome = m_world->Hero();
        m_playerHome = m_world->Actors()[0];
        m_movementHome = m_world->States().movement;
    }

    // Brezal, a player of type 0x20a two cells from the hero, whom the mouse at (280, 240) of the Right canvas picks.
    void AddThePlayer()
    {
        constexpr int SettlingFrames = 40;
        const Client::Kernel::ActorState& hero = m_world->Hero();
        const auto x = static_cast<std::uint8_t>(hero.cellX + 2);
        const std::vector<Client::Tests::ViewportPlayerRecord> records{{.key = PlayerKey,
                                                                        .isNew = true,
                                                                        .x = x,
                                                                        .y = hero.cellY,
                                                                        .name = "Brezal",
                                                                        .targetX = x,
                                                                        .targetY = hero.cellY}};
        const Client::Network::Packet packet = Client::Tests::ViewportPlayersPacket(records);
        Receive(std::vector<std::byte>(packet.Bytes().begin(), packet.Bytes().end()));
        for (int step = 0; step < SettlingFrames; ++step)
            Run("settle");
    }

    // The world as a stretch starts: the windows closed, the party empty, the chat's fields and the duel as new.
    void StartAfresh(const Stretch& stretch)
    {
        // The clicks of a stretch walk the hero: each one starts with the hero and the player where they began.
        constexpr int SettlingFrames = 6;
        m_world->Hero() = m_heroHome;
        m_world->Actors()[0] = m_playerHome;
        m_world->States().movement = m_movementHome;
        for (int step = 0; step < SettlingFrames; ++step)
            Run("settle");
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->Hud().partyCount = 0;
        m_world->Party() = Client::Kernel::PartyState{};
        m_world->Duel() = Client::Kernel::DuelState{};
        m_world->GameUi().field78abad9 = 0;
        m_world->GameUi().mouseOnUi = 0;
        m_world->Mouse().pendingClick = false;
        m_world->ChatInput() = Client::Ui::ChatInputState{};
        m_world->GameUi().focusedList = 0;
        m_world->States().movement.followTarget = -1;
        if (stretch.neverDrawn)
        {
            m_world->Hud().partyX = 0;
            m_world->Hud().partyY = 0;
            m_world->Hud().commandsX = 0;
            m_world->Hud().commandsY = 0;
        }
        Client::Tests::PutName(m_world->Hero().name, stretch.second ? "Brezal" : "Tejon");
        TheGuilds(stretch.guilds);
    }

    // The hero and the player in the guilds the stretch's commands need (+0x368 and +0x1f2, and the hero's guild's
    // union, which is empty).
    void TheGuilds(Guilds guilds)
    {
        constexpr std::uint8_t Master = 0x80;
        constexpr std::uint8_t NoGuild = 0xff;
        constexpr std::uint16_t NoGuildWord = 0xffff;
        Client::Kernel::ActorState& hero = m_world->Hero();
        Client::Kernel::ActorState& player = m_world->Actors()[0];
        hero.guildStatus = NoGuild;
        hero.word1f2 = NoGuildWord;
        player.guildStatus = NoGuild;
        player.word1f2 = NoGuildWord;
        if (guilds == Guilds::Join)
        {
            player.guildStatus = Master;
            player.word1f2 = 2;
        }
        if (guilds == Guilds::Masters)
        {
            hero.guildStatus = Master;
            hero.word1f2 = 1;
            player.guildStatus = Master;
            player.word1f2 = 2;
        }
    }

    // The state after each frame: the party, the corners, the commands window's choice and states, the duel's two flags
    // and the chat's field and the follow target.
    [[nodiscard]] Client::Tests::Probe Probe()
    {
        return [this](const Client::Tests::GuiScene&)
        {
            constexpr std::int32_t Slots = 5;
            const Client::Ui::CommandsWindowState& window = m_world->Panels().delegated.commandsWindow;
            std::string members;
            const std::int32_t count = m_world->Hud().partyCount;
            for (std::int32_t at = 0; at < std::min(count, Slots); ++at)
            {
                for (const std::byte letter : m_world->Party().slots[static_cast<std::size_t>(at)].name)
                {
                    if (letter == std::byte{0})
                        break;
                    members.push_back(static_cast<char>(letter));
                }
                members.push_back(',');
            }
            std::string states;
            for (const std::uint8_t state : window.states)
                states += std::format("{:02x}", state);
            return std::format("party={}:{} party-corner={},{} commands={} commands-corner={},{} chosen={} target={} "
                               "states={} duel={},{} field={} follow={} sel={}",
                               count, members.empty() ? "-" : members, m_world->Hud().partyX, m_world->Hud().partyY,
                               m_world->Panels().delegated.commands, m_world->Hud().commandsX, m_world->Hud().commandsY,
                               window.chosen, window.target, states, m_world->Duel().active,
                               m_world->GameUi().field78abad9, static_cast<int>(m_world->ChatInput().field),
                               m_world->States().movement.followTarget, m_world->SelectedTargets()[2]);
        };
    }

    // One beat: a press or a packet with a frame after it.
    [[nodiscard]] std::vector<std::string> Played(const Beat& beat)
    {
        if (const auto* press = std::get_if<ScenePress>(&beat))
            return Play(*press, Probe());
        const auto& packet = std::get<Packet>(beat);
        Receive(packet.bytes);
        return {FrameLine(packet.note, Probe())};
    }

    // The frame P opens with the mouse at (100, 100) before the window's first draw, and a click there: the step sees
    // the window at the corner (0, 0), the click is the UI's and sends nothing.
    void AppendTheOpeningFrame(std::vector<std::string>& lines)
    {
        MoveTo(100.0f, 100.0f, Canvas::Right);
        lines.push_back(FrameLine("mouse-there", Probe()));
        Button(Client::Input::MouseButton::Left, true);
        Send({.kind = Client::Input::InputEvent::Kind::KeyDown, .key = Key::P});
        lines.push_back(FrameLine("open-and-click", Probe()));
        Button(Client::Input::MouseButton::Left, false);
        Send({.kind = Client::Input::InputEvent::Kind::KeyUp, .key = Key::P});
        lines.push_back(FrameLine("release", Probe()));
        lines.push_back(FrameLine("next", Probe()));
    }

    [[nodiscard]] std::vector<std::string> PlayedStretch(const Stretch& stretch)
    {
        constexpr int ScoreFrames = 30;
        StartAfresh(stretch);
        std::vector<std::string> lines;
        lines.push_back(std::format("stretch {}", stretch.name));
        for (const Beat& beat : stretch.beats)
        {
            for (std::string& line : Played(beat))
                lines.push_back(std::move(line));
        }
        if (stretch.name == "score")
        {
            for (int frame = 0; frame < ScoreFrames; ++frame)
                lines.push_back(FrameLine(std::format("score-{}", frame), Probe()));
        }
        if (stretch.name == "opening-frame")
            AppendTheOpeningFrame(lines);
        return lines;
    }

    [[nodiscard]] std::vector<std::string> PlayedAll(const std::vector<Stretch>& stretches)
    {
        std::vector<std::string> lines;
        for (const Stretch& stretch : stretches)
        {
            for (std::string& line : PlayedStretch(stretch))
                lines.push_back(std::move(line));
        }
        return lines;
    }

    static std::vector<Stretch> TheScript()
    {
        std::vector<Stretch> stretches{TheOpeningFrame(), TheParty(), TheSecond()};
        for (Stretch& stretch : ThePartyEdges())
            stretches.push_back(std::move(stretch));
        for (Stretch& stretch : TheCommands())
            stretches.push_back(std::move(stretch));
        for (Stretch& stretch : TheCommandEdges())
            stretches.push_back(std::move(stretch));
        stretches.push_back(TheInvitationStretch());
        stretches.push_back(TheDuelStretch());
        for (Stretch& stretch : TheDuelEdges())
            stretches.push_back(std::move(stretch));
        stretches.push_back(TheScoreStretch());
        return stretches;
    }
};

// Every press of the script does what it did with the ported rectangles (data/party/presses.txt).
TEST_F(PartyScenesTest, ThePressesDoWhatTheyDid)
{
    const std::vector<std::string> played = PlayedAll(TheScript());
    for (const std::string& differ : Client::Tests::CompareOrRecord(PartyData("presses.txt"), played, PressesHeader))
        ADD_FAILURE() << differ;
}

// The party panel opened without a draw yet: its corner is the .bss zero (0, 0) and the frame's step sees the window
// there. A click at (100, 100) is the UI's and does not reach the world, and the draw of that frame writes the corner.
TEST_F(PartyScenesTest, TheOpeningFrameKeepsTheStaleCorner)
{
    StartAfresh(TheOpeningFrame());
    m_world->Panels().party = 1;
    MoveTo(100.0f, 100.0f, Canvas::Right);
    Button(Client::Input::MouseButton::Left, true);
    const std::string line = FrameLine("open-and-click", Probe());
    EXPECT_NE(line.find("onUi=1"), std::string::npos) << line;
    EXPECT_NE(line.find("sent -"), std::string::npos) << line;
    EXPECT_NE(line.find("party-corner=450,0"), std::string::npos) << line;
    Button(Client::Input::MouseButton::Left, false);
}

// A test place that moves the kick buttons 10 units right: a press on the old place misses, one 10 to the right kicks
// (C1 04 43 with the second's number), in the frame after the draw that wrote the layout.
TEST_F(PartyScenesTest, AMovedLayoutMovesTheClicks)
{
    Client::Party::PartyPorts ports;
    ports.place = [](const Client::Party::PartyView&)
    {
        Client::Party::PartyPlace place;
        place.x = 450;
        for (Client::Kernel::LayoutBox& box : place.layout.kick)
            box.left += 10;
        return std::optional<Client::Party::PartyPlace>(place);
    };
    m_world->States().partyWindow.ports = &ports;
    StartAfresh(TheParty());
    std::vector<std::string> lines;
    const auto play = [&](const Beat& beat)
    {
        for (std::string& line : Played(beat))
            lines.push_back(std::move(line));
    };
    play(At(Gesture::Key, 200.0f, 200.0f, "open-with-p", Key::P));
    play(ThePartyList());
    play(At(Gesture::Hover, 500.0f, 250.0f, "window"));
    const std::size_t before = lines.size();
    play(At(Gesture::Left, KickLeft + 5.0f, 95.0f, "old-place"));
    for (std::size_t at = before; at < lines.size(); ++at)
        EXPECT_EQ(lines[at].find("c10443"), std::string::npos) << lines[at];
    const std::size_t after = lines.size();
    play(At(Gesture::Left, KickLeft + 15.0f, 95.0f, "new-place"));
    bool kicked = false;
    for (std::size_t at = after; at < lines.size(); ++at)
        kicked = kicked || lines[at].find("c1044302") != std::string::npos;
    EXPECT_TRUE(kicked);
    m_world->States().partyWindow.ports = nullptr;
}

// The same hero with the skin `movida`: its kick buttons are 10 units to the right and its third command's button 20
// lower.
class MovedPartyScenesTest : public PartyScenesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }

    // The lines of `beat`, kept.
    void Play(std::vector<std::string>& lines, const Beat& beat)
    {
        for (std::string& line : Played(beat))
            lines.push_back(std::move(line));
    }

    // Whether any line from `from` on holds `text`.
    static bool Holds(const std::vector<std::string>& lines, std::size_t from, std::string_view text)
    {
        return std::any_of(lines.begin() + static_cast<std::ptrdiff_t>(from), lines.end(),
                           [text](const std::string& line) { return line.find(text) != std::string::npos; });
    }
};

// The skin's party document has the kick buttons 10 units right: a press on the old place misses, one 10 to the right
// kicks (C1 04 43 with the second's number), as the zones the draw laid out say.
TEST_F(MovedPartyScenesTest, AMovedKickMovesItsClick)
{
    StartAfresh(TheParty());
    std::vector<std::string> lines;
    Play(lines, At(Gesture::Key, 200.0f, 200.0f, "open-with-p", Key::P));
    Play(lines, ThePartyList());
    Play(lines, At(Gesture::Hover, 500.0f, 250.0f, "window"));
    EXPECT_EQ(m_world->Hud().partyLayout.kick[0].left, 150);

    const std::size_t before = lines.size();
    Play(lines, At(Gesture::Left, KickLeft + 5.0f, 95.0f, "old-place"));
    EXPECT_FALSE(Holds(lines, before, "c10443"));

    const std::size_t after = lines.size();
    Play(lines, At(Gesture::Left, KickLeft + 15.0f, 95.0f, "new-place"));
    EXPECT_TRUE(Holds(lines, after, "c1044302"));
}

// The skin's commands document has the third button 20 units lower: a press on the old place does not choose it, one 20
// lower does.
TEST_F(MovedPartyScenesTest, AMovedCommandMovesItsClick)
{
    StartAfresh(TheCommand(3, Guilds::None));
    std::vector<std::string> lines;
    Play(lines, At(Gesture::Key, 200.0f, 200.0f, "open-with-d", Key::D));
    Play(lines, At(Gesture::Hover, 550.0f, 300.0f, "window"));
    EXPECT_EQ(m_world->Hud().commandsLayout.buttons[3].top, 53 + 28 * 3 + 20);

    const std::size_t before = lines.size();
    Play(lines, At(Gesture::Left, ButtonLeft + 20.0f, ButtonTop + ButtonStep * 3.0f + 10.0f, "old-place"));
    EXPECT_TRUE(Holds(lines, before, "chosen=-1"));
    EXPECT_FALSE(Holds(lines, before, "chosen=3"));

    const std::size_t after = lines.size();
    Play(lines, At(Gesture::Left, ButtonLeft + 20.0f, ButtonTop + ButtonStep * 3.0f + 30.0f, "new-place"));
    EXPECT_TRUE(Holds(lines, after, "chosen=3"));
}

// The scene opens the party's, the commands' and the duel's documents when it enters and gives their ports to the
// world; leaving closes them and clears the ports, which captured them.
TEST_F(PartyScenesTest, TheSceneOpensTheDocumentsAndClearsThePortsWhenItLeaves)
{
    const Client::Session::RuntimeStates& states = m_world->States();
    for (const std::string_view document :
         {"grupo", "grupo-lista", "grupo-vida", "comandos", "duelo", "duelo-marcador"})
        EXPECT_TRUE(DocumentOpen(document)) << document;
    EXPECT_NE(states.partyWindow.ports, nullptr);
    EXPECT_TRUE(static_cast<bool>(states.commandsPorts.show));
    EXPECT_TRUE(static_cast<bool>(states.commandsPorts.place));
    EXPECT_NE(states.social.duelPorts, nullptr);

    m_scene->Leave();

    for (const std::string_view document :
         {"grupo", "grupo-lista", "grupo-vida", "comandos", "duelo", "duelo-marcador"})
        EXPECT_FALSE(DocumentOpen(document)) << document;
    EXPECT_EQ(states.partyWindow.ports, nullptr);
    EXPECT_FALSE(static_cast<bool>(states.commandsPorts.show));
    EXPECT_FALSE(static_cast<bool>(states.commandsPorts.place));
    EXPECT_EQ(states.social.duelPorts, nullptr);
    m_scene = nullptr;
}

// The documents draw the party's window, the commands', the duel's request and its score each at a 2D end (the batch
// drawn before it), and the batch draws none of the art their ported drawings had.
TEST_F(PartyScenesTest, TheWindowsAreDrawnAtTheirPoints)
{
    StartAfresh(TheParty());
    m_world->Panels().party = 1;
    m_world->Panels().delegated.commands = 1;
    m_world->GameUi().field78abad9 = 1;
    Client::Tests::PutName(m_world->Duel().rivalName, "Brezal");
    m_world->Duel().active = 1;
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    const std::size_t frame = m_target.frames.size() - 1;
    const auto& events = m_target.frames[frame].events;
    std::vector<GuiPoint> drawn;
    std::copy_if(m_guiPoints.begin() + static_cast<std::ptrdiff_t>(points), m_guiPoints.end(),
                 std::back_inserter(drawn),
                 [frame](const GuiPoint& point) { return point.frame == frame && point.drew; });
    // The bar's four layers, the score at 14, the party's window at 18, the commands, and the request.
    ASSERT_EQ(drawn.size(), Client::GameGui::BarDocuments.size() + 4);
    for (const GuiPoint& point : drawn)
    {
        ASSERT_GT(point.events, 0u);
        EXPECT_EQ(events[point.events - 1].kind, Client::Tests::FrameEvent::Kind::Flush);
    }
    EXPECT_TRUE(std::is_sorted(drawn.begin(), drawn.end(),
                               [](const GuiPoint& left, const GuiPoint& right) { return left.events < right.events; }));
    EXPECT_TRUE(std::ranges::none_of(events,
                                     [](const Client::Tests::FrameEvent& event)
                                     {
                                         return event.kind == Client::Tests::FrameEvent::Kind::Quad &&
                                                event.texture.has_value() &&
                                                std::ranges::find(Client::Tests::PartyArtSlots, event.texture->value) !=
                                                    Client::Tests::PartyArtSlots.end();
                                     }));
}
} // namespace

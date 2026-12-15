#include "Guild/GuildState.h"
#include "Input/Key.h"
#include "Kernel/ActorState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/GuildScenes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include <array>
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The guild windows in a game scene (social Task 5): the presses on their tabs, lists and buttons and the packets they
// send, as the ported controls did them.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::Gesture;
using Client::Tests::ScenePress;

std::filesystem::path GuildData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "guild" / name;
}

constexpr std::string_view PressesHeader =
    "social Task 5, Step 1: each frame of the presses on the guild window, the guild master's window and the\n"
    "positions window (test_guild_scenes.cpp's stretches) at 1920 x 1080 (the Right canvas), recorded with the ported\n"
    "controls at 21684fb9: the state after the step, the rand() after the draw with the texts it drew, the packets "
    "the\n"
    "GameServer got, and the probe.";

// Both windows' corner is (450, 0). Tabs: 465, 517 and 569 across at 75 down, 52 by 16; close (475, 395) 24 square;
// tab 0's leave button (520, 362) 50 by 18; tab 1's master buttons (468, 520 and 572, 350); the second window's create
// button (495, 90) 100 by 20, its mark button (495, 114), its next (547, 360) and back (495, 360) 50 by 18.
constexpr float TabTop = 75.0f;
constexpr float TabWidth = 52.0f;
constexpr float TabHeight = 16.0f;
constexpr float CloseLeft = 475.0f;
constexpr float CloseTop = 395.0f;
constexpr float CloseSize = 24.0f;
constexpr float LeaveLeft = 520.0f;
constexpr float LeaveTop = 362.0f;
constexpr float SmallWidth = 50.0f;
constexpr float SmallHeight = 18.0f;
constexpr float MasterTop = 350.0f;
constexpr float CreateLeft = 495.0f;
constexpr float CreateTop = 90.0f;
constexpr float CreateWidth = 100.0f;
constexpr float CreateHeight = 20.0f;
constexpr float NextLeft = 547.0f;
constexpr float BackLeft = 495.0f;
constexpr float PageButtonTop = 360.0f;
constexpr std::array<float, 3> TabLefts{465.0f, 517.0f, 569.0f};
constexpr std::array<float, 3> MasterLefts{468.0f, 520.0f, 572.0f};

ScenePress At(Gesture gesture, float x, float y, const char* note, Key key = Key{})
{
    return {gesture, Canvas::Right, {x, y}, key, note};
}

ScenePress Over(float left, float top, float width, float height, Gesture gesture, const char* note)
{
    return At(gesture, left + width / 2.0f, top + height / 2.0f, note);
}

// What a stretch needs of the world as it starts.
enum class Start : std::uint8_t
{
    Member,
    Master,
    MasterWithUnion,
    NoGuild,
    Creating,
};

struct Stretch
{
    std::string name;
    Start start = Start::Member;
    std::vector<ScenePress> presses;
    // The window's state the stretch has to reach by its end: a substring of the last frame's line.
    std::string needs;
    // The packets the server sends after the press of that index.
    std::vector<std::pair<std::size_t, std::vector<std::byte>>> packets;
};

// The press one unit inside and one outside each side of a box (see test_party_scenes.cpp's EdgesOf).
struct Edge
{
    float x;
    float y;
    std::string note;
};

std::vector<Edge> EdgesOf(float left, float top, float width, float height)
{
    const float midX = left + width / 2.0f + 0.5f;
    const float midY = top + height / 2.0f + 0.5f;
    return {{left + 0.5f, midY, "left-in"},
            {left - 0.5f, midY, "left-out"},
            {left + width - 0.5f, midY, "right-in"},
            {left + width + 0.5f, midY, "right-out"},
            {midX, top + 0.5f, "top-in"},
            {midX, top - 0.5f, "top-out"},
            {midX, top + height - 0.5f, "bottom-in"},
            {midX, top + height + 0.5f, "bottom-out"}};
}

Stretch Tabs()
{
    std::vector<ScenePress> presses{At(Gesture::Hover, 200.0f, 200.0f, "world"),
                                    At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
                                    At(Gesture::Hover, 500.0f, 250.0f, "window")};
    for (std::size_t tab = 0; tab < TabLefts.size(); ++tab)
    {
        presses.push_back(Over(TabLefts[tab], TabTop, TabWidth, TabHeight, Gesture::Hover, "tab-hover"));
        presses.push_back(Over(TabLefts[tab], TabTop, TabWidth, TabHeight, Gesture::Left, "tab"));
        presses.push_back(At(Gesture::Hover, 520.0f, 250.0f, "tab-rows"));
    }
    presses.push_back(Over(CloseLeft, CloseTop, CloseSize, CloseSize, Gesture::Hover, "close-help"));
    presses.push_back(Over(CloseLeft, CloseTop, CloseSize, CloseSize, Gesture::Left, "close"));
    return {"tabs", Start::Member, std::move(presses), "guild=0", {}};
}

Stretch Lists()
{
    std::vector<ScenePress> presses{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
                                    Over(TabLefts[1], TabTop, TabWidth, TabHeight, Gesture::Left, "members")};
    for (const float y : {120.0f, 135.0f, 150.0f, 165.0f})
        presses.push_back(At(Gesture::Left, 520.0f, y, "row"));
    for (int step = 0; step < 4; ++step)
        presses.push_back(At(Gesture::Key, 520.0f, 150.0f, "down", Key::Down));
    presses.push_back(At(Gesture::Key, 520.0f, 150.0f, "page-down", Key::PageDown));
    presses.push_back(At(Gesture::Key, 520.0f, 150.0f, "page-up", Key::PageUp));
    presses.push_back(At(Gesture::Key, 520.0f, 150.0f, "end", Key::End));
    presses.push_back(At(Gesture::Key, 520.0f, 150.0f, "home", Key::Home));
    presses.push_back(At(Gesture::Left, 625.0f, 112.0f, "arrow-up"));
    presses.push_back(At(Gesture::Left, 625.0f, 250.0f, "track"));
    return {"lists", Start::Master, std::move(presses), "tab=1", {}};
}

Stretch Positions()
{
    std::vector<ScenePress> presses{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
                                    Over(TabLefts[1], TabTop, TabWidth, TabHeight, Gesture::Left, "members"),
                                    At(Gesture::Left, 520.0f, 135.0f, "row-1"),
                                    Over(MasterLefts[0], MasterTop, SmallWidth, SmallHeight, Gesture::Hover, "assign"),
                                    Over(MasterLefts[0], MasterTop, SmallWidth, SmallHeight, Gesture::Left, "assign"),
                                    At(Gesture::Hover, 300.0f, 200.0f, "dialog"),
                                    At(Gesture::Left, 300.0f, 90.0f, "battle-master"),
                                    At(Gesture::Left, 280.0f, 180.0f, "ok")};
    presses.push_back(Over(MasterLefts[1], MasterTop, SmallWidth, SmallHeight, Gesture::Left, "remove"));
    presses.push_back(At(Gesture::Left, 330.0f, 180.0f, "cancel"));
    presses.push_back(Over(MasterLefts[2], MasterTop, SmallWidth, SmallHeight, Gesture::Left, "kick"));
    presses.push_back(At(Gesture::Left, 330.0f, 180.0f, "cancel"));
    return {"positions", Start::Master, std::move(presses), "tab=1", {}};
}

Stretch Leave()
{
    return {"leave",
            Start::Member,
            {At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
             Over(TabLefts[0], TabTop, TabWidth, TabHeight, Gesture::Left, "notice"),
             Over(LeaveLeft, LeaveTop, SmallWidth, SmallHeight, Gesture::Hover, "leave-hover"),
             Over(LeaveLeft, LeaveTop, SmallWidth, SmallHeight, Gesture::Left, "leave"),
             At(Gesture::Left, 330.0f, 180.0f, "cancel")},
            "tab=0",
            {}};
}

Stretch Union()
{
    return {"union",
            Start::MasterWithUnion,
            {At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
             Over(TabLefts[2], TabTop, TabWidth, TabHeight, Gesture::Left, "union"),
             At(Gesture::Hover, 520.0f, 250.0f, "rows"), At(Gesture::Left, 520.0f, 250.0f, "row"),
             Over(MasterLefts[2], MasterTop, SmallWidth, SmallHeight, Gesture::Hover, "kick-hover"),
             Over(MasterLefts[2], MasterTop, SmallWidth, SmallHeight, Gesture::Left, "kick"),
             At(Gesture::Left, 330.0f, 180.0f, "cancel")},
            "tab=2",
            {}};
}

Stretch Create()
{
    std::vector<ScenePress> presses{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
                                    Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Hover, "create"),
                                    Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Left, "create"),
                                    At(Gesture::Left, 540.0f, 67.0f, "name-field"),
                                    At(Gesture::Key, 540.0f, 67.0f, "a", Key::A),
                                    At(Gesture::Key, 540.0f, 67.0f, "b", Key::B),
                                    At(Gesture::Key, 540.0f, 67.0f, "back", Key::Backspace),
                                    Over(NextLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Hover, "next"),
                                    Over(NextLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Left, "next")};
    for (const float x : {505.0f, 520.0f, 535.0f, 550.0f, 565.0f, 580.0f})
        presses.push_back(At(Gesture::Left, x, 107.0f, "paint"));
    presses.push_back(At(Gesture::Left, 475.0f, 270.0f, "palette"));
    presses.push_back(Over(BackLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Left, "back"));
    presses.push_back(Over(NextLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Left, "next-again"));
    presses.push_back(Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Left, "confirm"));
    return {"create",
            Start::NoGuild,
            std::move(presses),
            "second=1",
            {{0, {std::byte{0xc1}, std::byte{0x04}, std::byte{0x54}, std::byte{0x00}}}}};
}

std::vector<Stretch> TheEdges()
{
    std::vector<Stretch> stretches;
    const auto add = [&stretches](const char* name, Start start, Key key, const std::vector<ScenePress>& before,
                                  float left, float top, float width, float height)
    {
        for (const Edge& edge : EdgesOf(left, top, width, height))
        {
            std::vector<ScenePress> presses{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G)};
            presses.insert(presses.end(), before.begin(), before.end());
            presses.push_back(At(Gesture::Hover, 200.0f, 200.0f, "away"));
            presses.push_back(At(Gesture::Left, edge.x, edge.y, edge.note.c_str()));
            stretches.push_back({std::format("edge {} {}", name, edge.note), start, std::move(presses), "", {}});
        }
        static_cast<void>(key);
    };
    add("tab-0", Start::Member, Key{}, {}, TabLefts[0], TabTop, TabWidth, TabHeight);
    add("tab-2", Start::Member, Key{}, {}, TabLefts[2], TabTop, TabWidth, TabHeight);
    add("close", Start::Member, Key{}, {}, CloseLeft, CloseTop, CloseSize, CloseSize);
    const std::vector<ScenePress> members{Over(TabLefts[1], TabTop, TabWidth, TabHeight, Gesture::Left, "members")};
    add("assign", Start::Master, Key{}, members, MasterLefts[0], MasterTop, SmallWidth, SmallHeight);
    add("kick", Start::Master, Key{}, members, MasterLefts[2], MasterTop, SmallWidth, SmallHeight);
    const std::vector<ScenePress> notice{Over(TabLefts[0], TabTop, TabWidth, TabHeight, Gesture::Left, "notice")};
    add("leave", Start::Member, Key{}, notice, LeaveLeft, LeaveTop, SmallWidth, SmallHeight);
    return stretches;
}

class GuildScenesTest : public Client::Tests::GuiScene
{
protected:
    // The world as a stretch starts: the windows closed, the guild as new and the hero in the guild it needs.
    void StartAfresh(const Stretch& stretch)
    {
        constexpr int SettlingFrames = 6;
        for (int step = 0; step < SettlingFrames; ++step)
            Run("settle");
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->States().guild = Client::Guild::GuildState{};
        m_world->GameUi().mouseOnUi = 0;
        m_world->Mouse().pendingClick = false;
        m_world->ChatInput() = Client::Ui::ChatInputState{};
        m_world->GameUi().focusedList = 0;
        Client::Tests::GuildWorldOf world{*m_world};
        m_world->Hero().guildStatus = 0xff;
        m_world->Hero().word1f2 = 0xffff;
        switch (stretch.start)
        {
        case Start::Member:
            Client::Tests::JoinTheGuild(world, Client::Tests::MemberStatus, "", 25);
            Client::Tests::TheNoticeOfFiveRows(world);
            break;
        case Start::Master:
            Client::Tests::JoinTheGuild(world, Client::Tests::MasterStatus, "", 25);
            Client::Tests::TheNoticeOfFiveRows(world);
            break;
        case Start::MasterWithUnion:
            Client::Tests::JoinTheGuild(world, Client::Tests::MasterStatus, "Alianza", 5);
            Client::Tests::ThreeUnionGuilds(world);
            break;
        case Start::NoGuild:
        case Start::Creating:
            break;
        }
    }

    [[nodiscard]] Client::Tests::Probe Probe()
    {
        return [this](const Client::Tests::GuiScene&)
        {
            const Client::Guild::GuildState& guild = m_world->States().guild;
            const auto list = [](const Client::Ui::OldList& item)
            { return std::format("{},{}@{},{}", item.selection, item.scroll, item.base.x, item.base.y); };
            const auto button = [](const Client::Ui::OldButton& item)
            { return std::format("{},{}/{}", item.base.x, item.base.y, item.base.state); };
            std::string buttons;
            for (const Client::Ui::OldButton& item : guild.window.memberButtons)
                buttons += std::format(" {}", button(item));
            for (const Client::Ui::OldButton& item : guild.window.tabButtons)
                buttons += std::format(" {}", button(item));
            for (const Client::Ui::OldButton& item : guild.secondWindow.buttons)
                buttons += std::format(" {}", button(item));
            return std::format(
                "guild={} second={} tab={} req={} members={} notice={} union={} buttons{} create={},{},{} chosen={} "
                "positions={},{},{} dialog={} onUi={} pending={}",
                m_world->Panels().delegated.guild, m_world->Panels().delegated.secondGuild, guild.window.tab,
                guild.window.unionRequested, list(guild.window.memberList), list(guild.window.noticeList),
                list(guild.window.unionList), buttons, guild.createStep, guild.createKind, guild.markColor,
                Client::Tests::Escaped(guild.chosenName.data()), guild.positions.x, guild.positions.y,
                guild.positions.choice, guild.window.dialog, m_world->GameUi().mouseOnUi,
                m_world->Mouse().pendingClick);
        };
    }

    [[nodiscard]] std::vector<std::string> PlayedStretch(const Stretch& stretch)
    {
        StartAfresh(stretch);
        std::vector<std::string> lines{std::format("stretch {}", stretch.name)};
        for (std::size_t at = 0; at < stretch.presses.size(); ++at)
        {
            for (std::string& line : Play(stretch.presses[at], Probe()))
                lines.push_back(std::move(line));
            for (const auto& [index, bytes] : stretch.packets)
            {
                if (index != at)
                    continue;
                Receive(bytes);
                lines.push_back(FrameLine("master-question", Probe()));
            }
        }
        if (!stretch.needs.empty())
        {
            EXPECT_NE(lines.back().find(stretch.needs), std::string::npos)
                << stretch.name << " did not reach " << stretch.needs << ": " << lines.back();
        }
        return lines;
    }

    static std::vector<Stretch> TheScript()
    {
        std::vector<Stretch> stretches{Tabs(), Lists(), Positions(), Leave(), Union(), Create()};
        for (Stretch& stretch : TheEdges())
            stretches.push_back(std::move(stretch));
        return stretches;
    }
};

// Every press of the script does what it did with the ported controls (data/guild/presses.txt).
TEST_F(GuildScenesTest, ThePressesDoWhatTheyDid)
{
    std::vector<std::string> played;
    for (const Stretch& stretch : TheScript())
    {
        for (std::string& line : PlayedStretch(stretch))
            played.push_back(std::move(line));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(GuildData("presses.txt"), played, PressesHeader))
        ADD_FAILURE() << differ;
}
} // namespace

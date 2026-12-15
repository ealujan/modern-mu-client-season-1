#include "Guild/GuildView.h"
#include "Guild/GuildState.h"
#include "Input/Key.h"
#include "Kernel/ActorState.h"
#include "Kernel/GuildDirectory.h"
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
#include "Ui/OldWindows.h"
#include "Ui/OldWindowBase.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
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
    // The state after the press of that index (the last frame line of the press): a substring of it.
    std::vector<std::pair<std::size_t, std::string>> reaches;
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
    return {"tabs", Start::Member, std::move(presses), "guild=0", {}, {}};
}

// The member list: x 466 (0x1d2), hanging from y 345 (0x159) by 235 (0xeb) with 18 rows, so it covers y 110 to 345;
// a row r is 13 (0xd) high from (18 - r) * 13 + 97 (ListRowY less 3) and 145 wide (the width less the thumb's 13, plus
// 1); the arrows (13 square) stand at x 466 + 8 - 21 + 157 = 610, the track and the thumb (13 wide) at x 612, the
// arrow up at y 110 and the arrow down at 345 - 13, the track between 122 and 333.
constexpr float MemberRowsLeft = 466.0f;
constexpr float MemberRowsTop = 97.0f;
constexpr float MemberRowStep = 13.0f;
constexpr int MemberRowCount = 18;
constexpr float ArrowLeft = 610.0f;
constexpr float ArrowSize = 13.0f;
constexpr float ArrowUpTop = 110.0f;
constexpr float ArrowDownTop = 332.0f;
constexpr float TrackLeft = 612.0f;
constexpr float TrackTop = 122.0f;
constexpr float TrackBottom = 333.0f;

// The middle of the row r of the member list.
float RowMiddle(int row)
{
    return static_cast<float>(MemberRowCount - row) * MemberRowStep + MemberRowsTop + MemberRowStep / 2.0f;
}

Stretch Lists()
{
    std::vector<ScenePress> presses{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
                                    Over(TabLefts[1], TabTop, TabWidth, TabHeight, Gesture::Left, "members")};
    std::vector<std::pair<std::size_t, std::string>> reaches;
    const auto add = [&presses, &reaches](ScenePress press, const char* reached)
    {
        presses.push_back(std::move(press));
        reaches.emplace_back(presses.size() - 1, reached);
    };
    const float x = MemberRowsLeft + 54.0f;
    // Row r chooses scroll + r + 1 (the list opens at the end: 25 members, scroll 7).
    add(At(Gesture::Left, x, RowMiddle(17), "row"), "members=25,7@");
    add(At(Gesture::Left, x, RowMiddle(16), "row"), "members=24,7@");
    add(At(Gesture::Left, x, RowMiddle(15), "row"), "members=23,7@");
    add(At(Gesture::Left, x, RowMiddle(14), "row"), "members=22,7@");
    // The arrow up at the end of the list stays there; the arrow down and the track above and below scroll it, and a
    // press on the list gives it the arrow keys.
    add(Over(ArrowLeft, ArrowUpTop, ArrowSize, ArrowSize, Gesture::Left, "arrow-up"), "members=22,7@");
    add(Over(ArrowLeft, ArrowDownTop, ArrowSize, ArrowSize, Gesture::Left, "arrow-down"), "members=22,6@");
    add(At(Gesture::Left, TrackLeft + 6.5f, TrackTop + 6.0f, "track-above"), "members=22,7@");
    add(At(Gesture::Left, TrackLeft + 6.5f, TrackBottom - 6.0f, "track-below"), "members=22,0@");
    // The arrow keys only queue a message (0x47b11f) that nothing drains in the guild's step (0x650378 never sends it
    // the queue, 0x47b0f0 only reads it), so with the list in focus they change nothing, as the ported code did.
    for (int step = 0; step < 4; ++step)
        add(At(Gesture::Key, x, RowMiddle(10), "down", Key::Down), "members=22,0@");
    add(At(Gesture::Key, x, RowMiddle(10), "page-down", Key::PageDown), "members=22,0@");
    add(At(Gesture::Key, x, RowMiddle(10), "page-up", Key::PageUp), "members=22,0@");
    add(At(Gesture::Key, x, RowMiddle(10), "end", Key::End), "members=22,0@");
    add(At(Gesture::Key, x, RowMiddle(10), "home", Key::Home), "members=22,0@");
    return {"lists", Start::Master, std::move(presses), "tab=1", std::move(reaches), {}};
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
    return {"positions", Start::Master, std::move(presses), "tab=1", {}, {}};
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
            {},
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
            {},
            {}};
}

// The second window's grid (0x32, 0x64) and palette (0xf, 0x104) from its corner (450, 0): the grid's cells are 15
// square, the palette's 20; the name field is 0x46 by 0xe at (450 + 0x19 + 0x26, 0x3c).
constexpr float GridLeft = 500.0f;
constexpr float GridTop = 100.0f;
constexpr float GridStep = 15.0f;
constexpr float PaletteLeft = 465.0f;
constexpr float PaletteTop = 260.0f;
constexpr float PaletteStep = 20.0f;
constexpr float NameLeft = 513.0f;
constexpr float NameTop = 60.0f;
constexpr float NameWidth = 70.0f;
constexpr float NameHeight = 14.0f;

Stretch Create()
{
    std::vector<ScenePress> presses;
    std::vector<std::pair<std::size_t, std::string>> reaches;
    const auto add = [&presses, &reaches](ScenePress press, const char* reached = "")
    {
        presses.push_back(std::move(press));
        if (*reached != '\0')
            reaches.emplace_back(presses.size() - 1, reached);
    };
    const auto text = [](const char* typed, const char* note)
    {
        ScenePress press = At(Gesture::Text, NameLeft + 10.0f, NameTop + 7.0f, note);
        press.text = typed;
        return press;
    };
    add(At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G), "second=1");
    add(Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Hover, "create"));
    add(Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Left, "create"), "create=1,1,0");
    add(Over(NameLeft, NameTop, NameWidth, NameHeight, Gesture::Left, "name-field"), "field=\"\",0");
    add(text("Talas1", "typed"), "field=\"Talas1\",6");
    add(At(Gesture::Key, NameLeft + 10.0f, NameTop + 7.0f, "erase", Key::Backspace), "field=\"Talas\",5");
    // The palette's cell (3, 0) is the color 3, and the mark's first six cells take it.
    add(At(Gesture::Left, PaletteLeft + 3.0f * PaletteStep + 10.0f, PaletteTop + 10.0f, "palette"), "create=1,1,3");
    for (int cell = 0; cell < 6; ++cell)
    {
        add(At(Gesture::Left, GridLeft + static_cast<float>(cell) * GridStep + 7.5f, GridTop + 7.5f, "paint"));
    }
    reaches.emplace_back(presses.size() - 1, "mark=333333");
    // A new guild goes from the name's page (1) to the confirmation's (3); the mark's page (2) is the "mark alone"
    // flow, which its button (a notice "not enabled", 0x65607a) never starts. Next empties the field and Back too.
    add(Over(NextLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Hover, "next"));
    add(Over(NextLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Left, "next"), "create=3,1,3");
    add(Over(BackLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Left, "back"), "create=1,1,3");
    add(text("Talas", "typed-again"), "field=\"Talas\",5");
    add(Over(NextLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Left, "next-again"), "create=3,1,3");
    add(Over(NextLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Left, "confirm"), "second=0");
    return {"create",           Start::NoGuild,
            std::move(presses), "second=0",
            std::move(reaches), {{0, {std::byte{0xc1}, std::byte{0x04}, std::byte{0x54}, std::byte{0x00}}}}};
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
            stretches.push_back({std::format("edge {} {}", name, edge.note), start, std::move(presses), "", {}, {}});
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
        m_world->GameUi().capture = 0;
        m_world->GameUi().rightDown = false;
        m_world->Mouse().leftHeld = false;
        m_world->OldWindows().modal = 0;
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
            std::string creating;
            if (guild.createStep != 0)
            {
                const Client::Ui::OldEdit& field = m_world->ChatInput().dialogEdit;
                std::string mark;
                for (const std::uint8_t nibble : guild.table[Client::Kernel::CreatingGuildIndex].mark)
                    mark += std::format("{:x}", nibble);
                creating =
                    std::format(" field=\"{}\",{} mark={}", Client::Tests::Escaped(std::string(field.text.Value())),
                                field.text.Cursor(), mark.substr(0, 8));
            }
            return std::format(
                "guild={} second={} tab={} req={} members={} notice={} union={} buttons{} create={},{},{} chosen={} "
                "positions={},{},{} dialog={} onUi={} pending={}{}",
                m_world->Panels().delegated.guild, m_world->Panels().delegated.secondGuild, guild.window.tab,
                guild.window.unionRequested, list(guild.window.memberList), list(guild.window.noticeList),
                list(guild.window.unionList), buttons, guild.createStep, guild.createKind, guild.markColor,
                Client::Tests::Escaped(guild.chosenName.data()), guild.positions.x, guild.positions.y,
                guild.positions.choice, guild.window.dialog, m_world->GameUi().mouseOnUi, m_world->Mouse().pendingClick,
                creating);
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
            for (const auto& [index, reached] : stretch.reaches)
            {
                if (index == at)
                {
                    const std::string& last = lines.back();
                    EXPECT_NE(last.find(reached), std::string::npos)
                        << stretch.name << " press " << at << " (" << stretch.presses[at].note << ") did not reach "
                        << reached << ": " << last.substr(last.find(" guild="));
                }
            }
        }
        if (!stretch.needs.empty())
        {
            EXPECT_NE(lines.back().find(stretch.needs), std::string::npos)
                << stretch.name << " did not reach " << stretch.needs << ": "
                << lines.back().substr(lines.back().find(" guild="));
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

// A skin that moves the kick button 10 units right moves its click: the old place misses and the new one opens the
// dialog (the layout is written to the control's base at the draw, preflight X-5).
TEST_F(GuildScenesTest, AMovedButtonMovesItsClick)
{
    StartAfresh(Stretch{"moved", Start::Master, {}, "", {}, {}});
    Client::Guild::GuildPorts ports;
    ports.place = [](Client::Guild::GuildLayer layer,
                     const Client::Guild::GuildViews& views) -> std::optional<Client::Guild::GuildPlace>
    {
        if (layer != Client::Guild::GuildLayer::Window || views.window == nullptr)
            return std::nullopt;
        Client::Guild::GuildPlace place;
        place.x = views.window->x;
        place.y = views.window->y;
        place.window.memberButtons[Client::Guild::GuildKickButton].left += 10;
        return place;
    };
    m_world->States().guild.ports = &ports;
    const std::vector<ScenePress> before{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
                                         Over(TabLefts[1], TabTop, TabWidth, TabHeight, Gesture::Left, "members"),
                                         At(Gesture::Left, 520.0f, 135.0f, "row-1")};
    static_cast<void>(PlayTheScript(before));
    // The old place is 572..622 and the new one 582..632: a press at 575 is in the old one only, one at 627 in the new
    // one only.
    const auto kick = [this](float x, const char* note)
    {
        static_cast<void>(Play(At(Gesture::Left, x, MasterTop + SmallHeight / 2.0f, note)));
        return m_world->States().guild.window.dialog;
    };
    EXPECT_EQ(m_world->States().guild.window.memberButtons[Client::Guild::GuildKickButton].base.x, 0x1c2 + 0x7a + 10);
    EXPECT_EQ(kick(MasterLefts[2] + 3.0f, "old place"), 0U);
    EXPECT_NE(kick(MasterLefts[2] + 55.0f, "new place"), 0U);
    m_world->States().guild.ports = nullptr;
}
} // namespace

#include "Guild/GuildView.h"
#include "support/RecordedBytes.h"
#include "Guild/GuildState.h"
#include "Input/Key.h"
#include "Kernel/ActorState.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/GuildBattle.h"
#include "Hud/CommandsView.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Ui/DialogView.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/GuildScenes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include <algorithm>
#include <array>
#include "Ui/OldControls.h"
#include "Ui/OldWindows.h"
#include "Ui/OldWindowBase.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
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

// The `texts=` column of the file was re-recorded in social Task 6 with the documents' drawing (the GUI clips the rank
// texts of the boxed rows, "tro de batal", where the ported drawing did not); the frames, rand(), states and packets
// are the ones recorded at 21684fb9.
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
    // The hero's guild is the union's master (its name is the union's): the kick button is enabled.
    MasterOfTheUnion,
    NoGuild,
    Creating,
    // In the guild with no members and no notice yet: the server's 52 and 0D bring them.
    Joined,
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
    // Only the frames of the last press go to the data (an edge press after a long way in: the way in still runs, so
    // its counters carry, and its states are asserted by `reaches`).
    bool onlyTheLast = false;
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
    // Row r chooses scroll + r + 1 (the list opens at the end, scroll 7, with row 25 chosen): `members=25,7@` is the
    // chosen row and the scroll, not a count.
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
    // PgUp goes back as many rows as the list shows, up to the end of the list: the open list has the two keys
    // (Q-C1847).
    add(At(Gesture::Key, x, RowMiddle(10), "page-up", Key::PageUp), "members=22,7@");
    add(At(Gesture::Key, x, RowMiddle(10), "end", Key::End), "members=22,7@");
    add(At(Gesture::Key, x, RowMiddle(10), "home", Key::Home), "members=22,7@");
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

// The text the platform sends for typed characters, over the name field.
ScenePress Typed(const char* typed, const char* note)
{
    ScenePress press = At(Gesture::Text, NameLeft + 10.0f, NameTop + 7.0f, note);
    press.text = typed;
    return press;
}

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
    add(At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G), "second=1");
    add(Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Hover, "create"));
    add(Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Left, "create"), "create=1,1,0");
    add(Over(NameLeft, NameTop, NameWidth, NameHeight, Gesture::Left, "name-field"), "field=\"\",0");
    add(Typed("Talas1", "typed"), "field=\"Talas1\",6");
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
    add(Typed("Talas", "typed-again"), "field=\"Talas\",5");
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

// The server's C1 04 54 00 (the guild master's question): it opens the second window.
const std::vector<std::byte> MasterQuestion{std::byte{0xc1}, std::byte{0x04}, std::byte{0x54}, std::byte{0x00}};

// Edge presses of a window one is already in: the way in (`before`) runs, the edge press is the only thing recorded,
// and `reached` is what the way in has to have left (the state at the "away" press before the edge).
void AddEdges(std::vector<Stretch>& stretches, const char* name, Start start,
              const std::vector<std::pair<std::size_t, std::vector<std::byte>>>& packets,
              const std::vector<ScenePress>& before, const char* reached, const std::vector<Edge>& edges,
              Canvas canvas = Canvas::Right)
{
    for (const Edge& edge : edges)
    {
        std::vector<ScenePress> presses{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G)};
        presses.insert(presses.end(), before.begin(), before.end());
        presses.push_back(At(Gesture::Hover, 200.0f, 200.0f, "away"));
        const std::size_t away = presses.size() - 1;
        presses.push_back(ScenePress{Gesture::Left, canvas, {edge.x, edge.y}, Key{}, edge.note});
        Stretch stretch{
            std::format("edge {} {}", name, edge.note), start, std::move(presses), "", {{away, reached}}, packets};
        stretch.onlyTheLast = true;
        stretches.push_back(std::move(stretch));
    }
}

// The way into the second window's name page with the colour 3 chosen, and the name typed: Create, the field, "Talas",
// the palette's cell (3, 0), and a cell of the mark painted (so that Next has a name and a mark).
std::vector<ScenePress> TheNamePage(bool typed)
{
    std::vector<ScenePress> before{Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Left, "create")};
    if (typed)
    {
        before.push_back(Over(NameLeft, NameTop, NameWidth, NameHeight, Gesture::Left, "name-field"));
        before.push_back(Typed("Talas", "typed"));
    }
    before.push_back(At(Gesture::Left, PaletteLeft + 3.0f * PaletteStep + 10.0f, PaletteTop + 10.0f, "palette"));
    if (typed)
        before.push_back(At(Gesture::Left, GridLeft + 7.5f, GridTop + 7.5f, "paint"));
    return before;
}

// The edges of the second window's controls (Create, Mark, a corner cell of the grid and of the palette, Next, Back)
// and of the positions window's and the union tab's, which the first recording left out.
std::vector<Stretch> TheSecondWindowEdges()
{
    std::vector<Stretch> stretches;
    const std::vector<std::pair<std::size_t, std::vector<std::byte>>> question{{0, MasterQuestion}};
    AddEdges(stretches, "create", Start::NoGuild, question, {}, "second=1",
             EdgesOf(CreateLeft, CreateTop, CreateWidth, CreateHeight));
    AddEdges(stretches, "mark", Start::NoGuild, question, {}, "second=1",
             EdgesOf(CreateLeft, CreateTop + 24.0f, CreateWidth, CreateHeight));
    // The last cell of the grid (7, 7) and of the palette (7, 1).
    AddEdges(stretches, "cell", Start::NoGuild, question, TheNamePage(false), "create=1,1,3",
             EdgesOf(GridLeft + 7.0f * GridStep, GridTop + 7.0f * GridStep, GridStep, GridStep));
    AddEdges(stretches, "cell-first", Start::NoGuild, question, TheNamePage(false), "create=1,1,3",
             EdgesOf(GridLeft, GridTop, GridStep, GridStep));
    AddEdges(stretches, "palette", Start::NoGuild, question,
             {Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Left, "create")}, "create=1,1,0",
             EdgesOf(PaletteLeft + 7.0f * PaletteStep, PaletteTop + PaletteStep, PaletteStep, PaletteStep));
    AddEdges(stretches, "palette-first", Start::NoGuild, question,
             {Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Left, "create")}, "create=1,1,0",
             EdgesOf(PaletteLeft, PaletteTop, PaletteStep, PaletteStep));
    AddEdges(stretches, "next", Start::NoGuild, question, TheNamePage(true), "mark=3000",
             EdgesOf(NextLeft, PageButtonTop, SmallWidth, SmallHeight));
    std::vector<ScenePress> onThePage = TheNamePage(true);
    onThePage.push_back(Over(NextLeft, PageButtonTop, SmallWidth, SmallHeight, Gesture::Left, "next"));
    AddEdges(stretches, "back", Start::NoGuild, question, onThePage, "create=3,1,3",
             EdgesOf(BackLeft, PageButtonTop, SmallWidth, SmallHeight));
    return stretches;
}

// The positions window's corner (the draw writes it) and the layout from it: the assistant box at y + 0x13, the battle
// master's at y + 0x29 (the step) where the art is at y + 0x27, OK and Cancel at y + 0x75.
constexpr float PositionsLeft = 214.0f;
constexpr float PositionsTop = 55.0f;
constexpr float PositionsBoxLeft = PositionsLeft + 20.0f;
constexpr float PositionsBoxWidth = 170.0f;
constexpr float PositionsBoxHeight = 20.0f;
constexpr float AssistantTop = PositionsTop + 19.0f;
constexpr float BattleMasterTop = PositionsTop + 41.0f;
constexpr float BattleMasterArtTop = PositionsTop + 39.0f;
constexpr float PositionsButtonTop = PositionsTop + 117.0f;

std::vector<Stretch> ThePositionsAndUnionEdges()
{
    std::vector<Stretch> stretches;
    const std::vector<ScenePress> assigned{
        Over(TabLefts[1], TabTop, TabWidth, TabHeight, Gesture::Left, "members"),
        At(Gesture::Left, 520.0f, 135.0f, "row-1"),
        Over(MasterLefts[0], MasterTop, SmallWidth, SmallHeight, Gesture::Left, "assign"),
        ScenePress{Gesture::Hover, Canvas::Hud, {320.0f, 200.0f}, Key{}, "dialog"}};
    const char* const open = "positions=214,55,64";
    const float middle = PositionsBoxLeft + PositionsBoxWidth / 2.0f + 0.5f;
    std::vector<ScenePress> chosen = assigned;
    chosen.push_back(ScenePress{
        Gesture::Left, Canvas::Hud, {middle, BattleMasterTop + PositionsBoxHeight / 2.0f}, Key{}, "battle-master"});
    AddEdges(stretches, "assistant", Start::Master, {}, chosen, "positions=214,55,32",
             EdgesOf(PositionsBoxLeft, AssistantTop, PositionsBoxWidth, PositionsBoxHeight), Canvas::Hud);
    // The step looks at y + 0x29 and the art stands at y + 0x27: the two presses between them are the art's edges.
    std::vector<Edge> battleMaster = EdgesOf(PositionsBoxLeft, BattleMasterTop, PositionsBoxWidth, PositionsBoxHeight);
    battleMaster.push_back({middle, BattleMasterArtTop + 0.5f, "art-top-in"});
    battleMaster.push_back({middle, BattleMasterArtTop + PositionsBoxHeight + 0.5f, "art-bottom-out"});
    AddEdges(stretches, "battle-master", Start::Master, {}, assigned, open, battleMaster, Canvas::Hud);
    AddEdges(stretches, "positions-ok", Start::Master, {}, chosen, "positions=214,55,32",
             EdgesOf(PositionsLeft + 55.0f, PositionsButtonTop, SmallWidth, SmallHeight), Canvas::Hud);
    AddEdges(stretches, "positions-cancel", Start::Master, {}, chosen, "positions=214,55,32",
             EdgesOf(PositionsLeft + 110.0f, PositionsButtonTop, SmallWidth, SmallHeight), Canvas::Hud);
    // The union tab's two buttons, with a union row chosen.
    const std::vector<ScenePress> unions{Over(TabLefts[2], TabTop, TabWidth, TabHeight, Gesture::Left, "union"),
                                         At(Gesture::Left, 520.0f, 250.0f, "row")};
    AddEdges(stretches, "union-leave", Start::MasterWithUnion, {}, unions, "tab=2",
             EdgesOf(LeaveLeft, MasterTop, SmallWidth, SmallHeight));
    AddEdges(stretches, "union-kick", Start::MasterOfTheUnion, {}, unions, "tab=2",
             EdgesOf(LeaveLeft, 220.0f, SmallWidth, SmallHeight));
    return stretches;
}

// The wheel over the member list, and the thumb dragged along its track.
Stretch TheWheelAndTheThumb()
{
    std::vector<ScenePress> presses{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
                                    Over(TabLefts[1], TabTop, TabWidth, TabHeight, Gesture::Left, "members"),
                                    At(Gesture::Hover, MemberRowsLeft + 54.0f, RowMiddle(9), "list")};
    const auto wheel = [&presses](float notches, const char* note)
    {
        ScenePress press = At(Gesture::Wheel, MemberRowsLeft + 54.0f, RowMiddle(9), note);
        press.notches = notches;
        presses.push_back(std::move(press));
    };
    const auto drag = [&presses](float fromY, float toY, const char* note)
    {
        ScenePress press = At(Gesture::Drag, TrackLeft + 6.5f, fromY, note);
        press.to = {TrackLeft + 6.5f, toY};
        presses.push_back(std::move(press));
    };
    wheel(1.0f, "wheel-up");
    wheel(1.0f, "wheel-up");
    wheel(-1.0f, "wheel-down");
    wheel(-1.0f, "wheel-down");
    wheel(-1.0f, "wheel-down");
    wheel(-1.0f, "wheel-down");
    drag(228.0f, 160.0f, "thumb-up");
    drag(160.0f, 300.0f, "thumb-down");
    drag(300.0f, 120.0f, "drag-that-misses-the-thumb");
    // The list opens at its end (scroll 7): a notch up stays there, each notch down goes three rows; the thumb takes
    // the scroll from where it is dragged to.
    std::vector<std::pair<std::size_t, std::string>> reaches{
        {4, "members=25,7@"}, {5, "members=25,4@"},  {6, "members=25,1@"}, {7, "members=25,0@"},
        {9, "members=25,7@"}, {10, "members=25,0@"}, {11, "members=25,1@"}};
    return {"wheel and thumb", Start::Master, std::move(presses), "tab=1", std::move(reaches), {}};
}

// C2 .. 52: the member list of guild "Talas" (17 points) with three members, from the 24th byte on (0x4d7b60).
std::vector<std::byte> TheMemberListPacket()
{
    constexpr std::size_t HeaderBytes = 0x18;
    constexpr std::size_t EntryBytes = 0xd;
    struct Member
    {
        std::string_view name;
        std::uint8_t number;
        std::uint8_t server;
        std::uint8_t status;
    };
    constexpr std::array<Member, 3> members{
        {{"Socio00", 0, 0x84, 0x80}, {"Socio01", 1, 0x01, 0x40}, {"Socio02", 2, 0xff, 0x20}}};
    std::vector<std::byte> bytes(HeaderBytes + EntryBytes * members.size(), std::byte{0});
    bytes[0] = std::byte{0xc2};
    bytes[2] = static_cast<std::byte>(bytes.size());
    bytes[3] = std::byte{0x52};
    bytes[4] = std::byte{0x01};
    bytes[5] = static_cast<std::byte>(members.size());
    bytes[8] = std::byte{17};
    constexpr std::string_view guild = "Talas";
    for (std::size_t at = 0; at < guild.size(); ++at)
        bytes[0x0d + at] = static_cast<std::byte>(guild[at]);
    for (std::size_t index = 0; index < members.size(); ++index)
    {
        const std::size_t first = HeaderBytes + index * EntryBytes;
        for (std::size_t at = 0; at < members[index].name.size(); ++at)
            bytes[first + at] = static_cast<std::byte>(members[index].name[at]);
        bytes[first + 10] = static_cast<std::byte>(members[index].number);
        bytes[first + 11] = static_cast<std::byte>(members[index].server);
        bytes[first + 12] = static_cast<std::byte>(members[index].status);
    }
    return bytes;
}

// C1 .. 0D with the type 2 (the guild's notice): the text from the 14th byte on.
std::vector<std::byte> TheNoticePacket()
{
    constexpr std::string_view text = "Reunion en Devias";
    constexpr std::size_t TextAt = 13;
    std::vector<std::byte> bytes(TextAt + text.size(), std::byte{0});
    bytes[0] = std::byte{0xc1};
    bytes[1] = static_cast<std::byte>(bytes.size());
    bytes[2] = std::byte{0x0d};
    bytes[3] = std::byte{0x02};
    for (std::size_t at = 0; at < text.size(); ++at)
        bytes[TextAt + at] = static_cast<std::byte>(text[at]);
    return bytes;
}

// G opens the window and asks for the list (C1 03 52); the server answers with the 52 and the notice, and the tabs show
// them.
Stretch TheOpening()
{
    std::vector<ScenePress> presses{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
                                    Over(TabLefts[0], TabTop, TabWidth, TabHeight, Gesture::Left, "notice"),
                                    At(Gesture::Hover, 520.0f, 250.0f, "notice-rows"),
                                    Over(TabLefts[1], TabTop, TabWidth, TabHeight, Gesture::Left, "members"),
                                    At(Gesture::Left, 520.0f, 135.0f, "row-1")};
    // The 52 fills the members and the 0D (type 2) the notice's list, before any tab is looked at. A list reads
    // `<chosen row>,<scroll>@<x>,<y>` in the probe (`members=3,0@` is the chosen row 3 and the scroll 0, not a count),
    // and the press on the first row of the members chooses row 2.
    std::vector<std::pair<std::size_t, std::string>> reaches{
        {0, "members=3,0@"}, {0, "notice=1,0@"}, {1, "tab=0"}, {3, "tab=1"}, {4, "members=2,0@"}};
    return {"opening", Start::Joined,      std::move(presses),
            "tab=1",   std::move(reaches), {{0, TheMemberListPacket()}, {0, TheNoticePacket()}}};
}

std::vector<Stretch> TheMoreEdges()
{
    std::vector<Stretch> stretches = TheSecondWindowEdges();
    for (Stretch& stretch : ThePositionsAndUnionEdges())
        stretches.push_back(std::move(stretch));
    return stretches;
}

std::vector<Stretch> TheLastStretches()
{
    return {TheWheelAndTheThumb(), TheOpening()};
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
        // The documents' ports are the scene's, the panels' dialog's too: a new state keeps them.
        const Client::Guild::GuildPorts* ports = m_world->States().guild.ports;
        const Client::Ui::DialogPorts dialogPorts = m_world->States().guild.dialogPorts;
        m_world->States().guild = Client::Guild::GuildState{};
        m_world->States().guild.ports = ports;
        m_world->States().guild.dialogPorts = dialogPorts;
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
        case Start::Joined:
            Client::Tests::JoinTheGuild(world, Client::Tests::MemberStatus, "", 0);
            break;
        case Start::MasterOfTheUnion:
            Client::Tests::JoinTheGuild(world, Client::Tests::MasterStatus, "Talas", 5);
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
                creating = std::format(" field=\"{}\",{} draws={} mark={}",
                                       Client::Tests::Escaped(Client::Tests::RecordedBytes(field.text.Value())),
                                       field.text.Cursor(), field.draws, mark);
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
        std::size_t keptFrom = 1;
        for (std::size_t at = 0; at < stretch.presses.size(); ++at)
        {
            if (stretch.onlyTheLast && at + 1 == stretch.presses.size())
                keptFrom = lines.size();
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
        if (keptFrom > 1)
            lines.erase(lines.begin() + 1, lines.begin() + static_cast<std::ptrdiff_t>(keptFrom));
        return lines;
    }

    static std::vector<Stretch> TheScript()
    {
        std::vector<Stretch> stretches{Tabs(), Lists(), Positions(), Leave(), Union(), Create()};
        for (Stretch& stretch : TheEdges())
            stretches.push_back(std::move(stretch));
        // Added after the first recording: they come last so that the counters of every line before them stay.
        for (Stretch& stretch : TheMoreEdges())
            stretches.push_back(std::move(stretch));
        for (Stretch& stretch : TheLastStretches())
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

// A layout that moves the kick button 10 units right moves its click: the old place misses and the new one opens the
// dialog (the layout is written to the control's base at the draw, preflight X-5).
TEST_F(GuildScenesTest, AMovedLayoutMovesTheKickClick)
{
    StartAfresh(Stretch{"moved", Start::Master, {}, "", {}, {}});
    const Client::Guild::GuildPorts* scenes = m_world->States().guild.ports;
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
    m_world->States().guild.ports = scenes;
}

// The guild master's window opened without a draw yet keeps the corner its last draw left: a place that writes the
// corner (100, 0) at the draw reaches the step a frame later. The frame that opens it, with the mouse at (460, 100),
// is the UI's (the stale rectangle holds it, 450..640), and in the next one only the new rectangle (100..290) does.
TEST_F(GuildScenesTest, TheOpeningFrameKeepsTheStaleCorner)
{
    StartAfresh(Stretch{"opening", Start::NoGuild, {}, "", {}, {}});
    const Client::Guild::GuildPorts* scenes = m_world->States().guild.ports;
    Client::Guild::GuildPorts ports;
    ports.place = [](Client::Guild::GuildLayer layer,
                     const Client::Guild::GuildViews& views) -> std::optional<Client::Guild::GuildPlace>
    {
        if (layer != Client::Guild::GuildLayer::Create || views.create == nullptr)
            return std::nullopt;
        Client::Guild::GuildPlace place;
        place.x = 100;
        return place;
    };
    m_world->States().guild.ports = &ports;
    m_world->Panels().delegated.secondGuild = 1;
    MoveTo(460.0f, 100.0f, Canvas::Right);
    const std::string opening = FrameLine("opens", Probe());
    EXPECT_NE(opening.find("onUi=1"), std::string::npos) << opening;
    EXPECT_EQ(m_world->States().guild.secondWindow.base.x, 100);
    const std::string next = FrameLine("the corner moved", Probe());
    EXPECT_NE(next.find("onUi=0"), std::string::npos) << next;
    MoveTo(110.0f, 100.0f, Canvas::Right);
    const std::string inside = FrameLine("inside the new one", Probe());
    EXPECT_NE(inside.find("onUi=1"), std::string::npos) << inside;
    m_world->States().guild.ports = scenes;
}

// The name field, drawn by `mu-edit` in the guild master's document, types as before: its text, the eight letters it
// takes and Backspace.
TEST_F(GuildScenesTest, TheNameFieldTypesAsBefore)
{
    StartAfresh(Stretch{"name", Start::NoGuild, {}, "", {}, {}});
    static_cast<void>(Play(At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G), Probe()));
    // The server answers the key with the guild master's question.
    Receive({std::byte{0xc1}, std::byte{0x04}, std::byte{0x54}, std::byte{0x00}});
    static_cast<void>(PlayTheScript(
        std::vector<ScenePress>{Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Hover, "create"),
                                Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Left, "create"),
                                Over(NameLeft, NameTop, NameWidth, NameHeight, Gesture::Left, "name-field")},
        Probe()));
    const auto field = [this]() -> const Client::Ui::OldEdit& { return m_world->ChatInput().dialogEdit; };
    // One letter at a time, as the keyboard types them: the ninth and the tenth find the field full.
    std::vector<std::string> lines;
    for (const char* letter : {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J"})
    {
        ScenePress typed = At(Gesture::Text, NameLeft + 10.0f, NameTop + 7.0f, "typed");
        typed.text = letter;
        lines = Play(typed, Probe());
    }
    EXPECT_EQ(std::string(field().text.Value()), "ABCDEFGH") << lines.back();
    EXPECT_EQ(field().text.Cursor(), 8U);
    // The field drew in the document: its letters are among the texts the GUI drew in the last frames.
    bool drawn = false;
    for (const auto& point : m_guiPoints)
        drawn = drawn || std::ranges::find(point.texts, "ABCDEFGH") != point.texts.end();
    EXPECT_TRUE(drawn);
    static_cast<void>(Play(At(Gesture::Key, NameLeft + 10.0f, NameTop + 7.0f, "erase", Key::Backspace), Probe()));
    EXPECT_EQ(std::string(field().text.Value()), "ABCDEFG");
    EXPECT_EQ(field().text.Cursor(), 7U);
}

// The documents sit at the points of the frame where the ported windows were drawn: the war score (stage 2) before the
// guild master's window and the guild window (18), those after the commands, the guild window after the guild master's,
// and the positions' dialog after the windows.
class TheGuildIsDrawnAtItsPointsTest : public GuildScenesTest
{
protected:
    struct Shown
    {
        std::string layer;
        std::size_t point = 0;
    };

    void RecordTheShows()
    {
        auto shown = std::make_shared<std::vector<Shown>>();
        Client::Session::RuntimeStates& states = m_world->States();
        const Client::Guild::GuildPorts* scenes = states.guild.ports;
        m_recorded = *scenes;
        auto show = scenes->show;
        m_recorded.show = [this, shown, show](Client::Guild::GuildLayer layer, const Client::Guild::GuildViews& views)
        {
            using Client::Guild::GuildLayer;
            const char* name = layer == GuildLayer::War      ? "war"
                               : layer == GuildLayer::Window ? "window"
                               : layer == GuildLayer::Create ? "create"
                                                             : "positions";
            shown->push_back({name, m_guiPoints.size()});
            show(layer, views);
        };
        states.guild.ports = &m_recorded;
        auto commands = states.commandsPorts.show;
        states.commandsPorts.show = [this, shown, commands](const Client::Hud::CommandsView& view)
        {
            shown->push_back({"commands", m_guiPoints.size()});
            commands(view);
        };
        m_shows = shown;
    }

    Client::Guild::GuildPorts m_recorded;
    std::shared_ptr<std::vector<Shown>> m_shows;
};

TEST_F(TheGuildIsDrawnAtItsPointsTest, EachOneSitsBetweenItsNeighbours)
{
    const Stretch positions = Positions();
    StartAfresh(positions);
    // The dialog the assign button opens, with the guild window on the members tab.
    constexpr std::size_t UntilTheDialog = 5;
    static_cast<void>(PlayTheScript(std::span(positions.presses).first(UntilTheDialog)));
    Client::Kernel::SoccerScoreGlobals& soccer = m_world->GuildBattle().soccer;
    soccer.active = true;
    Client::Tests::PutGuildText(soccer.firstName, "Teros");
    Client::Tests::PutGuildText(soccer.secondName, "Ceibos");
    m_world->Panels().delegated.secondGuild = 1;
    m_world->Panels().delegated.commands = 1;
    RecordTheShows();
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    const std::size_t frame = m_target.frames.size() - 1;
    std::map<std::string, std::size_t> at;
    for (const Shown& shown : *m_shows)
    {
        ASSERT_LT(shown.point, m_guiPoints.size()) << shown.layer;
        ASSERT_GE(shown.point, points) << shown.layer;
        EXPECT_EQ(m_guiPoints[shown.point].frame, frame) << shown.layer;
        EXPECT_TRUE(m_guiPoints[shown.point].drew) << shown.layer << " draws nothing";
        at[shown.layer] = shown.point;
    }
    ASSERT_EQ(at.size(), 5U) << "war, window, create, positions and commands";
    EXPECT_LT(at["war"], at["commands"]);
    EXPECT_LT(at["commands"], at["create"]);
    EXPECT_LT(at["create"], at["window"]);
    EXPECT_LT(at["window"], at["positions"]);
}

// The skin `movida`: the kick button of its guild window is 10 units to the right and the grid of its guild master's
// window 30 units lower, art and click.
class MovedGuildScenesTest : public GuildScenesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }

    static std::string MarkOf(const std::string& line)
    {
        const std::size_t at = line.find(" mark=");
        return at == std::string::npos ? std::string() : line.substr(at + 6, 8);
    }
};

TEST_F(MovedGuildScenesTest, AMovedButtonMovesItsClick)
{
    StartAfresh(Stretch{"moved", Start::Master, {}, "", {}, {}});
    const std::vector<ScenePress> before{At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G),
                                         Over(TabLefts[1], TabTop, TabWidth, TabHeight, Gesture::Left, "members"),
                                         At(Gesture::Left, 520.0f, 135.0f, "row-1")};
    static_cast<void>(PlayTheScript(before));
    EXPECT_EQ(m_world->States().guild.window.memberButtons[Client::Guild::GuildKickButton].base.x, 0x1c2 + 0x7a + 10);
    // The old place is 572..622 and the new one 582..632: a press at 575 is in the old one only, one at 627 in the new
    // one only.
    const auto kick = [this](float x, const char* note)
    {
        static_cast<void>(Play(At(Gesture::Left, x, MasterTop + SmallHeight / 2.0f, note)));
        return m_world->States().guild.window.dialog;
    };
    EXPECT_EQ(kick(MasterLefts[2] + 3.0f, "old place"), 0U);
    EXPECT_NE(kick(MasterLefts[2] + 55.0f, "new place"), 0U);
}

TEST_F(MovedGuildScenesTest, AMovedGridMovesItsCells)
{
    StartAfresh(Stretch{"moved", Start::NoGuild, {}, "", {}, {}});
    static_cast<void>(Play(At(Gesture::Key, 200.0f, 200.0f, "open-with-g", Key::G), Probe()));
    Receive({std::byte{0xc1}, std::byte{0x04}, std::byte{0x54}, std::byte{0x00}});
    static_cast<void>(PlayTheScript(
        std::vector<ScenePress>{
            Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Hover, "create"),
            Over(CreateLeft, CreateTop, CreateWidth, CreateHeight, Gesture::Left, "create"),
            At(Gesture::Left, PaletteLeft + 3.0f * PaletteStep + 10.0f, PaletteTop + 10.0f, "palette")},
        Probe()));
    EXPECT_EQ(m_world->States().guild.secondWindow.layout.grid.top, 130);
    const auto paint = [this](float y, const char* note)
    {
        const std::vector<std::string> lines = Play(At(Gesture::Left, GridLeft + 7.5f, y, note), Probe());
        return MarkOf(lines.back());
    };
    const std::string start = MarkOf(FrameLine("start", Probe()));
    // The old cell (0, 0) is at 100..115 and the new one at 130..145: the old place does not paint, the new one does.
    EXPECT_EQ(paint(GridTop + 7.5f, "old place"), start);
    EXPECT_NE(paint(GridTop + 30.0f + 7.5f, "new place"), start);
}
} // namespace

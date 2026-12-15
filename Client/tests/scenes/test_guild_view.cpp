#include "Core/PixelSize.h"
#include "Guild/GuildState.h"
#include "Guild/GuildView.h"
#include "Render/PackedColor.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuildScenes.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/HudState.h"
#include "Kernel/WindowLayouts.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The guild's views (social Task 5): what the guild fills and shows the documents, and the drawing they make of it,
// which must equal the drawing recorded before the split (data/guild/quads.txt and handoff.txt), with the rand(), the
// DC, the controls and the uploads it leaves (data/guild/after.txt).
namespace
{
using Client::Tests::GuildCase;
using Client::Tests::GuildScene;
using Client::Tests::RecordedCase;

std::filesystem::path GuildData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "guild" / name;
}

constexpr std::string_view QuadsHeader =
    "social Task 5, Step 1: the quads of each state of support/GuildScenes.h (the guild window with its tabs, the "
    "guild\n"
    "master's window, the positions window and the war score) at 1024 x 768 and 1920 x 1080 on the canvas of its "
    "stage\n"
    "(Right, Hud and Stretch), as the ported drawing at 21684fb9 made them, with the batch's hand-off after each.";

constexpr std::string_view HandOffHeader =
    "social Task 5, Step 1: the batch's state after each case of quads.txt, as the ported drawing left it.";

constexpr std::string_view AfterHeader =
    "social Task 5, Step 1: per state and size, what the ported drawing at 21684fb9 left besides its quads: the "
    "rand()\n"
    "state after it (the world's width, the own record's accesses), the DC's text colors and font (hud.textColors,\n"
    "hud.dcFont), the last text measure (0x77f31b8, 0x77f31bc), the old controls (bases, scrolls, choices, bars, "
    "labels,\n"
    "presses, the corner of the positions window, the name field) and the guild marks uploaded, in order.";

class GuildViewTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // The vertices and the hand-off of `state` on `screen`, drawn by the HUD's function.
    RecordedCase Drawn(const GuildCase& state, Client::Core::PixelSize screen)
    {
        GuildScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        Client::Tests::DrawTheGuildPiece(scene, state);
        return RecordedCase{.name = std::format("{} {}", state.name, Client::Tests::PieceName(state.piece)),
                            .screen = screen,
                            .vertices = Client::Tests::VerticesOf(
                                scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                { return Client::Tests::GuildTextureName(scene.store, slot); }),
                            .handOff = Client::Tests::HandOffOf(scene.sprites)};
    }

    // What the piece leaves besides what it draws.
    std::string AfterOf(const GuildCase& state, Client::Core::PixelSize screen)
    {
        GuildScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        Client::Tests::DrawTheGuildPiece(scene, state);
        const Client::Kernel::HudState& hud = scene.world.Hud();
        return std::format("{} {} {}x{} rand={:08x} text={:08x} background={:08x} font={} measure={}x{} | {} | "
                           "uploads={}",
                           state.name, Client::Tests::PieceName(state.piece), screen.width, screen.height,
                           scene.random.State(), Client::Render::BitsOf(hud.textColors.text),
                           Client::Render::BitsOf(hud.textColors.background), static_cast<int>(hud.dcFont),
                           hud.arrowsTextWidth, hud.arrowsTextHeight, Client::Tests::ControlsOf(scene),
                           Client::Tests::UploadsOf(scene));
    }

    // What the guild's ports saw of `state` at `screen`, and the scene it left.
    struct Seen
    {
        std::optional<Client::Guild::GuildWindowView> window;
        std::optional<Client::Guild::SecondGuildView> create;
        std::optional<Client::Guild::GuildPositionsView> positions;
        std::optional<Client::Guild::WarScoreView> war;
        std::vector<Client::Guild::GuildLayer> layers;
    };

    Seen Shown(GuildScene& scene, const GuildCase& state, Client::Core::PixelSize screen)
    {
        Seen seen;
        Client::Guild::GuildPorts ports;
        ports.show = [&seen](Client::Guild::GuildLayer layer, const Client::Guild::GuildViews& views)
        {
            seen.layers.push_back(layer);
            if (views.window != nullptr)
                seen.window = *views.window;
            if (views.create != nullptr)
                seen.create = *views.create;
            if (views.positions != nullptr)
                seen.positions = *views.positions;
            if (views.war != nullptr)
                seen.war = *views.war;
        };
        scene.sprites.Begin(screen);
        state.setUp(scene);
        scene.Guild().ports = &ports;
        Client::Tests::DrawTheGuildPiece(scene, state);
        scene.Guild().ports = nullptr;
        return seen;
    }

    const GuildCase& StateNamed(std::string_view name) const
    {
        for (const GuildCase& state : Client::Tests::GuildStates)
        {
            if (state.name == name)
                return state;
        }
        ADD_FAILURE() << "no state " << name;
        return Client::Tests::GuildStates.front();
    }

    Seen ShownByName(std::string_view name)
    {
        GuildScene scene(m_data);
        return Shown(scene, StateNamed(name), Client::Tests::GuildScreens[0]);
    }

    Client::Tables::GameData m_data;
};

// Every state at both sizes draws the quads and leaves the batch as recorded before the split.
TEST_F(GuildViewTest, TheSplitDrawsTheSameGuild)
{
    std::vector<RecordedCase> drawn;
    for (const GuildCase& state : Client::Tests::GuildStates)
    {
        for (const Client::Core::PixelSize screen : Client::Tests::GuildScreens)
            drawn.push_back(Drawn(state, screen));
    }
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteRecordedCases(GuildData("quads.txt"), drawn, QuadsHeader);
        std::vector<RecordedCase> leaves = drawn;
        for (RecordedCase& recorded : leaves)
            recorded.vertices.clear();
        Client::Tests::WriteRecordedCases(GuildData("handoff.txt"), leaves, HandOffHeader);
        Client::Tests::FailBecauseRecorded(GuildData("quads.txt"));
        return;
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(GuildData("quads.txt"));
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(GuildData("handoff.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
}

// Every state at both sizes leaves the rand(), the DC, the controls and the uploads as the ported drawing did.
TEST_F(GuildViewTest, TheFillsLeaveTheRandTheDcAndTheControlsAsTheyWere)
{
    std::vector<std::string> lines;
    for (const GuildCase& state : Client::Tests::GuildStates)
    {
        for (const Client::Core::PixelSize screen : Client::Tests::GuildScreens)
            lines.push_back(AfterOf(state, screen));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(GuildData("after.txt"), lines, AfterHeader))
        ADD_FAILURE() << differ;
}

// Each layer shows its view at its point of the frame, with what the window draws.
TEST_F(GuildViewTest, TheViewsHoldWhatTheWindowsDraw)
{
    const Seen notice = ShownByName("notice-master");
    ASSERT_TRUE(notice.window.has_value());
    EXPECT_EQ(notice.layers, std::vector<Client::Guild::GuildLayer>{Client::Guild::GuildLayer::Window});
    const Client::Guild::GuildWindowView& window = *notice.window;
    EXPECT_TRUE(window.inGuild);
    EXPECT_EQ(window.tab, 0);
    EXPECT_FALSE(window.title.empty());
    EXPECT_EQ(window.guildLine, "Talas ( Score:17 )");
    EXPECT_EQ(window.notice.size(), 5U);
    EXPECT_FALSE(window.tabs[0].label.text.empty());
    EXPECT_EQ(window.leave.kind, "normal");
    EXPECT_FALSE(window.leave.label.empty());
    EXPECT_EQ(window.noticeFrame.frame.width, 0x88);

    const Seen none = ShownByName("no-guild");
    ASSERT_TRUE(none.window.has_value());
    EXPECT_FALSE(none.window->inGuild);
    EXPECT_FALSE(none.window->noGuildLines[0].empty());

    const Seen members = ShownByName("members-master");
    ASSERT_TRUE(members.window.has_value());
    EXPECT_TRUE(members.window->membersShown);
    EXPECT_FALSE(members.window->members.empty());
    EXPECT_TRUE(members.window->masterButtonsShown);
    EXPECT_EQ(members.window->masterButtons[2].kind, "normal");
    bool master = false;
    for (const Client::Guild::GuildMemberRowView& row : members.window->members)
        master = master || row.rank == "maestro";
    EXPECT_TRUE(master);

    const Seen unions = ShownByName("union-after-tab-0");
    ASSERT_TRUE(unions.window.has_value());
    EXPECT_FALSE(unions.window->noUnion);
    EXPECT_EQ(unions.window->unions.size(), 3U);

    const Seen noUnion = ShownByName("union-none");
    ASSERT_TRUE(noUnion.window.has_value());
    EXPECT_TRUE(noUnion.window->noUnion);
    EXPECT_EQ(noUnion.window->noUnionLines[0].kind, "");
    EXPECT_EQ(noUnion.window->noUnionLines[5].kind, "resaltada");

    const Seen name = ShownByName("page-name-typed-caret-on");
    ASSERT_TRUE(name.create.has_value());
    EXPECT_EQ(name.create->page, 1);
    EXPECT_TRUE(name.create->nameFieldShown);
    EXPECT_TRUE(name.create->nameFieldFocused);
    EXPECT_EQ(name.layers, std::vector<Client::Guild::GuildLayer>{Client::Guild::GuildLayer::Create});

    const Seen positions = ShownByName("positions-battle-master");
    ASSERT_TRUE(positions.positions.has_value());
    EXPECT_TRUE(positions.positions->battleMasterChosen);
    EXPECT_FALSE(positions.positions->assistantChosen);

    const Seen war = ShownByName("war-blue");
    ASSERT_TRUE(war.war.has_value());
    EXPECT_TRUE(war.war->shown);
    EXPECT_EQ(war.war->sides[0].kind, "equipo");
    EXPECT_EQ(war.war->sides[1].kind, "otro");
    EXPECT_FALSE(ShownByName("war-red").war->sides[0].kind == "equipo");
    EXPECT_TRUE(ShownByName("second-score").war->secondScore);
    EXPECT_FALSE(ShownByName("no-war").war->shown);
}

// The texts come in UTF-8: a notice row with "\xe9" and a member called "\xd1" and "\xfa" in the game's bytes.
TEST_F(GuildViewTest, TextsComeComposedInUtf8)
{
    const Seen notice = ShownByName("notice-member");
    ASSERT_TRUE(notice.window.has_value());
    EXPECT_EQ(notice.window->notice[3].text, "Gran evento m\xC3\xA9s");
    const Seen members = ShownByName("members");
    ASSERT_TRUE(members.window.has_value());
    bool found = false;
    for (const Client::Guild::GuildMemberRowView& row : members.window->members)
        found = found || row.name == "\xC3\x91"
                                     "and\xC3\xBA";
    EXPECT_TRUE(found);
}

// The mark editor's 64 squares, 16 colors and chosen color are the slots the game painted them in.
TEST_F(GuildViewTest, TheMarksUploadAsTheyDid)
{
    GuildScene scene(m_data);
    const Seen seen = Shown(scene, StateNamed("page-name-four-colors"), Client::Tests::GuildScreens[0]);
    ASSERT_TRUE(seen.create.has_value());
    const Client::Guild::SecondGuildView& create = *seen.create;
    const auto& mark = scene.Guild().table[static_cast<std::size_t>(Client::Kernel::CreatingGuildIndex)].mark;
    for (std::size_t cell = 0; cell < create.cellSources.size(); ++cell)
    {
        EXPECT_EQ(create.cellSources[cell].value, Client::Render::FirstGuildSwatchTextureSlot.value + mark[cell]);
    }
    for (std::size_t color = 0; color < create.paletteSources.size(); ++color)
        EXPECT_EQ(create.paletteSources[color].value, Client::Render::FirstGuildSwatchTextureSlot.value + color);
    EXPECT_EQ(create.chosenSource.value, Client::Render::FirstGuildSwatchTextureSlot.value + scene.Guild().markColor);
    // The guild window's own mark and the union rows' marks: each row has a slot of its own (P-C289).
    const Seen unions = ShownByName("union-after-tab-0");
    ASSERT_EQ(unions.window->unions.size(), 3U);
    for (std::size_t row = 0; row < 3; ++row)
        EXPECT_EQ(unions.window->unions[row].markSource.value,
                  Client::Render::FirstGuildUnionMarkTextureSlot.value + row);
}

// The three layouts are the original's numbers.
TEST_F(GuildViewTest, TheDefaultLayoutsAreTheOriginals)
{
    const Client::Guild::GuildLayout window;
    EXPECT_EQ(window.width, 190);
    EXPECT_EQ(window.height, 433);
    EXPECT_EQ(window.close, (Client::Kernel::LayoutBox{25, 395, 24, 24}));
    EXPECT_EQ(window.tabs[0], (Client::Kernel::LayoutBox{15, 75, 52, 16}));
    EXPECT_EQ(window.tabs[1], (Client::Kernel::LayoutBox{67, 75, 52, 16}));
    EXPECT_EQ(window.tabs[2], (Client::Kernel::LayoutBox{119, 75, 52, 16}));
    EXPECT_EQ(window.memberList, (Client::Kernel::LayoutBox{16, 345, 157, 235}));
    EXPECT_EQ(window.memberButtons[2], (Client::Kernel::LayoutBox{122, 350, 50, 18}));
    const Client::Guild::SecondGuildLayout second;
    EXPECT_EQ(second.close, (Client::Kernel::LayoutBox{25, 395, 24, 24}));
    EXPECT_EQ(second.grid, (Client::Kernel::LayoutBox{50, 100, 120, 120}));
    EXPECT_EQ(second.palette, (Client::Kernel::LayoutBox{15, 260, 160, 40}));
    EXPECT_EQ(second.create, (Client::Kernel::LayoutBox{45, 90, 100, 20}));
    EXPECT_EQ(second.mark, (Client::Kernel::LayoutBox{45, 114, 100, 20}));
    EXPECT_EQ(second.next, (Client::Kernel::LayoutBox{97, 360, 50, 18}));
    EXPECT_EQ(second.back, (Client::Kernel::LayoutBox{45, 360, 50, 18}));
    EXPECT_EQ(second.nameField, (Client::Kernel::LayoutBox{63, 60, 70, 14}));
    const Client::Guild::GuildPositionsLayout positions;
    EXPECT_EQ(positions.width, 213);
    EXPECT_EQ(positions.height, 250);
    EXPECT_EQ(positions.assistant, (Client::Kernel::LayoutBox{20, 19, 170, 20}));
    EXPECT_EQ(positions.battleMaster, (Client::Kernel::LayoutBox{20, 41, 170, 20}));
    EXPECT_EQ(positions.ok, (Client::Kernel::LayoutBox{55, 117, 50, 18}));
    EXPECT_EQ(positions.cancel, (Client::Kernel::LayoutBox{110, 117, 50, 18}));
}

// The state's constructors and the layouts agree: the old controls sit where the constructors put them.
TEST_F(GuildViewTest, TheLayoutsPlaceTheOldControlsWhereTheConstructorsDid)
{
    Client::Guild::GuildState fresh;
    const Client::Guild::GuildLayout& layout = fresh.window.layout;
    EXPECT_EQ(fresh.window.memberList.base.x, fresh.window.base.x + layout.memberList.left);
    EXPECT_EQ(fresh.window.memberList.base.y, fresh.window.base.y + layout.memberList.top);
    for (std::size_t button = 0; button < 3; ++button)
    {
        EXPECT_EQ(fresh.window.memberButtons[button].base.x, fresh.window.base.x + layout.memberButtons[button].left);
        EXPECT_EQ(fresh.window.memberButtons[button].base.y, fresh.window.base.y + layout.memberButtons[button].top);
        EXPECT_EQ(fresh.window.tabButtons[button].base.x, fresh.window.base.x + layout.tabButtons[button].left);
        EXPECT_EQ(fresh.window.tabButtons[button].base.y, fresh.window.base.y + layout.tabButtons[button].top);
    }
    EXPECT_EQ(fresh.secondWindow.buttons[2].base.x, fresh.secondWindow.base.x + fresh.secondWindow.layout.next.left);
    EXPECT_EQ(fresh.secondWindow.buttons[3].base.x, fresh.secondWindow.base.x + fresh.secondWindow.layout.back.left);
}

// The notice list stays where it was until tab 0 is drawn (100 high), and the union list hangs from its height.
TEST_F(GuildViewTest, EachListIsWrittenWhereItsTabWritesIt)
{
    GuildScene before(m_data);
    Shown(before, StateNamed("union-before-tab-0"), Client::Tests::GuildScreens[0]);
    EXPECT_EQ(before.Guild().window.unionList.base.y, before.Guild().window.base.y + 0x6e + 100);
    GuildScene after(m_data);
    const Seen seen = Shown(after, StateNamed("union-after-tab-0"), Client::Tests::GuildScreens[0]);
    EXPECT_EQ(after.Guild().window.unionList.base.y, after.Guild().window.base.y + 0x6e + 0x50);
    ASSERT_TRUE(seen.window.has_value());
    EXPECT_EQ(seen.window->unionsBottom, after.Guild().window.unionList.base.y);
    GuildScene tab0(m_data);
    Shown(tab0, StateNamed("notice-member"), Client::Tests::GuildScreens[0]);
    EXPECT_EQ(tab0.Guild().window.noticeList.base.x, tab0.Guild().window.base.x + 0x1c);
    EXPECT_EQ(tab0.Guild().window.noticeList.base.y, tab0.Guild().window.base.y + 0x154);
    EXPECT_EQ(tab0.Guild().window.noticeList.base.width, 0x88);
}
} // namespace

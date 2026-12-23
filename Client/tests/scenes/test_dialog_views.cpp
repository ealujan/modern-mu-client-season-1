#include "Render/TextureSlot.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Ui/GameDialogs.h"
#include "Render/Pass3D.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Items/UiItemDrawing.h"
#include "Hud/GameInventoryHud.h"
#include "Events/EventsState.h"
#include "Core/Windows1252.h"
#include "Core/Windows1252BestFit.h"
#include "Hud/Dialogs/DialogViewDrawing.h"
#include "Hud/Dialogs/GameDialogDrawing.h"
#include "Hud/Dialogs/GameDialogFill.h"
#include "Hud/ModuleStates.h"
#include "ChaosMix/ChaosMixState.h"
#include "Tables/TextIndex.h"
#include "PersonalShop/PersonalShopWindow.h"
#include "Render/PackedColor.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/DialogView.h"
#include "Ui/Dialogs.h"
#include "Ui/GameHudContext.h"
#include "Ui/UiCanvas.h"
#include "Ui/Widget.h"
#include "support/DialogDocuments.h"
#include "support/DialogScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The Esc menu and the notices as a view (dialogs Task 3): the fill and the drawing from the view do what the ported
// drawing did, as recorded in data/dialogs/.
namespace
{
using Client::Tests::DialogScene;
using Client::Tests::DialogState;
using Client::Tests::RecordedCase;
namespace Dialogs = Client::Hud::Dialogs;

// The mix's.
constexpr std::size_t MixPlays = 74;
// The recorded plays of the menu's and the notices' states: each one on each of its screens.
constexpr std::size_t RecordedPlays = 134;
// The same for the boxes' and the questions' states.
constexpr std::size_t BoxAndQuestionPlays = 280;

std::filesystem::path DialogData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "dialogs" / name;
}

// The lines of after.txt by "name pieces WxH".
std::vector<std::string> RecordedAfterLines()
{
    std::ifstream file(DialogData("after.txt"), std::ios::binary);
    std::vector<std::string> lines;
    for (std::string line; std::getline(file, line);)
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty() && line.front() != '#')
            lines.push_back(std::move(line));
    }
    return lines;
}

std::string RecordedAfterLine(const std::vector<std::string>& lines, const std::string& start)
{
    const auto found = std::ranges::find_if(lines, [&](const std::string& line) { return line.starts_with(start); });
    return found == lines.end() ? std::string() : *found;
}

class DialogViewsTest : public Client::Tests::GoldenDataTest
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

    // The states of the dialogs' stage whose open dialog this task fills.
    std::vector<const DialogState*> NoticeStates() const
    {
        return Client::Tests::MenuAndNoticeStates(m_data);
    }

    // Null without a state of that name.
    static const DialogState* StateNamed(std::string_view name)
    {
        for (const DialogState& state : Client::Tests::DialogStates())
        {
            if (state.name == name)
                return &state;
        }
        return nullptr;
    }

    // Fills the open dialog's view on the canvas of its stage.
    static Client::Core::Expected<Client::Ui::DialogView, std::string> Fill(DialogScene& scene,
                                                                            Client::Ui::GameHudContext& context)
    {
        const Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(scene.world);
        Client::Ui::DialogView view;
        if (auto filled = Dialogs::FillTheOpenDialog(context, states, view); !filled.HasValue())
            return Client::Core::Unexpected(std::move(filled).Error());
        return view;
    }

    Client::Ui::DialogView ViewOf(DialogScene& scene) const
    {
        Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
        const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
        auto view = Fill(scene, context);
        EXPECT_TRUE(view.HasValue()) << view.Error();
        return view.HasValue() ? std::move(view).Value() : Client::Ui::DialogView{};
    }

    Client::Tables::GameData m_data;
};

// Fill then draw leaves the recorded quads and batch, rand(), globals and texts, for every state of the two groups.
TEST_F(DialogViewsTest, TheSplitDrawsTheSameNotices)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DialogData("quads.txt"));
    const std::vector<std::string> after = RecordedAfterLines();
    std::size_t played = 0;
    for (const DialogState* state : NoticeStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(*state))
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, screen.width, screen.height));
            DialogScene scene(m_data);
            scene.sprites.Begin(screen);
            scene.Open(*state);
            Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
            const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
            auto view = Fill(scene, context);
            ASSERT_TRUE(view.HasValue()) << view.Error();
            Dialogs::DrawTheDialogView(context, view.Value());
            const auto recorded = std::ranges::find_if(quads, [&](const RecordedCase& entry)
                                                       { return entry.name == state->name && entry.screen == screen; });
            ASSERT_NE(recorded, quads.end());
            Client::Tests::ExpectTheSameVertices(
                Client::Tests::VerticesOf(scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                          { return Client::Tests::DialogTextureName(scene.store, slot); }),
                recorded->vertices);
            EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), recorded->handOff);
            const std::string line = Client::Tests::DialogAfterLine(scene, *state, screen, {});
            EXPECT_TRUE(RecordedAfterLine(after, line + " | ") != "") << line;
            ++played;
        }
    }
    EXPECT_EQ(played, RecordedPlays);
}

// The fill alone leaves the DC's font and colors, the measure, the EDITs' counters and the focus as the drawing did:
// what follows it in the frame reads them.
TEST_F(DialogViewsTest, TheFillLeavesWhatTheDrawLeft)
{
    const std::vector<std::string> after = RecordedAfterLines();
    std::size_t played = 0;
    std::vector<const DialogState*> states = NoticeStates();
    const std::vector<const DialogState*> boxes = Client::Tests::BoxAndQuestionStates(m_data);
    states.insert(states.end(), boxes.begin(), boxes.end());
    const std::vector<const DialogState*> mix = Client::Tests::MixDocumentStates(m_data);
    states.insert(states.end(), mix.begin(), mix.end());
    for (const DialogState* state : states)
    {
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(*state))
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, screen.width, screen.height));
            DialogScene scene(m_data);
            scene.sprites.Begin(screen);
            scene.Open(*state);
            // The two mix titles stop half way, with what the original had written by then.
            Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
            const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
            static_cast<void>(Fill(scene, context));
            const std::string recorded =
                RecordedAfterLine(after, std::format("{} dialogs {}x{} ", state->name, screen.width, screen.height));
            ASSERT_FALSE(recorded.empty());
            EXPECT_NE(recorded.find(" | " + Client::Tests::DialogProbeOf(scene.world) + " | "), std::string::npos)
                << Client::Tests::DialogProbeOf(scene.world) << "\n"
                << recorded;
            ++played;
        }
    }
    EXPECT_EQ(played, RecordedPlays + BoxAndQuestionPlays + MixPlays);
}

// 0x62dc2c: the mouse lights a row of the Esc menu with x in (0x103, 0x17c).
TEST_F(DialogViewsTest, TheMenuRowsLightWithTheDrawingsEdges)
{
    for (const auto& [x, lit] :
         {std::pair{0x103, false}, std::pair{0x104, true}, std::pair{0x17b, true}, std::pair{0x17c, false}})
    {
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        Client::Ui::PushDialog(scene.world.Dialogs(), Client::Ui::EscapeMenuDialog);
        scene.mouse = Client::Ui::Point{x, 70};
        const Client::Ui::DialogView view = ViewOf(scene);
        ASSERT_EQ(view.buttons.size(), 5u);
        EXPECT_EQ(view.layer, Client::Ui::DialogLayer::Menu);
        EXPECT_EQ(view.kind, "menu");
        EXPECT_EQ(view.buttons[0].state, lit ? "encima" : "normal") << x;
        EXPECT_EQ(view.buttons[1].state, "normal") << x;
    }
}

// 0xa4's OK stays white: its state says whether a bundle is chosen, and its `art` that the quad is not tinted. The
// mix's title has a word of its own: "titulo" is the event boxes' green tint.
TEST_F(DialogViewsTest, TheUnmixOkSaysWhetherABundleIsChosen)
{
    for (const auto& [name, state] : {std::pair{"jewel-unmix-soul-3-bundles-chosen", "elegido"},
                                      std::pair{"jewel-unmix-soul-3-bundles-unchosen", "gris"}})
    {
        SCOPED_TRACE(name);
        const DialogState* dialog = StateNamed(name);
        ASSERT_NE(dialog, nullptr);
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        scene.Open(*dialog);
        const Client::Ui::DialogView view = ViewOf(scene);
        ASSERT_EQ(view.buttons.size(), 4u);
        EXPECT_EQ(view.buttons[2].art, "caja-blanca");
        EXPECT_EQ(view.buttons[2].state, state);
        EXPECT_EQ(Client::Ui::MixTintOf(view.buttons[2].art, view.buttons[2].state), "normal");
        ASSERT_FALSE(view.rows.empty());
        EXPECT_EQ(view.rows.back().kind, "titulo-mezcla");
    }
}

// The names and the game's own bytes reach the view in UTF-8 and come back to the same bytes.
TEST_F(DialogViewsTest, TextsComeComposedInUtf8)
{
    DialogScene invited(m_data);
    invited.sprites.Begin(Client::Core::PixelSize{1024, 768});
    const DialogState* invitedState = StateNamed("party-invitation");
    ASSERT_NE(invitedState, nullptr);
    invited.Open(*invitedState);
    const Client::Ui::DialogView invitation = ViewOf(invited);
    ASSERT_EQ(invitation.rows.size(), 2u);
    EXPECT_NE(invitation.rows[0].text.find("\xc3\x91"
                                           "and\xc3\xba"),
              std::string::npos)
        << invitation.rows[0].text;
    EXPECT_EQ(invitation.kind, "si-no");

    DialogScene moved(m_data);
    moved.sprites.Begin(Client::Core::PixelSize{1024, 768});
    const DialogState* movedState = StateNamed("ok-90");
    ASSERT_NE(movedState, nullptr);
    moved.Open(*movedState);
    const Client::Ui::DialogView error = ViewOf(moved);
    constexpr std::string_view Korean = "\xbc\xad\xb9\xf6 \xc0\xcc\xc0\xfc\xbd\xc3 \xbf\xc0\xb7\xf9 \xb9\xdf\xbb\xfd : "
                                        "\xb9\xae\xc0\xc7 \xb9\xd9\xb6\xf7";
    ASSERT_EQ(error.rows.size(), 1u);
    EXPECT_EQ(error.rows[0].text, Client::Core::DecodeWindows1252(Korean));
    EXPECT_EQ(Client::Core::EncodeWindows1252Xp(error.rows[0].text), std::string(Korean));

    std::string every;
    for (int byte = 1; byte < 256; ++byte)
        every.push_back(static_cast<char>(byte));
    EXPECT_EQ(Client::Core::EncodeWindows1252Xp(Client::Core::DecodeWindows1252(every)), every);
}

// 0x77's sprintf has no stop in the drawing (no buffer size is known for it): a long format comes out whole, as today.
TEST_F(DialogViewsTest, TheInvitationsSprintfHasNoStopOfItsOwnAsToday)
{
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    const DialogState* invitation = StateNamed("party-invitation");
    ASSERT_NE(invitation, nullptr);
    scene.Open(*invitation);
    const std::string format = std::string(250, 'x') + "%s";
    const Client::Tables::TextTable texts = Client::Tests::MakeTextTable({{418, format}, {425, "?"}});
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    context.texts = &texts;
    const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
    auto view = Fill(scene, context);
    ASSERT_TRUE(view.HasValue()) << view.Error();
    EXPECT_GT(view.Value().rows.at(0).text.size(), 250u);
}

// The number box is masked: the view holds a star for each digit, and the digits nowhere.
TEST_F(DialogViewsTest, NoViewHoldsAPasswordOrAKey)
{
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    const DialogState* typed = StateNamed("number-7d-typed-caret-on");
    ASSERT_NE(typed, nullptr);
    scene.Open(*typed);
    const Client::Ui::DialogView view = ViewOf(scene);
    EXPECT_EQ(view.kind, "numero");
    ASSERT_TRUE(view.fieldShown);
    EXPECT_TRUE(view.field.masked);
    EXPECT_EQ(view.field.text, "*******");
    for (const Client::Ui::DialogRowView& row : view.rows)
        EXPECT_EQ(row.text.find("1234567"), std::string::npos);
    for (const Client::Ui::DialogButtonView& button : view.buttons)
        EXPECT_TRUE(button.label.empty());
}

// 0x630af0..0x630cb8: the number EDIT, 0x46 x 0xe at (0xf3, 0x62), with the background at 0.
TEST_F(DialogViewsTest, TheNumberBoxesViewHoldsTheEditsBoxAndColors)
{
    for (const std::string_view name : {"number-7d-typed-caret-on", "number-95-typed-caret-on"})
    {
        SCOPED_TRACE(name);
        const DialogState* state = StateNamed(name);
        ASSERT_NE(state, nullptr);
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        scene.Open(*state);
        const Client::Ui::DialogView view = ViewOf(scene);
        ASSERT_TRUE(view.fieldShown);
        EXPECT_EQ(view.fieldX, 243.0f);
        EXPECT_EQ(view.fieldY, 98.0f);
        EXPECT_EQ(view.fieldWidth, 70.0f);
        EXPECT_EQ(view.fieldHeight, 14.0f);
        EXPECT_EQ(view.fieldColor, Client::Render::PackedColor{0xffffffffu});
        EXPECT_EQ(view.fieldBackground, Client::Render::PackedColor{0x00000000u});
    }
}

// 0x63086c..0x6308c3: the money EDIT, 0x46 x 0xe at (0x11b, 0x5f). Its colors are the ones its last owner left: black
// from the constructor, and 0 after the personal shop's box (0x5eba70).
TEST_F(DialogViewsTest, TheMoneyBoxsViewHoldsTheEditAsItsLastOwnerLeftIt)
{
    const DialogState* state = StateNamed("money-typed-caret-on");
    ASSERT_NE(state, nullptr);
    for (const bool afterTheShop : {false, true})
    {
        SCOPED_TRACE(afterTheShop);
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        if (afterTheShop)
        {
            Client::PersonalShop::OpenTheShopDialog(scene.world, Client::PersonalShop::ShopPriceMode);
            scene.world.Dialogs().current = 0;
        }
        scene.Open(*state);
        const Client::Ui::DialogView view = ViewOf(scene);
        ASSERT_EQ(view.kind, "dinero");
        ASSERT_TRUE(view.fieldShown);
        EXPECT_EQ(view.field.text, "500000");
        EXPECT_EQ(view.fieldX, 283.0f);
        EXPECT_EQ(view.fieldY, 95.0f);
        EXPECT_EQ(view.fieldWidth, 70.0f);
        EXPECT_EQ(view.fieldHeight, 14.0f);
        EXPECT_EQ(view.fieldColor, Client::Render::PackedColor{0xffffffffu});
        EXPECT_EQ(view.fieldBackground, Client::Render::PackedColor{afterTheShop ? 0x00000000u : 0xff000000u});
    }
}

// 0x471ae0 sets 0x7d3a10c back to 0x9c every frame it draws: that write is not an opening, or its buttons would never
// follow a skin.
TEST_F(DialogViewsTest, TheConfirmBoxesDrawIsNotAnOpening)
{
    const DialogState* state = StateNamed("confirm-two-buttons-2-rows");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    const std::uint32_t openings = scene.world.Dialogs().openings;
    for (int frame = 0; frame < 3; ++frame)
    {
        const auto drawn = Client::Tests::DrawTheDialogPiece(scene, *state);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    }
    EXPECT_EQ(scene.world.Dialogs().current, 0x9c);
    EXPECT_EQ(scene.world.Dialogs().openings, openings);
    EXPECT_FALSE(scene.sprites.Vertices().empty());
}

// Fill then draw leaves what was recorded for every state of the boxes and the questions; the two mix titles that stop
// half way leave what the original had drawn by then.
TEST_F(DialogViewsTest, TheSplitDrawsTheSameBoxesAndQuestions)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DialogData("quads.txt"));
    const std::vector<std::string> after = RecordedAfterLines();
    std::size_t played = 0;
    std::size_t stopped = 0;
    for (const DialogState* state : Client::Tests::BoxAndQuestionStates(m_data))
    {
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(*state))
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, screen.width, screen.height));
            DialogScene scene(m_data);
            scene.sprites.Begin(screen);
            scene.Open(*state);
            Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
            const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
            const Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(scene.world);
            Client::Ui::DialogView view;
            const auto filled = Dialogs::FillTheOpenDialog(context, states, view);
            EXPECT_TRUE(scene.sprites.Vertices().empty()) << "the fill draws nothing";
            EXPECT_TRUE(scene.tap.drawn.empty()) << "the fill draws nothing";
            Dialogs::DrawTheDialogView(context, view);
            const auto recorded = std::ranges::find_if(quads, [&](const RecordedCase& entry)
                                                       { return entry.name == state->name && entry.screen == screen; });
            ASSERT_NE(recorded, quads.end());
            Client::Tests::ExpectTheSameVertices(
                Client::Tests::VerticesOf(scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                          { return Client::Tests::DialogTextureName(scene.store, slot); }),
                recorded->vertices);
            EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), recorded->handOff);
            const std::string line = Client::Tests::DialogAfterLine(scene, *state, screen, filled);
            EXPECT_TRUE(RecordedAfterLine(after, line + " | ") != "") << line;
            stopped += filled.HasValue() ? 0U : 1U;
            ++played;
        }
    }
    EXPECT_EQ(played, BoxAndQuestionPlays);
    EXPECT_EQ(stopped, 4u);
}

// 0x631297..0x6313fa: the fill spends the click of a pressed arrow (Q-C553); the page moves in the step.
TEST_F(DialogViewsTest, TheArrowSpendsTheClickInTheFill)
{
    const DialogState* state = StateNamed("paged-middle-left-pressed");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    ASSERT_TRUE(scene.world.Mouse().pendingClick);
    const std::int8_t page = scene.world.DialogBox().page;

    const Client::Ui::DialogView view = ViewOf(scene);

    EXPECT_FALSE(scene.world.Mouse().pendingClick);
    EXPECT_EQ(scene.world.DialogBox().page, page);
    EXPECT_EQ(view.kind, "paginas");
    EXPECT_EQ(view.arrows[0].state, "apretada");
    EXPECT_EQ(view.arrows[1].state, "normal");
    EXPECT_EQ(ViewOf(scene).arrows[0].state, "encima") << "the click is spent";
}

// 0x631150..0x631182: 0x8d's box by its lines and answers, from 4 rows of 40 to 9 (an answer more than the 10 it holds
// stops the fill, with its box worked out).
TEST_F(DialogViewsTest, TheAnswersBoxGrowsFromFourToNineRows)
{
    struct Case
    {
        std::int32_t lines;
        std::int32_t answers;
        std::int32_t rows;
    };
    for (const Case& box : {Case{0, 0, 4}, Case{7, 0, 4}, Case{7, 3, 5}, Case{7, 6, 7}, Case{7, 10, 8}, Case{7, 11, 9}})
    {
        SCOPED_TRACE(std::format("{} lines, {} answers", box.lines, box.answers));
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        Client::Ui::PushDialog(scene.world.Dialogs(), Client::Ui::AnswersDialog);
        scene.world.DialogBox().lineCount = box.lines;
        scene.world.DialogBox().answerCount = box.answers;
        Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
        const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
        const Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(scene.world);
        Client::Ui::DialogView view;
        const auto filled = Dialogs::FillTheOpenDialog(context, states, view);
        EXPECT_EQ(filled.HasValue(), box.answers <= 10);
        EXPECT_EQ(view.layer, Client::Ui::DialogLayer::Box);
        EXPECT_EQ(view.frameTop, 60);
        EXPECT_EQ(view.frameRows, box.rows);
    }
}

// A long strcpy goes on in the next 0x26 bytes, and the row reads to the first '\0'.
TEST_F(DialogViewsTest, ARowThatSpillsReadsOnAsToday)
{
    const DialogState* state = StateNamed("message-spills-into-the-next");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    const Client::Ui::DialogView view = ViewOf(scene);
    ASSERT_FALSE(view.rows.empty());
    EXPECT_GT(view.rows[0].text.size(), Client::Ui::DialogRowBytes);
    EXPECT_EQ(view.rows[0].text, Client::Core::DecodeWindows1252(Client::Ui::DialogRow(scene.world.DialogBox(), 0)));
}

TEST_F(DialogViewsTest, TheEventRowsAreTheEventObjects)
{
    for (const std::string_view name :
         {"event-8b-devil-square", "event-97-blood-castle-won", "event-9b-chaos-castle-lost"})
    {
        SCOPED_TRACE(name);
        const DialogState* state = StateNamed(name);
        ASSERT_NE(state, nullptr);
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        scene.Open(*state);
        const Client::Ui::DialogView view = ViewOf(scene);
        EXPECT_EQ(view.kind, "evento");
        EXPECT_FALSE(view.rows.empty());
        EXPECT_EQ(view.frameRows, name.starts_with("event-9b") ? 4 : 7);

        DialogScene none(m_data);
        none.sprites.Begin(Client::Core::PixelSize{1024, 768});
        none.Open(*state);
        none.world.States().events.eventObject.reset();
        const Client::Ui::DialogView empty = ViewOf(none);
        EXPECT_TRUE(empty.rows.empty());
        EXPECT_EQ(empty.buttons.size(), view.buttons.size());
    }
}

// DialogItemOf's table, in the view.
TEST_F(DialogViewsTest, TheItemShowsForTheDialogsThatDrawIt)
{
    struct Case
    {
        std::int32_t id;
        std::int32_t warning;
        bool shown;
    };
    for (const Case& dialog : {Case{0x94, 0, false}, Case{0x94, 1, true}, Case{0x94, 5, true}, Case{0x96, 0, true},
                               Case{0x98, 0, false}, Case{0x98, 1, true}, Case{0x98, 5, false}, Case{0x99, 0, true},
                               Case{0xa8, 0, true}, Case{0x9a, 1, false}, Case{0x91, 1, false}, Case{0x8a, 1, false}})
    {
        SCOPED_TRACE(std::format("{:#x} with {}", dialog.id, dialog.warning));
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        Client::Ui::PushDialog(scene.world.Dialogs(), dialog.id);
        scene.world.Trade().warningKind = dialog.warning;
        EXPECT_EQ(ViewOf(scene).itemShown, dialog.shown);
    }
}

// 0x63326f..0x633283: (245, 115, 40, 60) without ports, or with a port whose document has no box yet.
TEST_F(DialogViewsTest, TheItemBoxIsTheOriginalsWithoutPorts)
{
    const DialogState* state = StateNamed("item-96-kind-1");
    ASSERT_NE(state, nullptr);
    Client::Ui::DialogPorts noBox;
    noBox.itemBox = [] { return std::optional<Client::Ui::DialogItemBox>(); };
    Client::Ui::DialogPorts moved;
    moved.itemBox = [] { return std::optional(Client::Ui::DialogItemBox{.x = 300.0f}); };
    const auto originsWith = [&](const Client::Ui::DialogPorts* ports)
    {
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        scene.Open(*state);
        Client::Tests::DialogItemsRig rig;
        rig.models.Begin(Client::Render::Pass3D{});
        Client::Items::UiItemResources resources = rig.Resources(scene, scene.sprites.Screen());
        Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
        const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
        context.uiItems = &resources;
        const auto drawn = Client::Hud::DrawTheDialogItem(context, scene.world.States().items, 2000.0f, ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        Client::Items::CloseUiItemPass(resources);
        return rig.TriangleOrigins();
    };
    const auto original = originsWith(nullptr);
    ASSERT_FALSE(original.empty());
    EXPECT_EQ(originsWith(&noBox), original);
    EXPECT_NE(originsWith(&moved), original);
}

// A box has its document: with a port, the game draws nothing of it.
TEST_F(DialogViewsTest, ABoxIsShownByItsDocumentAndNotDrawnByTheGame)
{
    const DialogState* state = StateNamed("message-2-rows");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    std::vector<Client::Ui::DialogView> shown;
    Client::Ui::DialogPorts ports;
    ports.show = [&shown](const Client::Ui::DialogView& view) { shown.push_back(view); };
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
    Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(scene.world);
    states.dialogs = &ports;
    const auto drawn = Dialogs::DrawTheGameDialogs(context, states);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown.front().layer, Client::Ui::DialogLayer::Box);
    EXPECT_TRUE(scene.sprites.Vertices().empty());
    EXPECT_TRUE(scene.tap.drawn.empty());
}

// With a port, `show` gets the view and the ported drawing stays out; with no dialog open it is still called, so a
// document can hide.
TEST_F(DialogViewsTest, ThePortShowsTheViewInPlaceOfTheDrawing)
{
    for (const std::int32_t id : {Client::Ui::EscapeMenuDialog, 0})
    {
        SCOPED_TRACE(id);
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        if (id != 0)
            Client::Ui::PushDialog(scene.world.Dialogs(), id);
        std::vector<Client::Ui::DialogView> shown;
        Client::Ui::DialogPorts ports;
        ports.show = [&shown](const Client::Ui::DialogView& view) { shown.push_back(view); };
        Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
        const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
        Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(scene.world);
        states.dialogs = &ports;
        const auto drawn = Dialogs::DrawTheGameDialogs(context, states);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        ASSERT_EQ(shown.size(), 1u);
        EXPECT_EQ(shown.front().open, id != 0);
        EXPECT_EQ(shown.front().id, id);
        EXPECT_TRUE(scene.sprites.Vertices().empty());
        EXPECT_TRUE(scene.tap.drawn.empty());
    }
}

// Fill then draw leaves what was recorded for every state of the chaos box mode and the jewel mix.
TEST_F(DialogViewsTest, TheSplitDrawsTheSameMix)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DialogData("quads.txt"));
    const std::vector<std::string> after = RecordedAfterLines();
    std::size_t played = 0;
    for (const DialogState* state : Client::Tests::MixDocumentStates(m_data))
    {
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(*state))
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, screen.width, screen.height));
            DialogScene scene(m_data);
            scene.sprites.Begin(screen);
            scene.Open(*state);
            Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
            const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
            const auto view = Fill(scene, context);
            ASSERT_TRUE(view.HasValue()) << view.Error();
            EXPECT_TRUE(view.Value().open);
            EXPECT_EQ(view.Value().layer, Client::Ui::DialogLayer::Mix);
            EXPECT_TRUE(scene.sprites.Vertices().empty()) << "the fill draws nothing";
            EXPECT_TRUE(scene.tap.drawn.empty()) << "the fill draws nothing";
            Dialogs::DrawTheDialogView(context, view.Value());
            const auto recorded = std::ranges::find_if(quads, [&](const RecordedCase& entry)
                                                       { return entry.name == state->name && entry.screen == screen; });
            ASSERT_NE(recorded, quads.end());
            Client::Tests::ExpectTheSameVertices(
                Client::Tests::VerticesOf(scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                          { return Client::Tests::DialogTextureName(scene.store, slot); }),
                recorded->vertices);
            EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), recorded->handOff);
            const std::string line = Client::Tests::DialogAfterLine(scene, *state, screen, {});
            EXPECT_TRUE(RecordedAfterLine(after, line + " | ") != "") << line;
            ++played;
        }
    }
    EXPECT_EQ(played, MixPlays);
}

// Q-C950: the font and the color of a jewel's name do not come back before the next one.
TEST_F(DialogViewsTest, TheChosenJewelLeavesItsFontToTheNext)
{
    const DialogState* bless = StateNamed("jewel-choice-bless");
    const DialogState* soul = StateNamed("jewel-choice-soul");
    ASSERT_NE(bless, nullptr);
    ASSERT_NE(soul, nullptr);
    DialogScene first(m_data);
    first.sprites.Begin(Client::Core::PixelSize{1024, 768});
    first.Open(*bless);
    const Client::Ui::DialogView view = ViewOf(first);
    ASSERT_GE(view.buttons.size(), 2u);
    EXPECT_EQ(view.buttons[0].state, "elegido");
    EXPECT_EQ(view.buttons[1].state, "no-elegido");
    EXPECT_EQ(view.buttons[0].labelRow.kind, "rotulo");
    EXPECT_EQ(view.buttons[0].labelRow.font, "bold");
    EXPECT_EQ(view.buttons[1].labelRow.kind, "heredado");
    EXPECT_EQ(view.buttons[1].labelRow.font, "bold");
    EXPECT_EQ(view.buttons[1].labelRow.color, Client::Render::PackedColor{0xfffff0c8u});

    DialogScene second(m_data);
    second.sprites.Begin(Client::Core::PixelSize{1024, 768});
    second.Open(*soul);
    const Client::Ui::DialogView other = ViewOf(second);
    ASSERT_GE(other.buttons.size(), 2u);
    EXPECT_EQ(other.buttons[0].labelRow.kind, "heredado");
    EXPECT_EQ(other.buttons[0].labelRow.font, "normal");
    EXPECT_EQ(other.buttons[0].labelRow.color, Client::Render::PackedColor{0xffffffffu});
    EXPECT_EQ(other.buttons[1].labelRow.font, "bold");
}

// 0x6e5660's list: 8 of its 12 rows from the fifth on.
TEST_F(DialogViewsTest, TheBundlesScrollAsToday)
{
    const DialogState* state = StateNamed("jewel-unmix-soul-12-bundles-at-the-end");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    const Client::Ui::DialogView view = ViewOf(scene);
    const Client::ChaosMix::JewelBundleList& list = scene.world.States().chaosMix.jewels.bundles;
    ASSERT_EQ(list.rows.size(), 12u);
    ASSERT_TRUE(view.listShown);
    EXPECT_EQ(view.list.firstShown, 4);
    ASSERT_EQ(view.listRows.size(), 8u);
    for (std::size_t row = 0; row < view.listRows.size(); ++row)
    {
        const auto level = static_cast<int>(list.rows[row + 4].level);
        EXPECT_TRUE(view.listRows[row].text.ends_with(std::format(",  {}", (level + 1) * 10))) << row;
        // The twelfth is chosen, the last one shown.
        EXPECT_EQ(view.listRows[row].kind.empty(), row != 7) << row;
        if (row > 0)
        {
            EXPECT_EQ(view.listRows[row].y, view.listRows[row - 1].y - 13);
        }
    }
}

// 0x46ebe0: the fill keeps the list's place and bar for the step, without drawing.
TEST_F(DialogViewsTest, TheBundleListKeepsItsFrameForTheStep)
{
    const DialogState* state = StateNamed("jewel-unmix-soul-12-bundles-scrolled");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    const Client::Ui::DialogView view = ViewOf(scene);
    const Client::ChaosMix::JewelBundleList& list = scene.world.States().chaosMix.jewels.bundles;
    EXPECT_TRUE(scene.sprites.Vertices().empty());
    // As recorded after the ported drawing.
    EXPECT_EQ(list.x, 228);
    EXPECT_EQ(list.y, 349);
    EXPECT_EQ(list.barTop, 252.0f);
    EXPECT_EQ(list.barBottom, 337.0f);
    EXPECT_EQ(view.list.left, 228);
    EXPECT_EQ(view.list.top, 349 - 0x6d);
    EXPECT_EQ(view.list.trackTop, list.barTop);
    EXPECT_EQ(view.list.placedThumbHeight, list.thumbHeight);
}

// 0x62fd43: a result's text past its 256 bytes stops the fill, with the frame left to draw.
TEST_F(DialogViewsTest, TheResultTextStillStopsWhenLong)
{
    const std::string longText(200, 'a');
    const Client::Tables::TextTable texts = Client::Tests::MakeTextTable(
        {{Client::Tables::Texts::MixJewelText, longText}, {Client::Tables::Texts::ToText, longText}, {858, "b"}});
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    Client::Ui::PushDialog(scene.world.Dialogs(), 0xa6);
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    context.texts = &texts;
    const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
    const Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(scene.world);
    Client::Ui::DialogView view;
    const auto filled = Dialogs::FillTheOpenDialog(context, states, view);
    ASSERT_FALSE(filled.HasValue());
    EXPECT_NE(filled.Error().find("0x62fd43"), std::string::npos) << filled.Error();
    EXPECT_EQ(view.frameRows, 2);
    EXPECT_TRUE(view.rows.empty());
    EXPECT_TRUE(view.buttons.empty());
}
} // namespace

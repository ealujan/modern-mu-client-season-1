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
#include "Guild/GuildDrawing.h"
#include "Guild/GuildState.h"
#include "Hud/GameHud.h"
#include "Hud/GameMoveWindow.h"
#include "Hud/MoveWindowView.h"
#include "Core/Windows1252.h"
#include "Core/Windows1252BestFit.h"
#include "Hud/Dialogs/GameDialogDrawing.h"
#include "Hud/Dialogs/GameDialogFill.h"
#include "Hud/ModuleStates.h"
#include "ChaosMix/ChaosMixState.h"
#include "Tables/TextIndex.h"
#include "PersonalShop/PersonalShopWindow.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/OldWindowBase.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/DialogView.h"
#include "Ui/Dialogs.h"
#include "Ui/GameHudContext.h"
#include "Ui/KitColors.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Ui/Widget.h"
#include "support/DialogDocuments.h"
#include "support/DialogScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiScenes.h"
#include "support/GuiParity.h"
#include "support/SceneDataFiles.h"

#include "Items/ItemsState.h"
#include "Crt/CrtRandom.h"
#include "Tables/DialogTable.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Kernel/ActorState.h"
#include "Events/EventMapObject.h"
#include "ChaosMix/JewelBundleList.h"
#include "Kernel/PartyMembers.h"
#include "Social/SocialState.h"
#include "Ui/ChatInput.h"
#include "Ui/GameUiState.h"
#include "Ui/OldControls.h"
#include "Audio/SoundId.h"
#include "Maps/MapId.h"
#include "support/RecordingTextDrawer.h"
#include "Kernel/PersonalShopState.h"
#include <initializer_list>
#include <iterator>
#include <memory>
#include <tuple>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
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
// The panels' dialog's and /move's.
constexpr std::size_t PanelPlays = 42;
constexpr std::size_t MovePlays = 20;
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
    EXPECT_EQ(ViewOf(scene).kind, "confirmar");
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

// The states of the panels' dialog's piece, or of /move's.
std::vector<const DialogState*> StatesOf(Client::Tests::DialogPiece piece)
{
    std::vector<const DialogState*> states;
    for (const DialogState& state : Client::Tests::DialogStates())
    {
        if (state.piece == piece)
            states.push_back(&state);
    }
    return states;
}

// 0x65ff12 and 0x660856: the fill gives the buttons their texts, the first time, and their places.
TEST_F(DialogViewsTest, ThePanelsDialogPlacesAndLabelsItsButtonsInTheFill)
{
    const DialogState* state = StateNamed("panels-yes-no");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    Client::Ui::PanelDialogState& dialog = scene.world.Panels().delegated.panelDialog;
    for (Client::Ui::OldButton& button : dialog.buttons)
    {
        button.label.reset();
        button.base.x = button.base.y = 0;
    }
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);

    const auto view = Client::Guild::FillThePanelDialog(context, dialog, scene.world.States().guild);

    ASSERT_TRUE(view.HasValue()) << view.Error();
    for (const Client::Ui::OldButton& button : dialog.buttons)
        EXPECT_TRUE(button.label.has_value());
    Client::Ui::PanelDialogState placed = dialog;
    Client::Ui::PlaceThePanelDialog(placed);
    ASSERT_EQ(view.Value().buttons.size(), 2u);
    for (std::size_t index = 0; index < 2; ++index)
    {
        const Client::Ui::DialogButtonView& shown = view.Value().buttons[index];
        const Client::Ui::OldButton& button = placed.buttons[index];
        EXPECT_EQ(dialog.buttons[index].base.x, button.base.x);
        EXPECT_EQ(dialog.buttons[index].base.y, button.base.y);
        EXPECT_EQ(shown.x, static_cast<float>(button.base.x));
        EXPECT_EQ(shown.y, static_cast<float>(button.base.y));
        EXPECT_EQ(shown.zone, static_cast<int>(index));
        EXPECT_FALSE(shown.label.empty());
        EXPECT_EQ(shown.labelRow.text, shown.label);
        EXPECT_EQ(shown.labelRow.color, Client::Ui::KitColors::Pearl) << "the ink the drawing paints it in";
    }
}

// 0x660b41: the seconds that have passed are written while the timer is filled.
TEST_F(DialogViewsTest, TheTimerWritesItsSecondsInTheFill)
{
    const DialogState* state = StateNamed("panels-timer-2500ms");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    Client::Ui::PanelDialogState& dialog = scene.world.Panels().delegated.panelDialog;
    ASSERT_EQ(dialog.elapsedSeconds, 0u);
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);

    const auto view = Client::Guild::FillThePanelDialog(context, dialog, scene.world.States().guild);

    ASSERT_TRUE(view.HasValue()) << view.Error();
    EXPECT_EQ(dialog.elapsedSeconds, 2u);
    EXPECT_TRUE(view.Value().timerShown);
    EXPECT_GT(view.Value().timerWidth, 0.0f);
    EXPECT_GT(view.Value().timerDu, 0.0f);
}

// A closed dialog has nothing to show, and the positions window draws itself.
TEST_F(DialogViewsTest, AClosedOrHookedPanelsDialogFillsNothing)
{
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    Client::Ui::PanelDialogState& dialog = scene.world.Panels().delegated.panelDialog;
    const auto closed = Client::Guild::FillThePanelDialog(context, dialog, scene.world.States().guild);
    ASSERT_TRUE(closed.HasValue()) << closed.Error();
    EXPECT_FALSE(closed.Value().open);
    dialog.opened = 1;
    Client::Ui::HookThePanelDialog(dialog, Client::Ui::PanelDialogHooks::GuildPositions);
    const auto hooked = Client::Guild::FillThePanelDialog(context, dialog, scene.world.States().guild);
    ASSERT_TRUE(hooked.HasValue()) << hooked.Error();
    EXPECT_FALSE(hooked.Value().open);
}

// The castle siege's: a timer and no button. With or without a port, the batch is left as the drawing did.
TEST_F(DialogViewsTest, ATimedDialogWithoutButtonsLeavesTheSameBatchWithAndWithoutAPort)
{
    const DialogState* state = StateNamed("panels-timer-2500ms");
    ASSERT_NE(state, nullptr);
    const auto handOff = [&](bool throughAPort)
    {
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        scene.Open(*state);
        scene.world.Panels().delegated.panelDialog.flags = Client::Ui::PanelDialogTimed;
        if (throughAPort)
            scene.world.States().guild.dialogPorts.show = [](const Client::Ui::DialogView& view)
            { EXPECT_TRUE(view.buttons.empty()); };
        scene.sprites.SetColor(Client::Render::Color{.red = 0.5f});
        scene.sprites.SetBlend(Client::Render::BlendMode::Additive);
        EXPECT_TRUE(Client::Tests::DrawTheDialogPiece(scene, *state).HasValue());
        EXPECT_TRUE(scene.sprites.Vertices().empty());
        return Client::Tests::HandOffOf(scene.sprites);
    };

    const auto without = handOff(false);

    EXPECT_EQ(without.blend, Client::Render::BlendMode::Opaque);
    EXPECT_EQ(handOff(true), without);
}

// The panels' lines are Windows-1252: the view holds them in UTF-8, which comes back to the same bytes, and an empty
// line gives no row and keeps its place.
TEST_F(DialogViewsTest, ThePanelsLinesKeepTheirAccentsAndTheEmptyOnesTheirPlace)
{
    const DialogState* state = StateNamed("panels-ok");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    Client::Ui::PanelDialogState& dialog = scene.world.Panels().delegated.panelDialog;
    dialog.lines[0] = "\xd1"
                      "and\xfa";
    dialog.lines[1].clear();
    dialog.lines[2] = "tercera";
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);

    const auto view = Client::Guild::FillThePanelDialog(context, dialog, scene.world.States().guild);

    ASSERT_TRUE(view.HasValue()) << view.Error();
    ASSERT_EQ(view.Value().rows.size(), 2u);
    EXPECT_EQ(view.Value().rows[0].text, "\xc3\x91"
                                         "and\xc3\xba");
    EXPECT_EQ(view.Value().rows[1].text, "tercera");
    EXPECT_EQ(view.Value().rows[1].y - view.Value().rows[0].y, 2 * 15);
    EXPECT_EQ(Client::Core::EncodeWindows1252Xp(view.Value().rows[0].text), "\xd1"
                                                                            "and\xfa");
}

TEST_F(DialogViewsTest, AMoveDestinationKeepsItsAccents)
{
    const DialogState* state = StateNamed("move");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    scene.world.States().tables.moves[0].name = "\xd1"
                                                "and\xfa";
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    const Client::Ui::HudCanvasScope left(context, Client::Render::Canvas::Left);

    const auto view = Client::Hud::FillTheMoveWindow(context, scene.world.States().tables);

    ASSERT_TRUE(view.HasValue()) << view.Error();
    EXPECT_EQ(view.Value().rows[0].name, "\xc3\x91"
                                         "and\xc3\xba");
    EXPECT_EQ(Client::Core::EncodeWindows1252Xp(view.Value().rows[0].name), "\xd1"
                                                                            "and\xfa");
}

// Q-C183: each destination opens and closes the own record, 3848 rand() each time.
TEST_F(DialogViewsTest, TheMoveRowsTakeTheOwnRecordsRandoms)
{
    const DialogState* state = StateNamed("move");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    const std::uint32_t before = scene.random.State();

    const auto view = Client::Hud::FillTheMoveWindow(context, scene.world.States().tables);

    ASSERT_TRUE(view.HasValue()) << view.Error();
    ASSERT_EQ(view.Value().rows.size(), 6u);
    EXPECT_EQ(Client::Tests::RandomsBetween(before, scene.random.State()), 6u * 3848u);
    EXPECT_EQ(view.Value().rows[0].nameKind, "permitido");
    EXPECT_EQ(view.Value().rows[1].nameKind, "denegado");
    EXPECT_EQ(view.Value().rows[1].levelKind, "falta");
    EXPECT_EQ(view.Value().rows[2].zenKind, "falta");
    EXPECT_EQ(view.Value().rows[2].levelKind, "denegado");
}

// 0x448fbd..0x449050: the columns of the four design widths; 1280 is laid out as 1024 at its own size.
TEST_F(DialogViewsTest, TheMoveColumnsFollowTheDesignWidth)
{
    const DialogState* state = StateNamed("move");
    ASSERT_NE(state, nullptr);
    const auto columnsOn = [&](Client::Core::PixelSize screen)
    {
        DialogScene scene(m_data);
        scene.sprites.Begin(screen);
        scene.Open(*state);
        Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
        const Client::Ui::HudCanvasScope left(context, Client::Render::Canvas::Left);
        const auto view = Client::Hud::FillTheMoveWindow(context, scene.world.States().tables);
        EXPECT_TRUE(view.HasValue()) << view.Error();
        const Client::Hud::MoveWindowView move = view.HasValue() ? view.Value() : Client::Hud::MoveWindowView{};
        EXPECT_EQ(move.middle, move.width / 2);
        EXPECT_EQ(move.closeTop, move.height - move.rowHeight);
        EXPECT_EQ(move.firstRowY, move.rowHeight + 0x1b);
        return std::array<std::int32_t, 4>{move.width, move.nameX, move.levelX, move.zenX};
    };
    EXPECT_EQ(columnsOn({640, 480}), (std::array<std::int32_t, 4>{0xbe, 0x2d, 0x69, 0x9b}));
    EXPECT_EQ(columnsOn({800, 600}), (std::array<std::int32_t, 4>{0xaa, 0x28, 100, 0x91}));
    EXPECT_EQ(columnsOn({1024, 768}), (std::array<std::int32_t, 4>{0x96, 0x23, 0x5a, 0x82}));
    EXPECT_EQ(columnsOn({1280, 1024}), (std::array<std::int32_t, 4>{0x96, 0x23, 0x5a, 0x82}));
}

// With a port, the panels' dialog hands it the view, draws nothing and leaves the batch as the drawing did.
TEST_F(DialogViewsTest, ThePanelsPortShowsTheViewInPlaceOfTheDrawing)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DialogData("quads.txt"));
    std::size_t played = 0;
    for (const DialogState* state : StatesOf(Client::Tests::DialogPiece::PanelDialog))
    {
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(*state))
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, screen.width, screen.height));
            DialogScene scene(m_data);
            scene.sprites.Begin(screen);
            scene.Open(*state);
            std::size_t shown = 0;
            scene.world.States().guild.dialogPorts.show = [&shown](const Client::Ui::DialogView& view)
            { shown += view.open ? 1U : 0U; };
            // Not what the piece leaves, so that the port's path has to set it.
            scene.sprites.SetColor(Client::Render::Color{.red = 0.5f});
            scene.sprites.SetBlend(Client::Render::BlendMode::Additive);

            const auto drawn = Client::Tests::DrawTheDialogPiece(scene, *state);

            ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
            EXPECT_EQ(shown, 1u);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
            const auto recorded = std::ranges::find_if(quads, [&](const RecordedCase& entry)
                                                       { return entry.name == state->name && entry.screen == screen; });
            ASSERT_NE(recorded, quads.end());
            EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), recorded->handOff);
            ++played;
        }
    }
    EXPECT_EQ(played, PanelPlays);
}

// With a port, the overlays hand it the view and draw nothing; the batch is left as the drawing leaves it.
TEST_F(DialogViewsTest, TheMovePortShowsTheViewInPlaceOfTheDrawing)
{
    const DialogState* state = StateNamed("move");
    ASSERT_NE(state, nullptr);
    DialogScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    scene.Open(*state);
    Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
    const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
    Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(scene.world);
    std::vector<Client::Hud::MoveWindowView> shown;
    Client::Hud::MovePorts ports;
    ports.show = [&shown](const Client::Hud::MoveWindowView& view) { shown.push_back(view); };
    states.move = &ports;

    const auto drawn = Client::Hud::DrawTheOverlays(context, states);

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_TRUE(shown.front().open);
    EXPECT_EQ(shown.front().rows.size(), 6u);
    EXPECT_TRUE(scene.sprites.Vertices().empty());
    EXPECT_TRUE(scene.tap.drawn.empty());
    EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites).blend, Client::Render::BlendMode::Opaque);
}
} // namespace

// What the deleted ported drawing's tests held (test_game_dialog_drawing.cpp, dialogs Task 15), on the view that the
// dialogs' stage hands its documents: in 640 × 480, with made-up texts and the world in Lorencia (0), Devias (2) and
// Noria (3). Where the art lies, its UVs and its blends are the documents' tests (test_season1_dialogs.cpp and the
// pixel tests, over data/dialogs/quads.txt).
namespace
{
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::PackedColor;
using Client::Render::SpriteBatch;
using Client::Ui::DialogButtonView;
using Client::Ui::DialogRowView;
using Client::Ui::DialogView;
using Client::Ui::GameHudContext;
using Kinds = std::vector<std::string>;
using Words = std::vector<std::string>;
using Frame = std::array<std::int32_t, 3>; // frameTop, frameRows, frameHeight

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::int32_t Lorencia = 0;
constexpr std::int32_t Devias = 2;
constexpr std::int32_t Noria = 3;
// RecordingTextDrawer: 6 columns per letter.
constexpr int LetterWidth = Client::Tests::RecordingTextDrawer::LetterWidth;

// x = center − (cx / 2) of a text in 640 × 480.
int CenteredAt(int center, std::string_view text)
{
    return center - static_cast<int>(text.size()) * LetterWidth / 2;
}

int CenteredX(std::string_view text)
{
    return CenteredAt(0x140, text);
}

// A text of the view as the game's bytes, with its left in 640 × 480.
struct ShownText
{
    std::string text;
    int x = 0;
    int y = 0;
    std::string font;
    std::string kind;
    std::string tint;
    PackedColor color{};
    PackedColor background{};
};

// The view's rows in the order the game writes them: in the mix, each button's label after the rows before it and the
// bundle list where the view says; elsewhere, 0xa8's labels before the rows.
std::vector<const DialogRowView*> RowsInOrder(const DialogView& view)
{
    std::vector<const DialogRowView*> rows;
    std::size_t row = 0;
    if (view.layer == Client::Ui::DialogLayer::Mix)
    {
        for (std::size_t index = 0; index <= view.buttons.size(); ++index)
        {
            const bool past = index == view.buttons.size();
            const std::size_t before = past ? view.rows.size() : view.buttons[index].rowsBefore;
            for (; row < before && view.rows[row].kind != "titulo-mezcla"; ++row)
                rows.push_back(&view.rows[row]);
            if (view.listShown && index == view.buttonsBeforeList)
            {
                for (const DialogRowView& listed : view.listRows)
                    rows.push_back(&listed);
            }
            if (!past)
                rows.push_back(&view.buttons[index].labelRow);
        }
    }
    else
    {
        for (const DialogButtonView& button : view.buttons)
        {
            if (button.art == "suerte")
                rows.push_back(&button.labelRow);
        }
    }
    for (; row < view.rows.size(); ++row)
        rows.push_back(&view.rows[row]);
    return rows;
}

std::vector<ShownText> ShownTextsOf(const DialogView& view)
{
    std::vector<ShownText> texts;
    for (const DialogRowView* row : RowsInOrder(view))
    {
        const std::string bytes = Client::Core::EncodeWindows1252Xp(row->text).value_or(std::string());
        if (bytes.empty())
            continue;
        texts.push_back({.text = bytes,
                         .x = row->centered ? CenteredAt(row->x, bytes) : row->x,
                         .y = row->y,
                         .font = row->font,
                         .kind = row->kind,
                         .tint = row->tint,
                         .color = row->color,
                         .background = row->background});
    }
    return texts;
}

template <std::size_t Size> void Name(std::array<std::byte, Size>& name, std::string_view text)
{
    name = {};
    for (std::size_t at = 0; at < text.size() && at < Size; ++at)
        name[at] = static_cast<std::byte>(text[at]);
}

class FilledDialogs
{
public:
    explicit FilledDialogs(std::int32_t map)
    {
        world.CurrentMap() = Client::Maps::MapId{map};
        sprites.Begin(Screen640);
    }

    // The dialogs' stage, with a port that keeps what it shows.
    Client::Core::Expected<void, std::string> Draw()
    {
        view = {};
        shows = 0;
        Client::Ui::DialogPorts ports;
        ports.show = [this](const DialogView& shown)
        {
            view = shown;
            ++shows;
        };
        GameHudContext context{.world = world,
                               .random = random,
                               .ownRecordDepth = world.OwnRecordDepth(),
                               .cellXDepth = cellDepth,
                               .cellYDepth = cellDepth,
                               .hud = world.Hud(),
                               .crywolfSandOverlay = world.Crywolf().sandOverlay,
                               .sound = sound,
                               .sprites = sprites,
                               .text = text,
                               .texts = &texts,
                               .mouse = mouse,
                               .arrowHeld = arrowHeld};
        Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(context.world);
        states.dialogs = &ports;
        auto drawn = Dialogs::DrawTheGameDialogs(context, states);
        EXPECT_TRUE(sprites.Vertices().empty()) << "the documents draw the dialog, not the game";
        EXPECT_TRUE(text.texts.empty()) << "the documents write the texts, not the game";
        return drawn;
    }

    [[nodiscard]] std::vector<ShownText> Shown() const
    {
        return ShownTextsOf(view);
    }

    [[nodiscard]] Words Texts() const
    {
        Words words;
        for (const ShownText& shown : Shown())
            words.push_back(shown.text);
        return words;
    }

    // The kind of each text, or in the mix its tint.
    [[nodiscard]] Kinds ColorKinds() const
    {
        Kinds kinds;
        for (const ShownText& shown : Shown())
            kinds.push_back(view.layer == Client::Ui::DialogLayer::Mix ? shown.tint : shown.kind);
        return kinds;
    }

    // Each button as "art state".
    [[nodiscard]] Words Buttons() const
    {
        Words buttons;
        for (const DialogButtonView& button : view.buttons)
            buttons.push_back(button.art + " " + button.state);
        return buttons;
    }

    // The mix's tint of each button.
    [[nodiscard]] Words Tints() const
    {
        Words tints;
        for (const DialogButtonView& button : view.buttons)
            tints.emplace_back(Client::Ui::MixTintOf(button.art, button.state));
        return tints;
    }

    [[nodiscard]] Frame FrameShown() const
    {
        return {view.frameTop, view.frameRows, view.frameHeight};
    }

    void ExpectButtonAt(std::size_t index, float x, float y) const
    {
        ASSERT_LT(index, view.buttons.size());
        EXPECT_FLOAT_EQ(view.buttons[index].x, x) << index;
        EXPECT_FLOAT_EQ(view.buttons[index].y, y) << index;
    }

    WorldState world;
    Client::Crt::CrtRandom random;
    std::uint8_t cellDepth = 0;
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    Client::Tests::RecordingTextDrawer text{sprites};
    Client::Ui::Point mouse{};
    bool arrowHeld = false;
    DialogView view;
    int shows = 0;
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable({
        {381, "salir"},
        {382, "otro servidor"},
        {383, "otro personaje"},
        {384, "cerrar"},
        {385, "opciones"},
        {390, "nombre corto"},
        {391, "simbolo invalido"},
        {392, "nombre"},
        {393, "no permitido"},
        {401, "uno"},
        {402, "sin conexion"},
        {405, "primero"},
        {406, "segundo"},
        {409, "fin"},
        {418, "de %s"},
        {419, "comerciar?"},
        {420, "zen al almacen"},
        {421, "zen del almacen"},
        {422, "zen al comercio"},
        {425, "entrar a la party?"},
        {426, "marca vacia"},
        {427, "nro"},
        {428, "seguro?"},
        {430, "guerra de %s"},
        {431, "aceptas?"},
        {432, "aceptas la batalla?"},
        {423, "sin zen"},
        {424, "tope del comercio"},
        {440, "contrasena incorrecta"},
        {441, "ya estaba trancado"},
        {442, "iguales"},
        {445, "distinta"},
        {857, "ganaste"},
        {858, "mision cumplida"},
        {859, "perdiste"},
        {860, "mision sin cumplir"},
        {861, "exp %d"},
        {863, "puntos %d"},
        {1128, "titulo de la tienda"},
        {1129, "precio del item"},
    });
};

// 0x62db60 with no dialog: white, the text colors and the font, and normal blending at the end; the port gets a closed
// view, so that a document hides.
TEST(GameDialogViewTest, WithoutADialogItOnlyLeavesTheState)
{
    FilledDialogs tested(Lorencia);
    tested.world.Hud().textColors = {.text = PackedColor{0xff00ff00u}, .background = PackedColor{0x80000000u}};
    tested.sprites.SetColor({0.5f, 0.5f, 0.5f, 1.0f});

    ASSERT_TRUE(tested.Draw().HasValue());
    EXPECT_EQ(tested.shows, 1);
    EXPECT_FALSE(tested.view.open);
    EXPECT_TRUE(tested.view.rows.empty());
    EXPECT_TRUE(tested.view.buttons.empty());
    EXPECT_EQ(tested.sprites.Blend(), BlendMode::Alpha);
    EXPECT_EQ(tested.world.Hud().textColors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(tested.world.Hud().textColors.background, PackedColor{});
    EXPECT_EQ(tested.world.Hud().dcFont, Client::Render::Text::FontKind::Normal);
}

// 0x62dbcf: the 5 buttons, the mouse's one lit, and the centered texts.
TEST(GameDialogViewTest, TheEscapeMenuHasItsButtonsAndItsTexts)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        FilledDialogs tested(map);
        tested.world.Dialogs().current = Client::Ui::EscapeMenuDialog;
        tested.mouse = {0x110, 95};

        ASSERT_TRUE(tested.Draw().HasValue());
        EXPECT_EQ(tested.Buttons(),
                  (Words{"menu normal", "menu encima", "menu normal", "menu normal", "menu normal"}));
        for (std::size_t at = 0; at < 5; ++at)
            tested.ExpectButtonAt(at, 260.0f, 60.0f + 30.0f * static_cast<float>(at));

        EXPECT_EQ(tested.Texts(), (Words{"salir", "otro servidor", "otro personaje", "opciones", "cerrar"}));
        const std::vector<ShownText> texts = tested.Shown();
        EXPECT_EQ(texts.at(3).x, CenteredX("opciones"));
        EXPECT_EQ(texts.at(3).y, 0x9b);
        EXPECT_EQ(texts.at(4).y, 0xb9);
        // 0x554180 leaves the size of the last text.
        EXPECT_EQ(tested.world.Hud().arrowsTextWidth, 6 * LetterWidth);
        EXPECT_EQ(tested.sprites.Blend(), BlendMode::Alpha);
    }
}

// 0x630e14: the short frame of 0x8a, the button with its state and the lines centered from y = ((7 − 2) · 0x12) / 2
// + 0x4c.
TEST(GameDialogViewTest, TheMessageBoxHasItsFrameButtonAndRows)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        FilledDialogs tested(map);
        Client::Ui::OpenMessageBox(tested.world.DialogBox(), tested.world.Dialogs(),
                                   "una caja con un texto bastante largo para dos renglones");
        tested.world.DialogBox().buttons[0].state = 2;

        ASSERT_TRUE(tested.Draw().HasValue());
        EXPECT_EQ(tested.view.layer, Client::Ui::DialogLayer::Box);
        EXPECT_EQ(tested.FrameShown(), (Frame{60, 4, 0}));
        EXPECT_EQ(tested.Buttons(), (Words{"aceptar encima"}));
        tested.ExpectButtonAt(0, static_cast<float>(0x47 + 213), static_cast<float>(0x8c + 60));

        const std::vector<ShownText> texts = tested.Shown();
        ASSERT_EQ(texts.size(), 2u);
        EXPECT_EQ(texts[0].text, "una caja con un texto bastante largo ");
        EXPECT_EQ(texts[0].y, (5 * 0x12) / 2 + 0x4c);
        EXPECT_EQ(texts[1].y, (5 * 0x12) / 2 + 0x4c + 0x12);
    }
}

// 0x631297: the arrows of 0x8c, the one at the limit gray; the mouse's one spends the click (Q-C553).
TEST(GameDialogViewTest, ThePagedArrowsTakeTheClick)
{
    FilledDialogs tested(Lorencia);
    tested.world.Dialogs().current = Client::Ui::PagedDialog;
    tested.world.DialogBox().page = 0;
    tested.world.DialogBox().lastPage = 2;
    tested.world.Mouse().pendingClick = true;
    tested.mouse = {0x180, 0xd0};

    ASSERT_TRUE(tested.Draw().HasValue());
    EXPECT_FALSE(tested.world.Mouse().pendingClick);
    EXPECT_TRUE(tested.view.arrows[0].shown);
    EXPECT_TRUE(tested.view.arrows[1].shown);
    EXPECT_EQ(tested.view.arrows[0].state, "tope");
    EXPECT_EQ(tested.view.arrows[1].state, "apretada");

    // Without the click, the arrow with the mouse is only hovered.
    ASSERT_TRUE(tested.Draw().HasValue());
    EXPECT_EQ(tested.view.arrows[1].state, "encima");
}

// 0x632a2b: boxes 0x8b, 0x97 and 0x9b without the event object have no text; with it, the one of its method +0x10 by
// the object's type and not by the box (test_event_drawing checks each one), in Lorencia and in Devias.
TEST(GameDialogViewTest, TheEventBoxesHaveTheTextOfTheEventObject)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        FilledDialogs tested(map);
        Client::Session::RuntimeStates& runtime = tested.world.States();
        tested.world.Dialogs().current = 0x97;
        ASSERT_TRUE(tested.Draw().HasValue());
        EXPECT_EQ(tested.FrameShown(), (Frame{60, 7, 0}));
        EXPECT_TRUE(tested.view.buttons.empty());
        EXPECT_TRUE(tested.Texts().empty());

        runtime.events.eventObject = Client::Events::EventMapObject{.kind = Client::Events::EventMapKind::BloodCastle};
        const auto drawn = tested.Draw();
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(tested.FrameShown(), (Frame{60, 7, 0}));
        EXPECT_EQ(tested.Texts(), (Words{"perdiste", "mision sin cumplir", "exp 0", "puntos 0"}));
    }
}

// 0x630c51: the generic OK, with its button (lit with the mouse) and its texts of one or two lines.
TEST(GameDialogViewTest, TheGenericOkHasItsTexts)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        FilledDialogs tested(map);
        tested.world.Dialogs().current = Client::Ui::DisconnectDialog;
        tested.mouse = {0x11c, 0x76};

        ASSERT_TRUE(tested.Draw().HasValue());
        EXPECT_EQ(tested.view.layer, Client::Ui::DialogLayer::Notice);
        EXPECT_EQ(tested.Buttons(), (Words{"aceptar encima"}));
        EXPECT_FLOAT_EQ(tested.view.buttons.at(0).x, 284.0f);
        EXPECT_EQ(tested.Texts(), (Words{"sin conexion"}));
        EXPECT_EQ(tested.Shown().at(0).y, 0x4b);

        tested.world.Dialogs().current = 0x6f;
        tested.mouse = {0x162, 0x76};
        ASSERT_TRUE(tested.Draw().HasValue());
        EXPECT_EQ(tested.Buttons(), (Words{"aceptar normal"}));
        const std::vector<ShownText> texts = tested.Shown();
        ASSERT_EQ(texts.size(), 2u);
        EXPECT_EQ(texts[0].y, 0x45);
        EXPECT_EQ(texts[1].text, "segundo");
        EXPECT_EQ(texts[1].y, 0x51);
    }
}

// 0x632290, 0x6322c1, 0x631dc5, 0x631df7, 0x63222e, 0x63225f and 0x6322f2: the warehouse password's and the money
// notices are generic OKs, with their Text.bmd line centered at y = [EBP − 0x20] + 0xf (0x4b).
TEST(GameDialogViewTest, TheKeypadMoneyAndWarehouseNoticesAreGenericOks)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        for (const auto& [id, expected] :
             std::to_array<std::pair<std::int32_t, std::string_view>>({{0x87, "iguales"},
                                                                       {0x88, "distinta"},
                                                                       {0x74, "sin zen"},
                                                                       {0x75, "tope del comercio"},
                                                                       {0x85, "contrasena incorrecta"},
                                                                       {0x86, "ya estaba trancado"},
                                                                       {0x89, "uno"}}))
        {
            SCOPED_TRACE(id);
            FilledDialogs tested(map);
            tested.world.Dialogs().current = id;

            ASSERT_TRUE(tested.Draw().HasValue());
            EXPECT_EQ(tested.view.kind, "aceptar");
            EXPECT_EQ(tested.Buttons(), (Words{"aceptar normal"}));
            const std::vector<ShownText> texts = tested.Shown();
            ASSERT_EQ(texts.size(), 1u);
            EXPECT_EQ(texts[0].text, expected);
            EXPECT_EQ(texts[0].x, CenteredX(expected));
            EXPECT_EQ(texts[0].y, 0x4b);
        }
    }
}

// 0x632441: the 0x90 (the 99 with 1, 0x4e4a40) is a generic OK like the 0x8f, but its line does not come from
// Text.bmd: it is the .data string 0x6d6320, in Korean (EUC-KR), with its bytes as is.
TEST(GameDialogViewTest, TheServerMoveErrorShowsTheStringOfTheData)
{
    FilledDialogs tested(Lorencia);
    tested.world.Dialogs().current = 0x90;

    ASSERT_TRUE(tested.Draw().HasValue());
    EXPECT_EQ(tested.Buttons(), (Words{"aceptar normal"}));
    const std::vector<ShownText> texts = tested.Shown();
    ASSERT_EQ(texts.size(), 1u);
    EXPECT_EQ(texts[0].text, "\xbc\xad\xb9\xf6 \xc0\xcc\xc0\xfc\xbd\xc3 \xbf\xc0\xb7\xf9 \xb9\xdf\xbb\xfd : "
                             "\xb9\xae\xc0\xc7 \xb9\xd9\xb6\xf7");
    EXPECT_EQ(texts[0].text.size(), 33u);
    EXPECT_EQ(texts[0].y, 0x4b);
}

// The guild creation notices (CL9 milestone 8): the generic OK and their texts, the 0x72 on two lines (392 and 393 at
// 75 − 6 and 75 + 6) and the 0x79, 0x7a and 0x7e on one (390, 391 and 426 at 75).
TEST(GameDialogViewTest, TheGuildCreationNoticesAreLikeTheGenericOk)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        FilledDialogs tested(map);
        for (const auto& [id, rows] : std::to_array<std::pair<std::int32_t, Words>>({{0x72, {"nombre", "no permitido"}},
                                                                                     {0x79, {"nombre corto"}},
                                                                                     {0x7a, {"simbolo invalido"}},
                                                                                     {0x7e, {"marca vacia"}}}))
        {
            SCOPED_TRACE(id);
            tested.world.Dialogs().current = id;
            tested.mouse = {0x11c, 0x76};
            const auto drawn = tested.Draw();
            ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
            EXPECT_EQ(tested.Buttons(), (Words{"aceptar encima"}));
            EXPECT_FLOAT_EQ(tested.view.buttons.at(0).x, 284.0f);
            EXPECT_EQ(tested.Texts(), rows);
            const std::vector<ShownText> texts = tested.Shown();
            if (rows.size() == 1)
                EXPECT_EQ(texts.at(0).y, 75);
            else
            {
                EXPECT_EQ(texts.at(0).y, 75 - 6);
                EXPECT_EQ(texts.at(1).y, 75 + 6);
            }
        }
    }
}

// 0x77 (CL9 milestone 7, phase 2): the yes and the no (0x6309d4), and in the DC's font "de %s" with the name of the
// first one alive of the 400 with the key of 0x78aba4c (0x5110d0, with MOVSX) at 75 − 6 and the question at 75 + 6.
// With nobody holding the key, the 400 (no name).
TEST(GameDialogViewTest, ThePartyInvitationNamesWhoInvites)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->world.Dialogs().current = 0x77;
        Client::Kernel::ActorState& dead = tested->world.Actors()[3];
        dead.key = 0x8456;
        Name(dead.name, "Zorzal");
        Client::Kernel::ActorState& inviter = tested->world.Actors()[7];
        inviter.alive = true;
        inviter.key = 0x8456;
        Name(inviter.name, "Brezal");
        tested->world.Party().requestKey = static_cast<std::int16_t>(0x8456);
        tested->mouse = {0x12f, 0x76};

        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar encima", "cancelar normal"}));
        tested->ExpectButtonAt(0, 234.0f, 98.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons.at(1).x, 334.0f);
        EXPECT_EQ(tested->Texts(), (Words{"de Brezal", "entrar a la party?"}));
        std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts.at(0).x, CenteredX("de Brezal"));
        EXPECT_EQ(texts.at(0).y, 75 - 6);
        EXPECT_EQ(texts.at(0).font, "normal");
        EXPECT_EQ(texts.at(1).y, 75 + 6);
        EXPECT_EQ(texts.at(1).color, PackedColor{0xffffffffu});
        EXPECT_EQ(tested->sprites.Blend(), BlendMode::Alpha);

        // The unsigned key of the 40 (0x8456) is nobody's: the 400, no name.
        tested->world.Party().requestKey = 0x8456;
        tested->mouse = {0x130, 0x76};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Buttons().at(0), "aceptar normal");
        EXPECT_EQ(tested->Texts(), (Words{"de ", "entrar a la party?"}));
        EXPECT_EQ(tested->random.State(), Client::Crt::CrtRandom{}.State());
    }
}

// 0x78: "de %s" with the other one of the trade (0x78aba1c) in the big bold at 75 − 11 and the question in the normal
// at 75 + 11; the no with the mouse in [0x14e, 0x194) × [0x62, 0x77).
TEST(GameDialogViewTest, TheTradeRequestNamesTheOther)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->world.Dialogs().current = 0x78;
        Name(tested->world.Trade().otherName, "Brezal");
        tested->mouse = {0x193, 0x62};

        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar normal", "cancelar encima"}));
        const std::vector<ShownText> texts = tested->Shown();
        ASSERT_EQ(texts.size(), 2u);
        EXPECT_EQ(texts[0].text, "de Brezal");
        EXPECT_EQ(texts[0].y, 75 - 11);
        EXPECT_EQ(texts[0].font, "bigbold");
        EXPECT_EQ(texts[1].text, "comerciar?");
        EXPECT_EQ(texts[1].x, CenteredX("comerciar?"));
        EXPECT_EQ(texts[1].y, 75 + 11);
        EXPECT_EQ(texts[1].font, "normal");
        EXPECT_EQ(tested->world.Hud().dcFont, Client::Render::Text::FontKind::Normal);
    }
}

// 0x7f (CL9 milestone 8): the yes and the no like the 0x77, and in the DC's font (0x63212a) "guerra de %s" with the
// rival of 0x5767804 (up to its zero) at 75 − 6 and the 431 at 75 + 6; with the war type (0x576796d), the 432. No
// rand().
TEST(GameDialogViewTest, TheWarRequestNamesTheRivalAndAsksByWarType)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        Client::Session::RuntimeStates& runtime = tested->world.States();
        tested->world.Dialogs().current = 0x7f;
        runtime.guild.rival = {'T', 'e', 'r', 'o', 's', '\0', 'x', 'x', '\0'};
        tested->mouse = {0xea, 0x62};

        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar encima", "cancelar normal"}));
        tested->ExpectButtonAt(0, 234.0f, 98.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons.at(1).x, 334.0f);
        EXPECT_EQ(tested->Texts(), (Words{"guerra de Teros", "aceptas?"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts.at(0).x, CenteredX("guerra de Teros"));
        EXPECT_EQ(texts.at(0).y, 75 - 6);
        EXPECT_EQ(texts.at(0).font, "normal");
        EXPECT_EQ(texts.at(1).x, CenteredX("aceptas?"));
        EXPECT_EQ(texts.at(1).y, 75 + 6);
        EXPECT_EQ(tested->sprites.Blend(), BlendMode::Alpha);

        runtime.guild.warType = 1;
        tested->mouse = {0x14e, 0x62};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar normal", "cancelar encima"}));
        EXPECT_EQ(tested->Texts(), (Words{"guerra de Teros", "aceptas la batalla?"}));
        EXPECT_EQ(tested->random.State(), Client::Crt::CrtRandom{}.State());
    }
}

// 0x630818 and 0x630af0..0x630cb8 (the 0x7d, CL9 milestone 8): the number EDIT ([0x5763508]) visible with +0x4c at 9,
// the background at 0, limit 7, 0x46 × 0xe at (0xf3, 0x62) and with the focus (0x4682a0: 0x5762ec0 with its id); the
// yes at 323 (lit with the mouse in [0x143, 0x16b) × [0x62, 0x77)) and the no at 373 ([0x175, 0x19d)), of 40 × 21. In
// the tail (0x631f36), the 427 and the 428 centered at 75 − 6 and 75 + 6, in red, which stays. No rand().
TEST(GameDialogViewTest, TheLeaveNumberHasItsEditAndTheNarrowButtons)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->world.Dialogs().current = 0x7d;
        tested->world.GameUi().focusedList = -3;
        Client::Ui::ChatInputState& input = tested->world.ChatInput();
        input.numberField.text.Type("12");
        tested->mouse = {0x16a, 0x76};

        ASSERT_TRUE(tested->Draw().HasValue());
        const Client::Ui::OldEdit& field = input.numberField;
        EXPECT_EQ(field.base.state, 0);
        EXPECT_EQ(field.filter, 9);
        EXPECT_EQ(field.backgroundColor, PackedColor{});
        EXPECT_EQ(field.base.x, 0xf3);
        EXPECT_EQ(field.base.y, 0x62);
        EXPECT_EQ(field.base.width, 0x46);
        EXPECT_EQ(field.base.height, 0xe);
        EXPECT_EQ(input.focus, Client::Ui::ChatFocus::NumberField);
        EXPECT_EQ(tested->world.GameUi().focusedList, Client::Ui::NumberFieldId);
        EXPECT_EQ(field.draws, 1);

        ASSERT_TRUE(tested->view.fieldShown);
        EXPECT_FLOAT_EQ(tested->view.fieldX, 243.0f);
        EXPECT_FLOAT_EQ(tested->view.fieldY, 98.0f);
        EXPECT_TRUE(tested->view.field.masked);
        EXPECT_EQ(tested->view.field.text, "**");
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar encima", "cancelar normal"}));
        tested->ExpectButtonAt(0, 323.0f, 98.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons.at(1).x, 373.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons.at(0).width, 40.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons.at(0).height, 21.0f);

        EXPECT_EQ(tested->Texts(), (Words{"nro", "seguro?"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts.at(0).x, CenteredX("nro"));
        EXPECT_EQ(texts.at(0).y, 75 - 6);
        EXPECT_EQ(texts.at(0).color, PackedColor{0xff0000ffu});
        EXPECT_EQ(texts.at(1).x, CenteredX("seguro?"));
        EXPECT_EQ(texts.at(1).y, 75 + 6);
        EXPECT_EQ(tested->world.Hud().textColors.text, PackedColor{0xff0000ffu});
        EXPECT_EQ(tested->sprites.Blend(), BlendMode::Alpha);

        // Limit 7 (EM_LIMITTEXT) stops what is typed from now on. Each WM_CHAR goes through the subclass (0x467b10),
        // which sets +0x80 to 0 (0x467b9d) before giving it to the EDIT.
        Client::Ui::TypeInTheChat(input, "345678");
        EXPECT_EQ(input.numberField.text.Value(), "1234567");
        EXPECT_EQ(input.numberField.draws, 0);

        // Outside the yes (x 0x16b) and on the no.
        tested->mouse = {0x16b, 0x62};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(input.numberField.draws, 1);
        EXPECT_EQ(tested->Buttons().at(0), "aceptar normal");
        tested->mouse = {0x175, 0x62};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(input.numberField.draws, 2);
        EXPECT_EQ(tested->Buttons().at(1), "cancelar encima");
        EXPECT_EQ(tested->random.State(), Client::Crt::CrtRandom{}.State());
    }
}

// 0x467f30 (EM_LIMITTEXT through SendMessageA) on each frame of the 0x7d and the 0x73 goes through the subclass
// 0x467b10: with an arrow held down, +0x80 at 0 before 0x468320 looks at the caret, which shows from the first frame
// (with 13, off).
TEST(GameDialogViewTest, AHeldArrowLightsTheDialogCaretAtOnce)
{
    for (const std::int32_t dialog : {0x7d, 0x73})
    {
        SCOPED_TRACE(dialog);
        auto tested = std::make_unique<FilledDialogs>(Lorencia);
        tested->world.Dialogs().current = dialog;
        Client::Ui::ChatInputState& input = tested->world.ChatInput();
        Client::Ui::OldEdit& edit = dialog == 0x7d ? input.numberField : input.dialogEdit;
        // The caret at the start: at the end of the text it would be outside the bitmap.
        edit.text.Type("12");
        edit.text.SetCursor(0);
        edit.draws = 13;
        tested->arrowHeld = true;

        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(edit.draws, 1);
        EXPECT_EQ(tested->view.field.caretColumn, 0);

        edit.draws = 13;
        tested->arrowHeld = false;
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(edit.draws, 14);
        EXPECT_EQ(tested->view.field.caretColumn, -1);
    }
}

// 0x6304e1 → 0x471ae0 (CL9 milestone 7): the confirm box 0x9c with two lines, (12 + 2) high in 640: the frame at y
// 120 with a row of h + 40, the yes at (255, h + 140) with the mouse on the bottom edge and the x of the right edge
// (lit), the no without it, and the lines centered from 0x87 every 14.
TEST(GameDialogViewTest, TheConfirmBoxHasItsTwoButtonsAndItsRows)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        Client::Session::RuntimeStates& runtime = tested->world.States();
        tested->world.Dialogs().current = 0x9c;
        runtime.social.confirmBox = {.id = 1000, .type = 2, .lines = {"abrir la tienda con", "estos precios"}};
        constexpr int Height = 2 * (12 + 2);
        tested->mouse = {0x133, Height + 156};

        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->view.kind, "confirmar");
        EXPECT_EQ(tested->FrameShown(), (Frame{120, 0, Height + 40}));
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar encima", "cancelar normal"}));
        tested->ExpectButtonAt(0, 255.0f, static_cast<float>(Height + 140));
        tested->ExpectButtonAt(1, 330.0f, static_cast<float>(Height + 140));

        ASSERT_EQ(tested->Texts(), (Words{"abrir la tienda con", "estos precios"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts[0].x, CenteredX("abrir la tienda con"));
        EXPECT_EQ(texts[0].y, 0x87);
        EXPECT_EQ(texts[1].y, 0x87 + 14);
        EXPECT_EQ(texts[1].font, "normal");
        EXPECT_EQ(texts[1].color, PackedColor{0xffffffffu});
        EXPECT_EQ(tested->sprites.Blend(), BlendMode::Alpha);
        EXPECT_EQ(tested->world.Dialogs().current, 0x9c);
    }
}

// The mouse edges: the no with the x of 0x17e and the y of h + 140; one pixel lower, none.
TEST(GameDialogViewTest, TheConfirmBoxLightsTheButtonUnderTheMouse)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        Client::Session::RuntimeStates& runtime = tested->world.States();
        tested->world.Dialogs().current = 0x9c;
        runtime.social.confirmBox = {.id = 1000, .type = 2, .lines = {"una"}};
        constexpr int Height = 12 + 2;
        tested->mouse = {0x17e, Height + 140};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar normal", "cancelar encima"}));

        tested->mouse = {0x17e, Height + 157};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar normal", "cancelar normal"}));
    }
}

// With one button, the yes at (295, h + 140), with the mouse from 0x127 to 0x15b; with another type, none.
TEST(GameDialogViewTest, TheConfirmBoxWithOneButtonOrNone)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        Client::Session::RuntimeStates& runtime = tested->world.States();
        tested->world.Dialogs().current = 0x9c;
        runtime.social.confirmBox = {.id = 7, .type = 1, .lines = {"una"}};
        constexpr int Height = 12 + 2;
        tested->mouse = {0x127, Height + 150};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar encima"}));
        tested->ExpectButtonAt(0, 295.0f, static_cast<float>(Height + 140));

        tested->mouse = {0x126, Height + 150};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar normal"}));

        runtime.social.confirmBox = {.id = 7, .type = 0, .lines = {}};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_TRUE(tested->view.buttons.empty());
        EXPECT_EQ(tested->FrameShown(), (Frame{120, 0, 40}));
        EXPECT_TRUE(tested->Texts().empty());
    }
}

// 0x73 (0x630818..0x6308c6): no button, and the EDIT of [0x5763504] rebuilt in the frame (visible, +0x4c at 9, limit
// 8, 0x46 × 0xe at (0x11b, 0x5f)) with the focus. Then, in the tail (0x631c91), the text by 0x78abacc: 420 with 0, 421
// with 1 and 422 with another, at y = 0x4b.
TEST(GameDialogViewTest, TheMoneyDialogHasItsEditAndItsText)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        for (const auto& [mark, expected] : {std::pair<std::int32_t, std::string>{0, "zen al almacen"},
                                             std::pair<std::int32_t, std::string>{1, "zen del almacen"},
                                             std::pair<std::int32_t, std::string>{-1, "zen al comercio"}})
        {
            SCOPED_TRACE(mark);
            auto tested = std::make_unique<FilledDialogs>(map);
            tested->world.Dialogs().current = 0x73;
            tested->world.Trade().field78abacc = mark;
            Client::Ui::OldEdit& edit = tested->world.ChatInput().dialogEdit;
            edit.text.SetText("150");
            edit.base.state = Client::Ui::HiddenWindow;
            tested->world.ChatInput().focus = Client::Ui::ChatFocus::Game;
            tested->mouse = {0x11c, 0x76};

            ASSERT_TRUE(tested->Draw().HasValue());
            EXPECT_EQ(edit.base.state, Client::Ui::ShownWindow);
            EXPECT_EQ(edit.filter, 9);
            EXPECT_EQ(edit.base.x, 0x11b);
            EXPECT_EQ(edit.base.y, 0x5f);
            EXPECT_EQ(edit.base.width, 0x46);
            EXPECT_EQ(edit.base.height, 0xe);
            EXPECT_EQ(edit.draws, 1);
            EXPECT_EQ(tested->world.ChatInput().focus, Client::Ui::ChatFocus::Dialog);
            EXPECT_EQ(tested->world.GameUi().focusedList, Client::Ui::DialogFieldId);

            EXPECT_EQ(tested->view.kind, "dinero");
            EXPECT_TRUE(tested->view.buttons.empty());
            ASSERT_TRUE(tested->view.fieldShown);
            EXPECT_FLOAT_EQ(tested->view.fieldX, static_cast<float>(0x11b));
            EXPECT_FLOAT_EQ(tested->view.fieldY, static_cast<float>(0x5f));
            EXPECT_EQ(tested->view.field.text, "150");
            ASSERT_EQ(tested->Texts(), (Words{expected}));
            EXPECT_EQ(tested->Shown()[0].x, CenteredX(expected));
            EXPECT_EQ(tested->Shown()[0].y, 0x4b);
            EXPECT_EQ(tested->sprites.Blend(), BlendMode::Alpha);

            // The typing limit is 8 (the vtable + 0x3c).
            edit.text.SetText({});
            Client::Ui::TypeInTheEdit(edit, "1234567890");
            EXPECT_EQ(edit.text.Value(), "12345678");
        }
    }
}

// 0x91 (0x6304f2..0x630813): the frame from y = 100 with 2 rows, the EDIT that 0x5eba70 built with the focus, the OK
// (lit with the mouse on the bottom right edge, (0x133, 0xb0)) at (255, 160) and the cancel at (330, 160). The text
// (0x631d2f): 1128 with the title and 1129 with the price, at y = 0x73; with another mode, none.
TEST(GameDialogViewTest, TheShopDialogHasItsBoxItsEditAndItsButtons)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        for (const auto& [mode, expected] :
             {std::pair<std::int32_t, std::string>{1, "titulo de la tienda"},
              std::pair<std::int32_t, std::string>{2, "precio del item"}, std::pair<std::int32_t, std::string>{0, ""}})
        {
            SCOPED_TRACE(mode);
            auto tested = std::make_unique<FilledDialogs>(map);
            tested->world.Dialogs().current = 0x91;
            tested->world.PersonalShop().dialogMode = mode;
            Client::Ui::OldEdit& edit = tested->world.ChatInput().dialogEdit;
            edit.base.state = Client::Ui::ShownWindow;
            edit.filter = 0xc;
            edit.backgroundColor = PackedColor{};
            edit.base.x = 0xfd;
            edit.base.y = 0x8a;
            edit.base.width = 0x85;
            edit.base.height = 0xa;
            edit.text.SetText("Puesto");
            tested->world.ChatInput().focus = Client::Ui::ChatFocus::Game;
            tested->mouse = {0x133, 0xb0};

            ASSERT_TRUE(tested->Draw().HasValue());
            EXPECT_EQ(tested->world.ChatInput().focus, Client::Ui::ChatFocus::Dialog);
            EXPECT_EQ(tested->world.GameUi().focusedList, Client::Ui::DialogFieldId);
            EXPECT_EQ(edit.base.x, 0xfd);
            EXPECT_EQ(edit.draws, 1);
            EXPECT_EQ(tested->view.kind, "tienda");
            EXPECT_EQ(tested->FrameShown(), (Frame{100, 2, 0}));
            ASSERT_TRUE(tested->view.fieldShown);
            EXPECT_FLOAT_EQ(tested->view.fieldX, static_cast<float>(0xfd));
            EXPECT_FLOAT_EQ(tested->view.fieldY, static_cast<float>(0x8a));
            EXPECT_EQ(tested->view.field.text, "Puesto");
            EXPECT_EQ(tested->Buttons(), (Words{"aceptar encima", "cancelar normal"}));
            tested->ExpectButtonAt(0, 255.0f, 160.0f);
            tested->ExpectButtonAt(1, 330.0f, 160.0f);

            if (expected.empty())
                EXPECT_TRUE(tested->Texts().empty());
            else
            {
                ASSERT_EQ(tested->Texts(), (Words{expected}));
                EXPECT_EQ(tested->Shown()[0].x, CenteredX(expected));
                EXPECT_EQ(tested->Shown()[0].y, 0x73);
            }
            EXPECT_EQ(tested->sprites.Blend(), BlendMode::Alpha);
        }
    }
}

// The mouse edges of the 0x91: the cancel is lit with (0x14a, 0xa0) and the OK is not; one pixel left of the cancel or
// above, none.
TEST(GameDialogViewTest, TheShopDialogLightsTheButtonUnderTheMouse)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        for (const auto& [mouse, ok, cancel] :
             {std::tuple<Client::Ui::Point, std::string, std::string>{{0x14a, 0xa0}, "normal", "encima"},
              std::tuple<Client::Ui::Point, std::string, std::string>{{0x149, 0xa0}, "normal", "normal"},
              std::tuple<Client::Ui::Point, std::string, std::string>{{0xff, 0x9f}, "normal", "normal"},
              std::tuple<Client::Ui::Point, std::string, std::string>{{0xff, 0xa0}, "encima", "normal"}})
        {
            auto tested = std::make_unique<FilledDialogs>(map);
            tested->world.Dialogs().current = 0x91;
            tested->world.ChatInput().dialogEdit.base.state = Client::Ui::ShownWindow;
            tested->mouse = mouse;
            ASSERT_TRUE(tested->Draw().HasValue());
            EXPECT_EQ(tested->Buttons(), (Words{"aceptar " + ok, "cancelar " + cancel})) << mouse.x << "," << mouse.y;
        }
    }
}

// The box's lines, one per 0x26 bytes of 0x7d36a98, and their count.
void SetRows(Client::Ui::DialogBoxState& box, std::initializer_list<std::string_view> rows)
{
    box.rows.fill('\0');
    std::size_t row = 0;
    for (const std::string_view text : rows)
        std::ranges::copy(text, box.rows.begin() + static_cast<std::ptrdiff_t>(row++ * Client::Ui::DialogRowBytes));
    box.lineCount = static_cast<std::int32_t>(rows.size());
}

// A yes/no dialog as 0x633300 and its step (0x6282dc) leave it: the yes with the mouse over it (2) and the no outside
// (3).
void OpenYesNo(Client::Session::RuntimeStates& runtime, std::int32_t id)
{
    runtime.dialogs.current = id;
    runtime.dialogBox.buttons[0] = {.state = 2, .x = 0x15, .y = 0x5a, .width = 0x46, .height = 0x15};
    runtime.dialogBox.buttons[1] = {.state = 3, .x = 0x78, .y = 0x5a, .width = 0x46, .height = 0x15};
}

// 0x632472..0x632636: the 0x8d draws its text from ((7 − 2 − 1) · 0x12) / 2 + 0x4c = 112 and the answers below, in
// yellow and the mouse's in red (no more than 0x6a from x = 0x13f); an empty answer is not drawn and does not lower the
// y. The frame has 4 rows of 0xfb (those of (3 · 0x12 + 0x31) / 40 = 2, with 4 as the minimum).
TEST(GameDialogViewTest, TheAnswersDialogHasItsTextAndItsAnswers)
{
    const auto tested = std::make_unique<FilledDialogs>(Lorencia);
    Client::Tables::DialogTable table(Client::Tables::DialogCount);
    std::ranges::copy(std::string_view("hola viajero"), table[3].text.begin());
    table[3].answerCount = 2;
    std::ranges::copy(std::string_view("seguir"), table[3].answers[0].begin());
    std::ranges::copy(std::string_view("chau"), table[3].answers[1].begin());
    ASSERT_TRUE(
        Client::Ui::OpenTheAnswersDialog(tested->world.DialogBox(), tested->world.Dialogs(), &table, &tested->texts, 3)
            .HasValue());
    tested->mouse = {0x13f - 0x6a, 150};

    ASSERT_TRUE(tested->Draw().HasValue());
    EXPECT_EQ(tested->FrameShown(), (Frame{60, 4, 0}));
    ASSERT_EQ(tested->Texts(), (Words{"hola viajero", "1) seguir", "2) chau"}));
    std::vector<ShownText> texts = tested->Shown();
    EXPECT_EQ(texts[0].y, 112);
    EXPECT_EQ(texts[1].y, 130);
    EXPECT_EQ(texts[2].y, 148);
    EXPECT_EQ(texts[2].x, CenteredX("2) chau"));
    EXPECT_EQ(tested->ColorKinds(), (Kinds{"normal", "amarillo", "respuesta-encima"}));

    // Outside x, none in red; the empty first one does not lower the y of the second.
    tested->mouse = {0x13f + 0x6b, 150};
    tested->world.DialogBox().answers[0] = '\0';
    ASSERT_TRUE(tested->Draw().HasValue());
    ASSERT_EQ(tested->Texts(), (Words{"hola viajero", "2) chau"}));
    EXPECT_EQ(tested->Shown()[1].y, 130);
    EXPECT_EQ(tested->ColorKinds(), (Kinds{"normal", "amarillo"}));
}

// 0x631150..0x631182 and 0x6324a3: with 7 lines and 3 answers, (10 · 0x12 + 0x31) / 40 = 5 rows, and the text does not
// start higher than 0x46 (it would be ((7 − 3 − 7) · 0x12) / 2 + 0x4c = 49).
TEST(GameDialogViewTest, TheAnswersDialogGrowsWithItsRows)
{
    const auto tested = std::make_unique<FilledDialogs>(Lorencia);
    tested->world.Dialogs().current = Client::Ui::AnswersDialog;
    tested->world.DialogBox().lineCount = 7;
    tested->world.DialogBox().answerCount = 3;
    std::ranges::copy(std::string_view("arriba"), tested->world.DialogBox().rows.begin());
    ASSERT_TRUE(tested->Draw().HasValue());
    EXPECT_EQ(tested->FrameShown(), (Frame{60, 5, 0}));
    ASSERT_EQ(tested->Texts(), (Words{"arriba"}));
    EXPECT_EQ(tested->Shown()[0].y, 0x46);

    // The 0x8a also goes down with the answers left (0x632472 is the same stretch), without the minimum.
    tested->world.Dialogs().current = Client::Ui::MessageBoxDialog;
    ASSERT_TRUE(tested->Draw().HasValue());
    ASSERT_EQ(tested->Texts(), (Words{"arriba"}));
    EXPECT_EQ(tested->Shown()[0].y, 49);
}

// 0x630cc4..0x630fbe: the yes/no dialogs' frame from y = 100 with 3 rows, and the buttons at (x + 213, y + 100) of
// 70 × 21 (without the boxes' − 1). No rand().
TEST(GameDialogViewTest, TheYesNoDialogsHaveTheirFrameAndButtons)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        for (const std::int32_t id : {0x94, 0x96, 0x98, 0x99, 0xa9})
        {
            SCOPED_TRACE(testing::Message() << "mapa " << map << ", diálogo " << id);
            const auto tested = std::make_unique<FilledDialogs>(map);
            OpenYesNo(tested->world.States(), id);
            const std::uint32_t before = tested->random.State();

            ASSERT_TRUE(tested->Draw().HasValue());
            EXPECT_EQ(tested->random.State(), before);
            EXPECT_EQ(tested->view.layer, Client::Ui::DialogLayer::Question);
            EXPECT_EQ(tested->FrameShown(), (Frame{100, 3, 0}));
            EXPECT_EQ(tested->Buttons(), (Words{"aceptar encima", "cancelar normal"}));
            tested->ExpectButtonAt(0, static_cast<float>(0x15 + 213), static_cast<float>(0x5a + 100));
            tested->ExpectButtonAt(1, static_cast<float>(0x78 + 213), static_cast<float>(0x5a + 100));
            EXPECT_FLOAT_EQ(tested->view.buttons.at(1).width, 70.0f);
            EXPECT_FLOAT_EQ(tested->view.buttons.at(1).height, 21.0f);
            EXPECT_TRUE(tested->Texts().empty());
        }
    }
}

// 0x630dfd..0x630e09: only the buttons with a state from 1 to 4.
TEST(GameDialogViewTest, TheYesNoButtonsGoFromOneToFour)
{
    const auto tested = std::make_unique<FilledDialogs>(Noria);
    Client::Session::RuntimeStates& runtime = tested->world.States();
    OpenYesNo(runtime, 0x98);
    tested->world.DialogBox().buttons[0].state = 5;
    tested->world.DialogBox().buttons[1].state = 4;
    ASSERT_TRUE(tested->Draw().HasValue());
    EXPECT_EQ(tested->Buttons(), (Words{"cancelar encima"}));

    tested->world.DialogBox().buttons[1].state = 0;
    ASSERT_TRUE(tested->Draw().HasValue());
    EXPECT_TRUE(tested->view.buttons.empty());
}

// 0x632637..0x632a2a: with nothing at 0x78abb14, the lines in the bold font and in (1, 0.7, 0), centered at x = 0x15e
// from y = 100 + 0x1e, every 0x12, and so they stay.
TEST(GameDialogViewTest, TheYesNoRowsAreBoldAndOrange)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        const auto tested = std::make_unique<FilledDialogs>(map);
        Client::Session::RuntimeStates& runtime = tested->world.States();
        OpenYesNo(runtime, 0x94);
        SetRows(tested->world.DialogBox(), {"una pregunta", "larga"});

        ASSERT_TRUE(tested->Draw().HasValue());
        ASSERT_EQ(tested->Texts(), (Words{"una pregunta", "larga"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts[0].x, CenteredAt(0x15e, "una pregunta"));
        EXPECT_EQ(texts[0].y, 130);
        EXPECT_EQ(texts[1].x, CenteredAt(0x15e, "larga"));
        EXPECT_EQ(texts[1].y, 148);
        for (const ShownText& shown : texts)
            EXPECT_EQ(shown.font, "bold");
        EXPECT_EQ(tested->ColorKinds(), (Kinds{"naranja", "naranja"}));
        EXPECT_EQ(tested->world.Hud().dcFont, Client::Render::Text::FontKind::Bold);
    }
}

// 0x632675..0x632902 and 0x632944..0x6329bf: what the cursor item waits for (0x78abb14) moves and paints the lines.
TEST(GameDialogViewTest, TheCursorChoiceMovesAndPaintsTheYesNoRows)
{
    struct Case
    {
        std::int32_t id = 0;
        std::int32_t choice = 0;
        int x = 0;
        int y = 0;
        Kinds colors;
        Words fonts;
    };
    const Words bold{"bold", "bold", "bold", "bold"};
    const Words oneBold{"bold", "normal", "normal", "normal"};
    const Kinds fourth{"naranja", "naranja", "naranja", "alerta"};
    const std::vector<Case> cases{
        // 1: the first in red.
        {0x98, 1, 0x15e, 130, {"rojo", "naranja", "naranja", "naranja"}, bold},
        // 3: at 0x140 from 100 + 0xf, and the fourth in (1, 0.1, 0.1).
        {0x94, 3, 0x140, 115, fourth, bold},
        // 4: at 0x140 from 100 + 0x2d.
        {0x99, 4, 0x140, 145, {"naranja", "naranja", "naranja", "naranja"}, bold},
        // 6: the first in red and the others in the normal font and in white.
        {0x98, 6, 0x15e, 130, {"rojo", "normal", "normal", "normal"}, oneBold},
        // The 0x96 does not move, but the colors follow 0x78abb14: with 2, (0.9, 0.9, 1) without the mix title.
        {0x96, 2, 0x15e, 130, {"celeste", "celeste", "celeste", "celeste"}, bold},
        {0x96, 3, 0x15e, 130, fourth, bold},
    };
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        for (const Case& expected : cases)
        {
            SCOPED_TRACE(testing::Message()
                         << "mapa " << map << ", diálogo " << expected.id << ", elección " << expected.choice);
            const auto tested = std::make_unique<FilledDialogs>(map);
            Client::Session::RuntimeStates& runtime = tested->world.States();
            OpenYesNo(runtime, expected.id);
            tested->world.Trade().warningKind = expected.choice;
            SetRows(tested->world.DialogBox(), {"uno", "dos", "tres", "cuatro"});

            ASSERT_TRUE(tested->Draw().HasValue());
            const std::vector<ShownText> texts = tested->Shown();
            ASSERT_EQ(texts.size(), 4u);
            Words fonts;
            for (std::size_t row = 0; row < 4; ++row)
            {
                EXPECT_EQ(texts[row].x, CenteredAt(expected.x, texts[row].text));
                EXPECT_EQ(texts[row].y, expected.y + 0x12 * static_cast<int>(row));
                fonts.push_back(texts[row].font);
            }
            EXPECT_EQ(fonts, expected.fonts);
            EXPECT_EQ(tested->ColorKinds(), expected.colors);
        }
    }
}

// 0x632683..0x6328e3: with 0x78abb14 at 2, the 0x94, 0x98, 0x99, 0xa3 and 0xa8 carry the mix title first, in bold and
// in (1, 1, 0), centered at y = top + 0xf + 10; the lines go on at 0x140, 0x22 lower. The text comes from the type
// (0x7d2dc98) through sprintf.
TEST(GameDialogViewTest, TheMixTitleGoesBeforeTheRows)
{
    struct Case
    {
        std::int32_t kind = 0;
        std::int32_t cape = 0;
        std::string title;
    };
    const std::vector<Case> cases{
        {-3, 0, "caos"},         {4, 0, "cuatro"},        {0xb, 0, "once"},       {0xc, 0, "doce"},
        {0x16, 0, "nivel 12"},   {0x17, 0, "nivel 13"},   {0xf, 0, "quince"},     {0x10, 0, "dieciseis"},
        {0x11, 0, "diecisiete"}, {0x19, 0, "alas uno"},   {0x1a, 0, "alas dos"},  {0x1b, 0, "capa"},
        {0x1c, 3, "capa(lord)"}, {0x1c, 4, "capa(otra)"}, {0x18, 0, "dinorante"}, {5, 0, "doce"},
    };
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        for (const std::int32_t id : {0x94, 0x98, 0x99, 0xa3, 0xa8})
        {
            // In Devias and in Noria, one of the top ones and the bottom one.
            if (map != Lorencia && id != 0x98 && id != 0xa3)
                continue;
            for (const Case& expected : cases)
            {
                SCOPED_TRACE(testing::Message() << "mapa " << map << ", diálogo " << id << ", tipo " << expected.kind);
                const auto tested = std::make_unique<FilledDialogs>(map);
                tested->texts = Client::Tests::MakeTextTable({{229, "x"},
                                                              {601, "caos"},
                                                              {605, "cuatro"},
                                                              {612, "doce"},
                                                              {614, "once"},
                                                              {618, "doce"},
                                                              {664, "nivel %d"},
                                                              {1172, "dinorante"},
                                                              {1412, "si"},
                                                              {1413, "quince"},
                                                              {1414, "dieciseis"},
                                                              {1415, "diecisiete"},
                                                              {1903, "no"},
                                                              {1921, "alas uno"},
                                                              {1922, "alas dos"},
                                                              {1923, "capa"},
                                                              {1924, "lord"},
                                                              {1925, "otra"}});
                Client::Session::RuntimeStates& runtime = tested->world.States();
                OpenYesNo(runtime, id);
                tested->world.Trade().warningKind = 2;
                runtime.chaosMix.mixKind = expected.kind;
                runtime.chaosMix.mixCapeKind = expected.cape;
                SetRows(tested->world.DialogBox(), {"mezclar", "seguro"});
                const std::uint32_t before = tested->random.State();

                ASSERT_TRUE(tested->Draw().HasValue());
                EXPECT_EQ(tested->random.State(), before);
                // 0xa8's labels go first.
                const std::vector<ShownText> texts = tested->Shown();
                ASSERT_GE(texts.size(), 3u);
                const std::size_t first = texts.size() - 3;
                const int top = id == 0xa3 ? 0xd2 : 0x64;
                EXPECT_EQ(texts[first].text, expected.title);
                EXPECT_EQ(texts[first].x, CenteredX(expected.title));
                EXPECT_EQ(texts[first].y, top + 0xf + 10);
                EXPECT_EQ(texts[first].font, "bold");
                EXPECT_EQ(texts[first + 1].text, "mezclar");
                EXPECT_EQ(texts[first + 1].x, CenteredX("mezclar"));
                EXPECT_EQ(texts[first + 1].y, top + 0xf + 10 + 0x22);
                EXPECT_EQ(texts[first + 2].y, top + 0xf + 10 + 0x22 + 0x12);
                const Kinds colors = tested->ColorKinds();
                EXPECT_EQ(Kinds(colors.end() - 3, colors.end()), (Kinds{"amarillo", "celeste", "celeste"}));
            }
        }
    }
}

// 0x6327eb: the 0x1c with another layer leaves the stack buffer unwritten; 0x632855: a title of 100 bytes or more
// overwrites the stack. Both stop the fill, and nothing is shown.
TEST(GameDialogViewTest, TheMixTitleCutsWhatTheOriginalCannotWrite)
{
    for (const auto& [kind, cape, address] : std::to_array<std::tuple<std::int32_t, std::int32_t, std::string>>(
             {{0x1c, 2, "0x6327eb"}, {0x1c, 5, "0x6327eb"}, {6, 0, "0x632855"}}))
    {
        const auto tested = std::make_unique<FilledDialogs>(Devias);
        tested->texts = Client::Tests::MakeTextTable({{613, std::string(100, 'a')}});
        Client::Session::RuntimeStates& runtime = tested->world.States();
        OpenYesNo(runtime, 0x98);
        tested->world.Trade().warningKind = 2;
        runtime.chaosMix.mixKind = kind;
        runtime.chaosMix.mixCapeKind = cape;
        SetRows(tested->world.DialogBox(), {"mezclar"});
        const auto drawn = tested->Draw();
        ASSERT_FALSE(drawn.HasValue());
        EXPECT_NE(drawn.Error().find(address), std::string::npos) << drawn.Error();
        EXPECT_EQ(tested->shows, 0);
    }
}

// 0x630cc9..0x630cd3 and 0x632658..0x632667: the 0xa3 (the jewel mix question) goes at y = 210 (3 rows, the buttons at
// y + 210) and its lines at x = 0x145 from 210 + 0x1e; with 0x78abb14 at 3, at 0x140 from 210 + 0xf.
TEST(GameDialogViewTest, TheJewelMixQuestionGoesLower)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        const auto tested = std::make_unique<FilledDialogs>(map);
        Client::Session::RuntimeStates& runtime = tested->world.States();
        OpenYesNo(runtime, 0xa3);
        SetRows(tested->world.DialogBox(), {"juntar", "diez"});

        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->FrameShown(), (Frame{210, 3, 0}));
        EXPECT_FLOAT_EQ(tested->view.buttons.at(0).y, static_cast<float>(0x5a + 210));
        ASSERT_EQ(tested->Texts(), (Words{"juntar", "diez"}));
        EXPECT_EQ(tested->Shown()[0].x, CenteredAt(0x145, "juntar"));
        EXPECT_EQ(tested->Shown()[0].y, 240);

        tested->world.Trade().warningKind = 3;
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->Shown().at(0).x, CenteredX("juntar"));
        EXPECT_EQ(tested->Shown().at(0).y, 225);
    }
}

// 0x630d20..0x630deb and 0x63263a..0x632653: the 0x9a has 4 rows, the yes in (1, 0.3, 0.3) without the item (0x78a59cc
// at 0xff), and its lines at x = 0x140 from 130 without looking at 0x78abb14.
TEST(GameDialogViewTest, TheChaosCastleQuestionShowsTheMissingItem)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        for (const std::uint32_t item : {0xffu, 0x28u})
        {
            SCOPED_TRACE(testing::Message() << "mapa " << map << ", ítem " << item);
            const auto tested = std::make_unique<FilledDialogs>(map);
            Client::Session::RuntimeStates& runtime = tested->world.States();
            OpenYesNo(runtime, 0x9a);
            runtime.items.dialogItem.scalar1Low = item;
            tested->world.Trade().warningKind = 3;
            SetRows(tested->world.DialogBox(), {"entrar", "al castillo"});

            ASSERT_TRUE(tested->Draw().HasValue());
            EXPECT_EQ(tested->FrameShown(), (Frame{100, 4, 0}));
            ASSERT_EQ(tested->view.buttons.size(), 2u);
            EXPECT_EQ(tested->view.buttons[0].noItem, item == 0xff);
            EXPECT_FALSE(tested->view.buttons[1].noItem);
            EXPECT_EQ(tested->Shown().at(0).x, CenteredX("entrar"));
            EXPECT_EQ(tested->Shown().at(0).y, 130);
        }
    }
}

// 0x630e0f..0x630f53 and 0x630fcb..0x6310d5: the three buttons of the 0xa8 in 0x646, with the 1412, the 1903 and the
// 229 in black and bold at x + 0xed − cx / 2 and y + 104; the text background stays at 0xff and the color comes back.
TEST(GameDialogViewTest, TheLuckQuestionHasItsThreeButtons)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        const auto tested = std::make_unique<FilledDialogs>(map);
        tested->texts = Client::Tests::MakeTextTable({{229, "cerrar"}, {1412, "suerte"}, {1903, "sin"}});
        tested->world.Dialogs().current = 0xa8;
        tested->world.DialogBox().buttons[0] = {.state = 2, .x = 0x16, .y = 0x5c, .width = 0x31, .height = 0x10};
        tested->world.DialogBox().buttons[1] = {.state = 3, .x = 0x52, .y = 0x5c, .width = 0x31, .height = 0x10};
        tested->world.DialogBox().thirdButton = {.state = 0, .x = 0x8e, .y = 0x5c, .width = 0x31, .height = 0x10};
        SetRows(tested->world.DialogBox(), {"el item"});
        const std::uint32_t before = tested->random.State();

        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->random.State(), before);
        ASSERT_EQ(tested->view.buttons.size(), 3u);
        for (const DialogButtonView& button : tested->view.buttons)
        {
            EXPECT_EQ(button.art, "suerte");
            EXPECT_FLOAT_EQ(button.y, static_cast<float>(0x5c + 100));
        }
        EXPECT_FLOAT_EQ(tested->view.buttons[0].x, static_cast<float>(0x16 + 213));
        EXPECT_FLOAT_EQ(tested->view.buttons[2].x, static_cast<float>(0x8e + 213));
        EXPECT_FLOAT_EQ(tested->view.buttons[2].width, 49.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons[2].height, 16.0f);
        ASSERT_EQ(tested->Texts(), (Words{"suerte", "sin", "cerrar", "el item"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts[0].x, CenteredAt(0x16 + 0xed, "suerte"));
        EXPECT_EQ(texts[0].y, 100 + 0x5c + 4);
        EXPECT_EQ(texts[2].x, CenteredAt(0x8e + 0xed, "cerrar"));
        for (std::size_t at = 0; at < 3; ++at)
        {
            EXPECT_EQ(texts[at].font, "bold");
            EXPECT_EQ(texts[at].color, PackedColor{0xff000000u});
            EXPECT_EQ(texts[at].background, PackedColor{0xffu});
        }
        EXPECT_EQ(texts[3].color, PackedColor{0xffffffffu});
        EXPECT_EQ(texts[3].background, PackedColor{0xffu});
        EXPECT_EQ(texts[3].x, CenteredAt(0x15e, "el item"));
    }
}

// 0x6304cf and the table 0x632bf0: the 0xaa uses the yes/no dialogs' frame and its lines go like the boxes' (0x632472),
// centered from ((7 − 0 − 2) · 0x12) / 2 + 0x4c = 121.
TEST(GameDialogViewTest, TheNoticeQuestionUsesTheBoxRows)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        const auto tested = std::make_unique<FilledDialogs>(map);
        Client::Session::RuntimeStates& runtime = tested->world.States();
        OpenYesNo(runtime, 0xaa);
        SetRows(tested->world.DialogBox(), {"una pregunta", "del servidor"});

        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->FrameShown(), (Frame{100, 3, 0}));
        ASSERT_EQ(tested->Texts(), (Words{"una pregunta", "del servidor"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts[0].x, CenteredX("una pregunta"));
        EXPECT_EQ(texts[0].y, 121);
        EXPECT_EQ(texts[1].y, 139);
        EXPECT_EQ(texts[0].font, "normal");
    }
}

// 0x632a45..0x632aeb: the lines of the 0xa9 in yellow and in the bold font, centered at 0x140 from y = 100 + 0xf +
// 0x1e, without looking at 0x78abb14; at the end, the normal font.
TEST(GameDialogViewTest, TheBlessRowsAreYellow)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        const auto tested = std::make_unique<FilledDialogs>(map);
        Client::Session::RuntimeStates& runtime = tested->world.States();
        OpenYesNo(runtime, 0xa9);
        tested->world.Trade().warningKind = 6;
        SetRows(tested->world.DialogBox(), {"bendecir", "este item"});

        ASSERT_TRUE(tested->Draw().HasValue());
        ASSERT_EQ(tested->Texts(), (Words{"bendecir", "este item"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts[0].x, CenteredX("bendecir"));
        EXPECT_EQ(texts[0].y, 145);
        EXPECT_EQ(texts[1].y, 163);
        EXPECT_EQ(texts[1].font, "bold");
        EXPECT_EQ(tested->ColorKinds(), (Kinds{"amarillo", "amarillo"}));
        EXPECT_EQ(tested->world.Hud().dcFont, Client::Render::Text::FontKind::Normal);
    }
}

// The dialogs with no drawing yet stop with their step's wave.
TEST(GameDialogViewTest, TheOtherDialogsAreCut)
{
    FilledDialogs tested(Lorencia);
    for (const auto& [id, address, wave] : std::to_array<std::tuple<std::int32_t, std::string, std::string>>({
             {0x76, "0x62db60", "CL9.4"},
             {0x15, "0x62db60", "CL9"},
         }))
    {
        tested.world.Dialogs().current = id;
        const auto drawn = tested.Draw();
        ASSERT_FALSE(drawn.HasValue());
        EXPECT_NE(drawn.Error().find(address), std::string::npos) << drawn.Error();
        EXPECT_NE(drawn.Error().find(wave), std::string::npos) << drawn.Error();
    }
}

// 0x62e65c..0x62e929 and 0x632323, in Lorencia, Devias and Noria: the chaos box's mode. The frame (5 rows from y =
// 120), the two buttons at (245, 190) and (245, 275), the mouse's in white and the other at 0.7, their titles in bold
// centered at y + 12, the explanations at x = 0xf8 and the title 734 at the end, at y = 135 with 0xff0080ff.
TEST(GameDialogViewTest, TheChaosMixModesHaveTheirButtonsAndNotes)
{
    for (const std::int32_t map : {Lorencia, 2, 3})
    {
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->texts = Client::Tests::MakeTextTable({{734, "elegir"},
                                                      {735, "normal"},
                                                      {736, "armas"},
                                                      {870, "hacha"},
                                                      {871, "arco"},
                                                      {872, "alas"},
                                                      {873, "caballo"},
                                                      {1923, "mas"}});
        tested->world.Dialogs().current = 0x8e;
        // On the bottom edge of the second: y = 275 + 35.
        tested->mouse = {395, 310};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->FrameShown(), (Frame{120, 5, 0}));
        EXPECT_EQ(tested->Tints(), (Words{"apagado", "normal"}));
        tested->ExpectButtonAt(0, 245.0f, 190.0f);
        tested->ExpectButtonAt(1, 245.0f, 275.0f);
        ASSERT_EQ(tested->Texts(),
                  (Words{"normal", "alas", "caballo", "mas", "armas", "hacha", "arco", "elegir"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts[0].x, CenteredX("normal"));
        EXPECT_EQ(texts[0].y, 202);
        EXPECT_EQ(texts[0].font, "bold");
        EXPECT_EQ(texts[0].color, PackedColor{0xfffff0c8u});
        EXPECT_EQ(texts[1].x, 0xf8);
        EXPECT_EQ(texts[1].y, 150);
        EXPECT_EQ(texts[1].font, "normal");
        EXPECT_EQ(texts[1].color, PackedColor{0xffffffffu});
        EXPECT_EQ(texts[4].y, 287);
        EXPECT_EQ(texts[5].y, 240);
        EXPECT_EQ(texts[6].y, 250);
        EXPECT_EQ(texts[7].x, CenteredX("elegir"));
        EXPECT_EQ(texts[7].y, 135);
        EXPECT_EQ(texts[7].color, PackedColor{0xff0080ffu});
        EXPECT_EQ(tested->world.Hud().dcFont, Client::Render::Text::FontKind::Bold);
    }
}

// Made-up jewel mix texts.
Client::Tables::TextTable JewelTexts()
{
    return Client::Tests::MakeTextTable({{188, "ok"},
                                         {228, "listo"},
                                         {471, "esperando"},
                                         {858, "fin"},
                                         {1002, "cancelar"},
                                         {1800, "deshacer"},
                                         {1801, "juntar"},
                                         {1802, "nota uno"},
                                         {1803, "nota dos"},
                                         {1804, "elegir joya"},
                                         {1805, "y paquete"},
                                         {1806, "bendicion"},
                                         {1807, "alma"},
                                         {1808, "%d por %d"},
                                         {1816, " salio"},
                                         {1821, "libres %d"},
                                         {1822, "paquetes"}});
}

// 0x62e92e..0x62ed05 and 0x632372, in Lorencia, Devias and Noria: the jewel mix menu (0xa1). The frame from y = 120
// with 6 rows; before the first button the 1802 and the 1803 at x = 0xf8; the two buttons of 150 × 35 at (245, 190)
// and (245, 255), the mouse's (on the edge) in white and the other at 0.7, with the 1801 and the 1800 in bold and
// 0xfffff0c8 at y + 12; the cancel at (279, 320) at 0.8, with the 1002 centered at 0x13f; and the title 1801 at the
// end.
TEST(GameDialogViewTest, TheJewelMenuHasItsTwoButtonsAndTheCancel)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->texts = JewelTexts();
        tested->world.Dialogs().current = 0xa1;
        tested->mouse = {395, 290};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->FrameShown(), (Frame{120, 6, 0}));
        EXPECT_EQ(tested->Tints(), (Words{"apagado", "normal", "claro"}));
        tested->ExpectButtonAt(0, 245.0f, 190.0f);
        tested->ExpectButtonAt(1, 245.0f, 255.0f);
        tested->ExpectButtonAt(2, 279.0f, 320.0f);
        ASSERT_EQ(tested->Texts(), (Words{"nota uno", "nota dos", "juntar", "deshacer", "cancelar", "juntar"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts[0].x, 0xf8);
        EXPECT_EQ(texts[0].y, 0x96);
        EXPECT_EQ(texts[0].font, "normal");
        EXPECT_EQ(texts[1].y, 0xa0);
        EXPECT_EQ(texts[2].x, CenteredX("juntar"));
        EXPECT_EQ(texts[2].y, 202);
        EXPECT_EQ(texts[2].font, "bold");
        EXPECT_EQ(texts[2].color, PackedColor{0xfffff0c8u});
        EXPECT_EQ(texts[3].y, 267);
        EXPECT_EQ(texts[4].x, CenteredAt(0x13f, "cancelar"));
        EXPECT_EQ(texts[4].y, 0x148);
        EXPECT_EQ(texts[4].font, "bold");
        EXPECT_EQ(texts[4].color, PackedColor{0xfffff0c8u});
        EXPECT_EQ(texts[5].y, 135);
        EXPECT_EQ(texts[5].color, PackedColor{0xff0080ffu});
        EXPECT_EQ(tested->sprites.Blend(), BlendMode::Alpha);
    }
}

// 0x62ed0a..0x62f36c, in the three maps: with the bless chosen (0x6c62e0 at 0) its button goes in (1, 1, 0.2) and in
// bold, and the soul with the mouse in white, also bold and with 0xfffff0c8 because nothing resets them (Q-C950); the
// three bundles in bold with "10 · i" and "500000 · i"; without a jewel, at 0.5 and in the normal one. The cancel at
// (279, 365).
TEST(GameDialogViewTest, TheJewelChoiceMarksTheChosenKindAndItsBundles)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->texts = JewelTexts();
        tested->world.Dialogs().current = 0xa2;
        tested->world.States().chaosMix.jewels.kind = 0;
        tested->mouse = {405, 210};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->FrameShown(), (Frame{120, 7, 0}));
        EXPECT_EQ(tested->Tints(),
                  (Words{"elegido", "normal", "apagado", "apagado", "apagado", "apagado"}));
        tested->ExpectButtonAt(0, 235.0f, 185.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons.at(1).x, 325.0f);
        tested->ExpectButtonAt(2, 235.0f, 225.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons.at(4).y, 315.0f);
        tested->ExpectButtonAt(5, 279.0f, 365.0f);
        ASSERT_EQ(tested->Texts(),
                  (Words{"elegir joya", "y paquete", "bendicion", "alma", "10 por 500000", "20 por 1000000",
                         "30 por 1500000", "cancelar", "juntar"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts[0].x, 0xee);
        EXPECT_EQ(texts[0].y, 0x9b);
        EXPECT_EQ(texts[2].x, CenteredAt(275, "bendicion"));
        EXPECT_EQ(texts[2].y, 193);
        EXPECT_EQ(texts[2].font, "bold");
        EXPECT_EQ(texts[3].x, CenteredAt(365, "alma"));
        EXPECT_EQ(texts[3].font, "bold");
        EXPECT_EQ(texts[3].color, PackedColor{0xfffff0c8u});
        EXPECT_EQ(texts[4].x, CenteredX("10 por 500000"));
        EXPECT_EQ(texts[4].y, 237);
        EXPECT_EQ(texts[4].font, "bold");
        EXPECT_EQ(texts[6].y, 327);
        EXPECT_EQ(texts[7].x, CenteredAt(0x13f, "cancelar"));
        EXPECT_EQ(texts[7].y, 0x175);

        auto unchosen = std::make_unique<FilledDialogs>(map);
        unchosen->texts = JewelTexts();
        unchosen->world.Dialogs().current = 0xa2;
        unchosen->mouse = {300, 240};
        ASSERT_TRUE(unchosen->Draw().HasValue());
        const Words tints = unchosen->Tints();
        ASSERT_EQ(tints.size(), 6u);
        EXPECT_EQ(Words(tints.begin(), tints.begin() + 3), (Words{"gris", "gris", "gris"}));
        EXPECT_EQ(unchosen->Shown().at(2).font, "normal");
        EXPECT_EQ(unchosen->Shown().at(4).font, "normal");
        EXPECT_EQ(unchosen->Shown().at(4).color, PackedColor{0xffffffffu});
    }
}

// 0x62f371..0x62fae6 and 0x6323c1, in the three maps: without a jewel, 3 rows, the two jewels at (235, 160) and (315,
// 160) with their text at y = 0xa8, the cancel at (279.5, 200) (in white with the mouse at x = 280, over the edge of
// 279.5) and the text in white before the title 1800.
TEST(GameDialogViewTest, TheJewelUnmixWithoutAKindHasTheCancel)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        for (const auto& [mouseX, cancel] :
             std::to_array<std::pair<int, std::string_view>>({{279, "apagado"}, {280, "normal"}}))
        {
            auto tested = std::make_unique<FilledDialogs>(map);
            tested->texts = JewelTexts();
            tested->world.Dialogs().current = 0xa4;
            tested->mouse = {mouseX, 200};
            ASSERT_TRUE(tested->Draw().HasValue());
            EXPECT_EQ(tested->FrameShown(), (Frame{120, 3, 0}));
            EXPECT_FALSE(tested->view.listShown);
            ASSERT_EQ(tested->view.buttons.size(), 3u);
            tested->ExpectButtonAt(0, 235.0f, 160.0f);
            EXPECT_EQ(tested->Tints().at(0), "gris");
            EXPECT_FLOAT_EQ(tested->view.buttons[1].x, 315.0f);
            tested->ExpectButtonAt(2, 279.5f, 200.0f);
            EXPECT_EQ(tested->Tints().at(2), cancel);
            ASSERT_EQ(tested->Texts(), (Words{"bendicion", "alma", "cancelar", "deshacer"}));
            const std::vector<ShownText> texts = tested->Shown();
            EXPECT_EQ(texts[0].x, CenteredAt(275, "bendicion"));
            EXPECT_EQ(texts[0].y, 0xa8);
            EXPECT_EQ(texts[1].x, CenteredAt(355, "alma"));
            EXPECT_EQ(texts[2].x, CenteredAt(0x13f, "cancelar"));
            EXPECT_EQ(texts[2].y, 0xd0);
            EXPECT_EQ(texts[2].font, "bold");
            EXPECT_EQ(texts[3].y, 135);
        }
    }
}

// 0x62f68f..0x62f9c1, in the three maps: with the soul chosen, 7 rows, the 1821 with the empty cells (0x402de0) and the
// 1822 at x = 0xe4 with 0xc8c8c8c8; the list of 0x6e5660 at (0xe4, 0x6d + 0xf0) with its rows and the chosen one's
// veil; the OK (80 × 25 at (234.5, 359)) with the 188 in (1, 1, 0.2) and 0xfffff0c8, and the cancel in white with the
// mouse over it, both in bold at y = 367. Then the title 1800, in white.
TEST(GameDialogViewTest, TheJewelUnmixWithAKindHasTheListAndItsButtons)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->texts = JewelTexts();
        auto& runtime = tested->world.States();
        tested->world.Dialogs().current = 0xa4;
        runtime.chaosMix.jewels.kind = 1;
        for (const std::size_t cell : {3u, 9u, 63u})
            tested->world.Inventory().cells[cell].id = 0xffff;
        Client::ChaosMix::JewelBundleList& list = runtime.chaosMix.jewels.bundles;
        Client::ChaosMix::AddTheBundle(list, 8, 0);
        Client::ChaosMix::AddTheBundle(list, 5, 2);
        list.selection = 1;
        tested->mouse = {330, 380};
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(list.x, 0xe4);
        EXPECT_EQ(list.y, 0x15d);
        EXPECT_EQ(tested->FrameShown(), (Frame{120, 7, 0}));
        ASSERT_TRUE(tested->view.listShown);
        EXPECT_EQ(tested->view.list.left, 0xe4);
        ASSERT_EQ(tested->view.listRows.size(), 2u);
        EXPECT_FALSE(tested->view.listRows[0].kind.empty());
        EXPECT_TRUE(tested->view.listRows[1].kind.empty());
        EXPECT_FLOAT_EQ(Client::ChaosMix::BundleVeilOf(tested->view.list, tested->view.listRows[0].y).top,
                        256.0f - 3.0f);
        ASSERT_EQ(tested->view.buttons.size(), 4u);
        tested->ExpectButtonAt(2, 234.5f, 359.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons[3].x, 324.5f);
        EXPECT_EQ(tested->Tints().at(2), "normal");
        EXPECT_EQ(tested->Tints().at(3), "normal");
        ASSERT_EQ(tested->Texts(), (Words{"bendicion", "alma", "libres 3", "paquetes", "alma,  30", "alma,  10", "ok",
                                          "cancelar", "deshacer"}));
        const std::vector<ShownText> texts = tested->Shown();
        EXPECT_EQ(texts[4].x, 0xe4 + 6);
        EXPECT_EQ(texts[4].y, 256);
        EXPECT_EQ(texts[4].color, PackedColor{0xff000000u});
        EXPECT_EQ(texts[5].color, PackedColor{0xffc8dce6u});
        EXPECT_EQ(texts[6].x, CenteredAt(0x112, "ok"));
        EXPECT_EQ(texts[6].y, 367);
        EXPECT_EQ(texts[6].color, PackedColor{0xfffff0c8u});
        EXPECT_EQ(texts[6].font, "bold");
        EXPECT_EQ(texts[6].tint, "elegido");
        EXPECT_EQ(texts[7].x, CenteredAt(0x16c, "cancelar"));
        EXPECT_EQ(texts[7].y, 367);
        EXPECT_EQ(texts[7].font, "bold");
        EXPECT_EQ(texts[8].y, 135);
        EXPECT_EQ(texts[8].tint, "normal");
    }
}

// 0x62f78a..0x62f807 and 0x62f8ec, in the three maps: with no choice, the 188 at 0.5 with the text color that was there
// (the notes' 0xc8c8c8c8), and the cancel without the mouse at 0.7. With no rows, the list only has its frame.
TEST(GameDialogViewTest, TheJewelUnmixOkIsGreyWithoutAChoice)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->texts = JewelTexts();
        auto& runtime = tested->world.States();
        tested->world.Dialogs().current = 0xa4;
        runtime.chaosMix.jewels.kind = 0;
        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_TRUE(tested->view.listShown);
        EXPECT_TRUE(tested->view.listRows.empty());
        ASSERT_EQ(tested->view.buttons.size(), 4u);
        EXPECT_EQ(tested->view.buttons[2].state, "gris");
        EXPECT_EQ(tested->Tints().at(3), "apagado");
        const std::vector<ShownText> texts = tested->Shown();
        ASSERT_EQ(texts.size(), 7u);
        EXPECT_EQ(texts[4].text, "ok");
        EXPECT_EQ(texts[4].color, PackedColor{0xc8c8c8c8u});
        EXPECT_EQ(texts[4].tint, "gris");
        EXPECT_EQ(texts[6].text, "deshacer");
        EXPECT_EQ(texts[6].tint, "normal");
    }
}

// 0x62faeb..0x62fc1a and 0x62fc1f..0x62febe, in the three maps: the wait (0xa5) with the 471 centered at 0x13f, without
// title; the result (0xa6) with "%s%s %s" of the 1801 (0x6e5794 at 0) or of the 1800, the 1816 and the 858 in bold,
// the OK of 65 × 25 at (287, 170) and the 228 with 0xfffff0c8. Neither has a title in the tail.
TEST(GameDialogViewTest, TheJewelWaitAndResultHaveTheirTexts)
{
    for (const std::int32_t map : {Lorencia, Devias, Noria})
    {
        SCOPED_TRACE(map);
        auto waiting = std::make_unique<FilledDialogs>(map);
        waiting->texts = JewelTexts();
        waiting->world.Dialogs().current = 0xa5;
        ASSERT_TRUE(waiting->Draw().HasValue());
        EXPECT_EQ(waiting->FrameShown(), (Frame{120, 2, 0}));
        EXPECT_TRUE(waiting->view.buttons.empty());
        ASSERT_EQ(waiting->Texts(), (Words{"esperando"}));
        EXPECT_EQ(waiting->Shown()[0].x, CenteredAt(0x13f, "esperando"));
        EXPECT_EQ(waiting->Shown()[0].y, 0xa5);
        EXPECT_EQ(waiting->Shown()[0].font, "normal");

        for (const auto& [mode, title, tint] : std::to_array<std::tuple<std::int32_t, std::string, std::string_view>>(
                 {{0, "juntar", "normal"}, {1, "deshacer", "claro"}}))
        {
            auto result = std::make_unique<FilledDialogs>(map);
            result->texts = JewelTexts();
            result->world.Dialogs().current = 0xa6;
            result->world.States().chaosMix.jewels.mode = mode;
            result->mouse = mode == 0 ? Client::Ui::Point{352, 195} : Client::Ui::Point{353, 195};
            ASSERT_TRUE(result->Draw().HasValue());
            ASSERT_EQ(result->view.buttons.size(), 1u);
            result->ExpectButtonAt(0, 287.0f, 170.0f);
            EXPECT_EQ(result->Tints().at(0), tint);
            const std::string written = title + " salio fin";
            ASSERT_EQ(result->Texts(), (Words{written, "listo"}));
            const std::vector<ShownText> texts = result->Shown();
            EXPECT_EQ(texts[0].x, CenteredAt(0x13f, written));
            EXPECT_EQ(texts[0].y, 0x91);
            EXPECT_EQ(texts[0].font, "bold");
            EXPECT_EQ(texts[0].color, PackedColor{0xffffffffu});
            EXPECT_EQ(texts[1].y, 0xb2);
            EXPECT_EQ(texts[1].color, PackedColor{0xfffff0c8u});
            EXPECT_EQ(result->world.Hud().dcFont, Client::Render::Text::FontKind::Normal);
        }
    }
}

// 0x62fd43: what does not fit in the 256 bytes of the 0xa6 overwrites the stack and stops.
TEST(GameDialogViewTest, TheJewelResultCutsALongText)
{
    auto tested = std::make_unique<FilledDialogs>(Devias);
    tested->texts =
        Client::Tests::MakeTextTable({{228, "listo"}, {858, "fin"}, {1801, "juntar"}, {1816, std::string(250, 'x')}});
    tested->world.Dialogs().current = 0xa6;
    const auto drawn = tested->Draw();
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x62fd43"), std::string::npos) << drawn.Error();
}

// A line of 0x7d36a98, as 0x633300 copies it (strcpy).
void PutRow(Client::Ui::DialogBoxState& box, std::size_t row, std::string_view text)
{
    std::ranges::copy(text, box.rows.begin() + static_cast<std::ptrdiff_t>(row * Client::Ui::DialogRowBytes));
    box.rows[row * Client::Ui::DialogRowBytes + text.size()] = '\0';
}

// 0x94 with notice 3 (0x630cbd and 0x632637): the frame from y = 100 with 3 rows, the buttons of 0x7d368b8 at
// (x + 213, y + 100) with their state (the first with the mouse, lit); the four lines in bold, centered at 0x140 from
// y = 0x73 every 0x12, in (1, 0.7, 0) and the fourth in (1, 0.1, 0.1).
TEST(GameDialogViewTest, TheTradeWarningHasItsBoxAndItsRows)
{
    for (const std::int32_t map : {Lorencia, Devias})
    {
        SCOPED_TRACE(map);
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->world.Dialogs().current = 0x94;
        tested->world.Trade().warningKind = 3;
        Client::Ui::DialogBoxState& box = tested->world.DialogBox();
        box.buttons = {Client::Ui::DialogButton{2, 0x15, 0x5a, 0x46, 0x15},
                       Client::Ui::DialogButton{3, 0x78, 0x5a, 0x46, 0x15}};
        const Words rows{"el otro", "cambio", "sus items", "cuidado"};
        for (std::size_t row = 0; row < rows.size(); ++row)
            PutRow(box, row, rows[row]);
        box.lineCount = 4;

        ASSERT_TRUE(tested->Draw().HasValue());
        EXPECT_EQ(tested->FrameShown(), (Frame{100, 3, 0}));
        EXPECT_EQ(tested->Buttons(), (Words{"aceptar encima", "cancelar normal"}));
        tested->ExpectButtonAt(0, 213.0f + 0x15, 100.0f + 0x5a);
        EXPECT_FLOAT_EQ(tested->view.buttons.at(1).x, 213.0f + 0x78);

        ASSERT_EQ(tested->Texts(), rows);
        const std::vector<ShownText> texts = tested->Shown();
        for (std::size_t row = 0; row < rows.size(); ++row)
        {
            EXPECT_EQ(texts[row].x, CenteredX(rows[row]));
            EXPECT_EQ(texts[row].y, 0x73 + 0x12 * static_cast<int>(row));
            EXPECT_EQ(texts[row].font, "bold");
        }
        EXPECT_EQ(tested->ColorKinds(), (Kinds{"naranja", "naranja", "naranja", "alerta"}));
        EXPECT_EQ(tested->sprites.Blend(), BlendMode::Alpha);
    }
}

// With notice 5 (the purchase, 0x633300(1, 1100, 0x94)), the line goes centered at 0x15e from y = 100 + 0x1e; a button
// with no state (0) or with more than 4 is not there.
TEST(GameDialogViewTest, TheBuyWarningCentersItsRowFurtherRight)
{
    auto tested = std::make_unique<FilledDialogs>(Lorencia);
    tested->world.Dialogs().current = 0x94;
    tested->world.Trade().warningKind = 5;
    Client::Ui::DialogBoxState& box = tested->world.DialogBox();
    box.buttons = {Client::Ui::DialogButton{0, 0x15, 0x5a, 0x46, 0x15},
                   Client::Ui::DialogButton{5, 0x78, 0x5a, 0x46, 0x15}};
    PutRow(box, 0, "comprar?");
    box.lineCount = 1;
    ASSERT_TRUE(tested->Draw().HasValue());
    EXPECT_TRUE(tested->view.buttons.empty());
    ASSERT_EQ(tested->Texts(), (Words{"comprar?"}));
    EXPECT_EQ(tested->Shown()[0].x, CenteredAt(0x15e, "comprar?"));
    EXPECT_EQ(tested->Shown()[0].y, 100 + 0x1e);
}

// The 0x99 of the low price (0x630cc4, the same frame from y = 100) with notice 6 (0x5dc7e9): its lines centered at
// 0x15e from y = 100 + 0x1e, the first in (1, 0, 0) in bold and the other in white in the normal one.
TEST(GameDialogViewTest, TheLowPriceWarningIsLikeTheWarning)
{
    auto tested = std::make_unique<FilledDialogs>(Devias);
    tested->world.Dialogs().current = Client::Ui::MoneyTextDialog;
    tested->world.Trade().warningKind = 6;
    Client::Ui::DialogBoxState& box = tested->world.DialogBox();
    box.buttons = {Client::Ui::DialogButton{1, 0x15, 0x5a, 0x46, 0x15},
                   Client::Ui::DialogButton{3, 0x78, 0x5a, 0x46, 0x15}};
    const Words rows{"precio 1,000 zen", "vender?"};
    for (std::size_t row = 0; row < rows.size(); ++row)
        PutRow(box, row, rows[row]);
    box.lineCount = 2;
    ASSERT_TRUE(tested->Draw().HasValue());
    EXPECT_EQ(tested->FrameShown(), (Frame{100, 3, 0}));
    EXPECT_EQ(tested->Buttons(), (Words{"aceptar normal", "cancelar normal"}));
    EXPECT_FLOAT_EQ(tested->view.buttons.at(0).y, 100.0f + 0x5a);
    ASSERT_EQ(tested->Texts(), rows);
    const std::vector<ShownText> texts = tested->Shown();
    for (std::size_t row = 0; row < rows.size(); ++row)
    {
        EXPECT_EQ(texts[row].x, CenteredAt(0x15e, rows[row]));
        EXPECT_EQ(texts[row].y, 100 + 0x1e + 0x12 * static_cast<int>(row));
    }
    EXPECT_EQ(texts[0].font, "bold");
    EXPECT_EQ(texts[1].font, "normal");
    EXPECT_EQ(tested->ColorKinds(), (Kinds{"rojo", "normal"}));
}

TEST(GameDialogViewTest, TheWarehouseConfirmationHasItsNumberEditAndBothInstructions)
{
    for (const std::int32_t map : {Lorencia, Devias, 3})
    {
        auto tested = std::make_unique<FilledDialogs>(map);
        tested->world.Dialogs().current = 0x95;
        tested->world.ChatInput().numberField.text.Type("12");
        tested->texts = Client::Tests::MakeTextTable({{443, "clave"}, {444, "confirmo"}});
        const auto before = tested->random;
        const auto drawn = tested->Draw();
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(tested->view.field.text, "**");
        ASSERT_EQ(tested->Texts(), (Words{"clave", "confirmo"}));
        EXPECT_EQ(tested->Shown()[0].y, 69);
        EXPECT_EQ(tested->Shown()[1].y, 81);
        EXPECT_EQ(tested->Shown()[0].color, PackedColor{0xff0000ffu});
        EXPECT_EQ(tested->world.ChatInput().numberField.base.x, 243);
        EXPECT_EQ(tested->world.ChatInput().numberField.base.y, 98);
        EXPECT_EQ(tested->world.ChatInput().numberField.draws, 1);
        EXPECT_EQ(tested->world.GameUi().focusedList, Client::Ui::NumberFieldId);
        ASSERT_EQ(tested->view.buttons.size(), 2u);
        EXPECT_FLOAT_EQ(tested->view.buttons[0].x, 323.0f);
        EXPECT_FLOAT_EQ(tested->view.buttons[1].x, 373.0f);
        EXPECT_EQ(tested->random.State(), before.State());
    }
}
} // namespace

namespace
{
// The bytes of a view's text as after.txt writes a drawn one.
std::string HexOf(const std::string& utf8)
{
    std::string hex;
    for (const char byte : Client::Core::EncodeWindows1252Xp(utf8).value_or(std::string()))
        hex += std::format("{:02x}", static_cast<std::uint8_t>(byte));
    return hex;
}

// The texts of a recorded line's "texts=" part.
std::vector<std::string> RecordedTexts(const std::string& line)
{
    const std::size_t at = line.find(" | texts=");
    if (at == std::string::npos)
        return {};
    const std::size_t from = at + std::string_view(" | texts=").size();
    const std::string list = line.substr(from, line.find(" | ", from) - from);
    std::vector<std::string> texts;
    for (std::size_t start = 0; list != "-" && start <= list.size();)
    {
        const std::size_t comma = std::min(list.find(',', start), list.size());
        texts.push_back(list.substr(start, comma - start));
        start = comma + 1;
    }
    return texts;
}

std::vector<std::string> HexOfRows(const std::vector<const DialogRowView*>& rows)
{
    std::vector<std::string> texts;
    for (const DialogRowView* row : rows)
    {
        if (!row->text.empty())
            texts.push_back(HexOf(row->text));
    }
    return texts;
}

std::vector<std::string> HexOfTheMove(const Client::Hud::MoveWindowView& view)
{
    std::vector<std::string> all{view.title, view.nameColumn, view.levelColumn, view.zenColumn};
    for (const Client::Hud::MoveRow& row : view.rows)
        all.insert(all.end(), {row.name, row.level, row.zen});
    all.push_back(view.close);
    std::vector<std::string> texts;
    for (const std::string& text : all)
    {
        if (!text.empty())
            texts.push_back(HexOf(text));
    }
    return texts;
}

std::vector<std::string> HexOfThePanels(const DialogView& view)
{
    std::vector<std::string> texts;
    for (const DialogRowView& row : view.rows)
        texts.push_back(HexOf(row.text));
    for (const DialogButtonView& button : view.buttons)
    {
        if (!button.label.empty())
            texts.push_back(HexOf(button.label));
    }
    return texts;
}

// `expected` in `recorded`, in order; what is left over of `recorded` is the EDIT's, drawn in pieces of its text.
void ExpectTheTexts(const std::vector<std::string>& recorded, const std::vector<std::string>& expected,
                    const DialogView* field)
{
    if (field == nullptr || !field->fieldShown)
    {
        EXPECT_EQ(expected, recorded);
        return;
    }
    const std::string typed = HexOf(field->field.text);
    std::size_t next = 0;
    for (const std::string& text : recorded)
    {
        if (next < expected.size() && text == expected[next])
            ++next;
        else
            EXPECT_TRUE(text == "-" || typed.find(text) != std::string::npos) << text << " is not of " << typed;
    }
    EXPECT_EQ(next, expected.size()) << "a text of the view was not drawn";
}

// Lesson 16: the bytes of every text the ported drawing wrote (after.txt, in draw order) are the view's.
TEST_F(DialogViewsTest, TheViewsHoldTheRecordedTexts)
{
    const std::vector<std::string> after = RecordedAfterLines();
    std::size_t played = 0;
    for (const DialogState& state : Client::Tests::DialogStates())
    {
        if (state.piece == Client::Tests::DialogPiece::Item)
            continue;
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(state))
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            DialogScene scene(m_data);
            scene.sprites.Begin(screen);
            scene.Open(state);
            const std::string_view piece = state.piece == Client::Tests::DialogPiece::Dialogs ? "dialogs"
                                           : state.piece == Client::Tests::DialogPiece::Move  ? "move"
                                                                                              : "panel";
            const std::string line = RecordedAfterLine(
                after, std::format("{} {} {}x{} ", state.name, piece, screen.width, screen.height));
            ASSERT_FALSE(line.empty());
            Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
            if (state.piece == Client::Tests::DialogPiece::Move)
            {
                const Client::Ui::HudCanvasScope left(context, Client::Render::Canvas::Left);
                const auto move = Client::Hud::FillTheMoveWindow(context, scene.world.States().tables);
                ASSERT_TRUE(move.HasValue()) << move.Error();
                ExpectTheTexts(RecordedTexts(line),
                               move.Value().open ? HexOfTheMove(move.Value()) : std::vector<std::string>{}, nullptr);
            }
            else if (state.piece == Client::Tests::DialogPiece::PanelDialog)
            {
                const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
                const auto view = Client::Guild::FillThePanelDialog(context, scene.world.Panels().delegated.panelDialog,
                                                                    scene.world.States().guild);
                ASSERT_TRUE(view.HasValue()) << view.Error();
                ExpectTheTexts(RecordedTexts(line), HexOfThePanels(view.Value()), &view.Value());
            }
            else
            {
                const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
                const auto view = Fill(scene, context);
                if (!view.HasValue())
                {
                    EXPECT_NE(line.find("stopped: "), std::string::npos) << view.Error();
                    continue;
                }
                ExpectTheTexts(RecordedTexts(line), HexOfRows(RowsInOrder(view.Value())), &view.Value());
            }
            ++played;
        }
    }
    RecordProperty("played", static_cast<int>(played));
    EXPECT_GT(played, 400u);
}
} // namespace

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252BestFit.h"
#include "Crt/CrtRandom.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
#include "Npc/NpcWindowState.h"
#include "PetTrainer/PetTrainerDrawing.h"
#include "PetTrainer/TrainerViews.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Tables/TextIndex.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/HelpView.h"
#include "Ui/ItemMarks.h"
#include "Ui/UiCanvas.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/ShopScenes.h"
#include "support/TrainerScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The pet trainer's views (shop Task 14), over every state of its recording.
namespace
{
using Client::Kernel::TrainerLayout;
using Client::PetTrainer::TrainerBoxView;
using Client::PetTrainer::TrainerLabel;
using Client::PetTrainer::TrainerPrice;
using Client::PetTrainer::TrainerSmallView;
using Client::Render::Text::FontKind;
using Client::Render::Text::TextColors;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::ShopScene;

constexpr Client::Core::PixelSize Screen{1920, 1080};

// Keeps the views the fill hands over, and `placed` as the boxes it gives back.
struct Port
{
    std::vector<TrainerSmallView> small;
    std::vector<TrainerBoxView> box;
    std::optional<TrainerLayout> placed;

    void Wire(ShopScene& scene)
    {
        auto& ports = scene.world.States().npcWindows.trainerPorts;
        ports.showSmall = [this](const TrainerSmallView& view)
        {
            small.push_back(view);
            return placed;
        };
        ports.showBox = [this](const TrainerBoxView& view)
        {
            box.push_back(view);
            return placed;
        };
    }
};

// The texts of a view and their fonts and colors, as after.txt writes what a draw leaves in texts= and styles=.
struct Listed
{
    std::string texts;
    std::string styles;

    void Add(const std::string& utf8, FontKind font, const TextColors& colors)
    {
        if (utf8.empty())
            return;
        if (!texts.empty())
            texts += '|';
        for (const char byte : Client::Core::EncodeWindows1252Xp(utf8).value_or(std::string()))
            texts += std::format("{:02x}", static_cast<unsigned char>(byte));
        styles += std::format("{}:{:08x}:{:08x}|", static_cast<int>(font), Client::Render::BitsOf(colors.text),
                              Client::Render::BitsOf(colors.background));
    }
};

void AddTheButton(Listed& listed, const Client::PetTrainer::TrainerButtonView& button)
{
    using namespace Client::PetTrainer;
    const bool hovered = button.look == TrainerLabel::Hovered;
    listed.Add(button.label, hovered ? TrainerHoverFont : TrainerTextFont,
               button.look == TrainerLabel::NoPet ? TrainerNoPetColors : TrainerLabelColors);
    TextColors price = TrainerLabelColors;
    if (button.priceLook == TrainerPrice::NoPet)
        price = TrainerNoPetColors;
    else if (button.priceLook == TrainerPrice::Short)
        price = TrainerShortColors;
    listed.Add(button.price, button.bold ? TrainerHoverFont : TrainerTextFont, price);
}

[[nodiscard]] Listed ListOf(const TrainerSmallView& view)
{
    using namespace Client::PetTrainer;
    Listed listed;
    const TextColors& colors = view.recovery ? TrainerRecoveryTextColors : TrainerMenuTextColors;
    listed.Add(view.title, TrainerTitleFont, TrainerTitleColors);
    listed.Add(view.line, TrainerTextFont, colors);
    listed.Add(view.name, TrainerTextFont, colors);
    for (const TrainerButtonView& button : view.buttons)
        AddTheButton(listed, button);
    if (view.closeHelp.shown)
        listed.Add(view.closeHelp.text, TrainerHelpFont, AfterTheTrainerHelpColors);
    return listed;
}

[[nodiscard]] Listed ListOf(const TrainerBoxView& view)
{
    using namespace Client::PetTrainer;
    Listed listed;
    // The mix button, and its help, go before the title.
    if (view.mixHelp.shown)
        listed.Add(view.mixHelp.text, TrainerHelpFont, AfterTheTrainerHelpColors);
    listed.Add(view.title, TrainerBoxFont, TrainerBoxColors);
    listed.Add(view.tax, TrainerBoxFont, TrainerBoxColors);
    listed.Add(view.name, TrainerBoxFont, view.named ? TrainerMixColors : TrainerNoMixColors);
    for (const std::string* line : {&view.rate, &view.price, &view.jewel, &view.jewelSecond})
        listed.Add(*line, TrainerBoxFont, TrainerBoxColors);
    if (view.closeHelp.shown)
        listed.Add(view.closeHelp.text, TrainerHelpFont, AfterTheTrainerHelpColors);
    return listed;
}

[[nodiscard]] std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / "entrenador" / name;
}

// What the fill left, and the view's texts with their styles, against the recorded draw of the state at the same size.
void ExpectTheRecordedDraw(const PieceDrawing& with, const Listed& listed, const std::string& name)
{
    const std::string recorded = Client::Tests::RecordedAfterOf(DataOf("after.txt"), name, Screen);
    ASSERT_FALSE(recorded.empty()) << name;
    const auto left = [](const std::string& after)
    { return Client::Tests::WithoutTheTexts(after.substr(0, after.find(" styles="))); };
    EXPECT_EQ(left(with.after), left(recorded)) << name;
    EXPECT_EQ(listed.texts, Client::Tests::DrawnTextsOf(recorded)) << name;
    EXPECT_EQ(listed.styles, recorded.substr(recorded.find(" styles=") + 8)) << name;
}

class TrainerViewTest : public Client::Tests::GoldenDataTest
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

    [[nodiscard]] static PieceState StateNamed(std::string_view name)
    {
        for (PieceState& state : Client::Tests::TrainerStates())
        {
            if (state.name == name)
                return std::move(state);
        }
        ADD_FAILURE() << "no state " << name;
        return {};
    }

    // The views of the state `name`, with `change` made to the scene after it.
    [[nodiscard]] Port FillOf(std::string_view name, const std::function<void(ShopScene&)>& change = [](ShopScene&) {})
    {
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        PieceState state = StateNamed(name);
        state.setUp = [first = state.setUp, &change](ShopScene& over)
        {
            first(over);
            change(over);
        };
        static_cast<void>(Client::Tests::DrawThePiece(scene, state));
        return port;
    }

    // The error of the trainer's draw over `name` with `change`; with one, nothing is shown.
    [[nodiscard]] std::string ErrorOf(std::string_view name, const std::function<void(ShopScene&)>& change)
    {
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        StateNamed(name).setUp(scene);
        change(scene);
        Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
        const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
        const auto drawn = Client::PetTrainer::DrawTheTrainer(context, scene.world.States().items,
                                                              scene.world.States().castleSiege.taxes,
                                                              scene.world.States().npcWindows.trainerPorts);
        EXPECT_EQ(port.small.empty() && port.box.empty(), !drawn.HasValue());
        return drawn.HasValue() ? std::string() : drawn.Error();
    }

    Client::Tables::GameData m_data;
};

void ExpectTheCellsOfTheBox(const ShopScene& scene, const TrainerBoxView& view, const std::string& name)
{
    const auto& box = scene.world.NpcGrids().trainerBox;
    ASSERT_EQ(view.cells.size(), 32U) << name;
    Client::Ui::ItemMark inEffect{};
    for (std::size_t at = 0; at < view.cells.size(); ++at)
    {
        inEffect = Client::Ui::ItemMarkOfWarning(box.at(at).warning).value_or(inEffect);
        EXPECT_EQ(view.cells[at].filled, box.at(at).id != Client::Kernel::EmptyOwnItemId) << name << " " << at;
        EXPECT_EQ(view.cells[at].mark, inEffect) << name << " " << at;
    }
}

TEST_F(TrainerViewTest, EachStateFillsItsView)
{
    const auto handOffs = Client::Tests::ReadRecordedCases(DataOf("handoff.txt"));
    for (const PieceState& state : Client::Tests::TrainerStates())
    {
        SCOPED_TRACE(state.name);
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        const PieceDrawing with = Client::Tests::DrawThePiece(scene, state);
        EXPECT_TRUE(with.vertices.empty()) << "with a port the trainer draws nothing";
        const auto out = std::ranges::find_if(handOffs, [&state](const Client::Tests::RecordedCase& seam)
                                              { return seam.screen == Screen && seam.name == "out " + state.name; });
        ASSERT_NE(out, handOffs.end());
        EXPECT_EQ(with.out, out->handOff);
        const std::int32_t mode = scene.world.Panels().delegated.trainer;
        ASSERT_EQ(port.small.size(), mode == 1 || mode == 2 ? 1U : 0U);
        ASSERT_EQ(port.box.size(), mode == 3 ? 1U : 0U);
        if (!port.small.empty())
        {
            EXPECT_EQ(port.small.front().recovery, mode == 2);
            ExpectTheRecordedDraw(with, ListOf(port.small.front()), state.name);
        }
        if (!port.box.empty())
        {
            EXPECT_EQ(port.box.front().mixPressed, state.name == "entrenador-caja-boton-apretado");
            ExpectTheCellsOfTheBox(scene, port.box.front(), state.name);
            ExpectTheRecordedDraw(with, ListOf(port.box.front()), state.name);
        }
    }
}

// Each quote closes the own record once, and again with a price other than 0; each price's colors, once more.
TEST_F(TrainerViewTest, TheRecoverySpendsTheSameRandoms)
{
    constexpr std::array<std::pair<std::string_view, int>, 4> Closes{{{"entrenador-sin-mascotas", 4},
                                                                      {"entrenador-caballo-entero", 4},
                                                                      {"entrenador-caballo-precio", 5},
                                                                      {"entrenador-las-dos", 6}}};
    for (const auto& [name, closes] : Closes)
    {
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        Client::Crt::CrtRandom expected = scene.random;
        expected.Discard(static_cast<std::uint32_t>(closes) * Client::Models::OwnRecordCloseRandoms);
        static_cast<void>(Client::Tests::DrawThePiece(scene, StateNamed(name)));
        EXPECT_EQ(scene.random.State(), expected.State()) << name;
        EXPECT_EQ(scene.world.OwnRecordDepth(), 0) << name;
    }
}

TEST_F(TrainerViewTest, ARowWithoutItsPetIsNeverBold)
{
    for (const auto& [name, row] : {std::pair{"entrenador-encima-caballo-sin-mascota", 0U},
                                    std::pair{"entrenador-encima-cuervo-sin-mascota", 1U}})
    {
        const Port port = FillOf(name);
        ASSERT_EQ(port.small.size(), 1U) << name;
        const auto& button = port.small.front().buttons.at(row);
        EXPECT_EQ(button.look, TrainerLabel::NoPet) << name;
        EXPECT_FALSE(button.bold) << name;
        // Any zen but 0xffffffff falls short of the price of no pet.
        EXPECT_EQ(button.priceLook, TrainerPrice::Short) << name;
    }
    const Port rich =
        FillOf("entrenador-sin-mascotas", [](ShopScene& scene) { scene.world.OwnCharacter().zen = 0xffffffffu; });
    ASSERT_EQ(rich.small.size(), 1U);
    EXPECT_EQ(rich.small.front().buttons[0].priceLook, TrainerPrice::NoPet);
    const Port hovered = FillOf("entrenador-encima-caballo");
    ASSERT_EQ(hovered.small.size(), 1U);
    EXPECT_EQ(hovered.small.front().buttons[0].look, TrainerLabel::Hovered);
    EXPECT_TRUE(hovered.small.front().buttons[0].bold);
    EXPECT_FALSE(hovered.small.front().buttons[1].bold);
}

TEST_F(TrainerViewTest, TheRecoveryChecksTheNameItDoesNotDraw)
{
    const std::string error =
        ErrorOf("entrenador-las-dos", [](ShopScene& scene)
                { scene.ownTexts = Client::Tests::TextsWith(scene.data, {{1203, std::string(100, 'x')}}); });
    EXPECT_NE(error.find("0x44ca08"), std::string::npos) << error;
    const Port port = FillOf("entrenador-las-dos");
    ASSERT_EQ(port.small.size(), 1U);
    EXPECT_EQ(port.small.front().name, "");
}

// The figure of the only line of `port` that 1231 or 1232 as "%s" leaves.
[[nodiscard]] long long FigureOf(const Port& port)
{
    std::string figure = port.small.at(0).buttons.at(0).price;
    std::erase(figure, ',');
    return std::stoll(figure);
}

// With the durability at 0 the price is charged doubled and shown as before (07 Q-C955).
TEST_F(TrainerViewTest, TheZeroDurabilityPriceStaysHalf)
{
    const auto figures = [](std::uint32_t zen)
    {
        return [zen](ShopScene& scene)
        {
            scene.ownTexts = Client::Tests::TextsWith(scene.data, {{1231, "%s"}, {1232, "%s"}});
            scene.world.OwnCharacter().zen = zen;
        };
    };
    const long long shown = FigureOf(FillOf("entrenador-caballo-roto", figures(100'000'000)));
    // With 1 zen the line holds what is missing of what is charged.
    const long long charged = FigureOf(FillOf("entrenador-caballo-roto", figures(1))) + 1;
    EXPECT_GT(shown, 0);
    EXPECT_EQ(charged, 2 * shown);
}

TEST_F(TrainerViewTest, AThirdMixStopsWithItsAddress)
{
    const std::string error =
        ErrorOf("entrenador-caja-caballo", [](ShopScene& scene) { scene.world.Panels().delegated.field724584 = 3; });
    EXPECT_NE(error.find("0x44da59"), std::string::npos) << error;
}

TEST_F(TrainerViewTest, TheCloseHelpStartsOneColumnRight)
{
    for (const std::string_view state : {"entrenador-menu", "entrenador-las-dos"})
    {
        for (const auto& [x, shown] :
             {std::pair{393, false}, std::pair{394, true}, std::pair{417, true}, std::pair{418, false}})
        {
            const Port port = FillOf(state, [at = x](ShopScene& scene) { scene.mouse = {at, 277}; });
            ASSERT_EQ(port.small.size(), 1U);
            EXPECT_EQ(port.small.front().closeHelp.shown, shown) << state << " " << x;
        }
    }
}

TEST_F(TrainerViewTest, ThePortsLayoutIsKept)
{
    TrainerLayout moved;
    moved.grid = {10, 20, 160, 80};
    for (const std::string_view state : {"entrenador-menu", "entrenador-caja-caballo"})
    {
        ShopScene scene(m_data, Screen);
        Port port;
        port.placed = moved;
        port.Wire(scene);
        static_cast<void>(Client::Tests::DrawThePiece(scene, StateNamed(state)));
        EXPECT_EQ(scene.world.GameUi().npcLayouts.trainer, moved) << state;
    }
}

// The trainer's draw over `scene` with the boxes its layout has now.
void DrawTheTrainerOnce(ShopScene& scene)
{
    Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
    const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
    const auto drawn =
        Client::PetTrainer::DrawTheTrainer(context, scene.world.States().items, scene.world.States().castleSiege.taxes,
                                           scene.world.States().npcWindows.trainerPorts);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
}

[[nodiscard]] TrainerLayout Moved()
{
    const auto moved = [](Client::Kernel::LayoutBox box)
    {
        box.left -= 101;
        box.top += 41;
        return box;
    };
    TrainerLayout layout;
    for (auto& box : layout.menu)
        box = moved(box);
    for (auto& box : layout.recovery)
        box = moved(box);
    layout.smallCloseHelp = moved(layout.smallCloseHelp);
    layout.mix = moved(layout.mix);
    layout.boxClose = moved(layout.boxClose);
    return layout;
}

// A box of the trainer that the mouse lights, in the state that draws it.
struct Pointed
{
    std::string_view state;
    std::function<Client::Kernel::LayoutBox(const TrainerLayout&)> box;
    std::function<bool(const Port&)> lit;
};

[[nodiscard]] std::vector<Pointed> PointedBoxes()
{
    const auto button = [](std::size_t at)
    { return [at](const Port& port) { return port.small.back().buttons.at(at).look == TrainerLabel::Hovered; }; };
    const auto smallHelp = [](const Port& port) { return port.small.back().closeHelp.shown; };
    return {
        {.state = "entrenador-menu",
         .box = [](const TrainerLayout& layout) { return layout.menu[0]; },
         .lit = button(0)},
        {.state = "entrenador-menu",
         .box = [](const TrainerLayout& layout) { return layout.menu[1]; },
         .lit = button(1)},
        {.state = "entrenador-las-dos",
         .box = [](const TrainerLayout& layout) { return layout.recovery[0]; },
         .lit = button(0)},
        {.state = "entrenador-las-dos",
         .box = [](const TrainerLayout& layout) { return layout.recovery[1]; },
         .lit = button(1)},
        {.state = "entrenador-menu",
         .box = [](const TrainerLayout& layout) { return layout.smallCloseHelp; },
         .lit = smallHelp},
        {.state = "entrenador-caja-caballo",
         .box = [](const TrainerLayout& layout) { return layout.mix; },
         .lit = [](const Port& port) { return port.box.back().mixHelp.shown; }},
        {.state = "entrenador-caja-caballo",
         .box = [](const TrainerLayout& layout) { return layout.boxClose; },
         .lit = [](const Port& port) { return port.box.back().closeHelp.shown; }},
    };
}

// The port gives the boxes moved once and nothing after it: the next draws' mouse tests stay on the moved ones.
TEST_F(TrainerViewTest, TheFillsMouseTestsReadTheLayoutsBoxes)
{
    const TrainerLayout moved = Moved();
    for (const Pointed& pointed : PointedBoxes())
    {
        ShopScene scene(m_data, Screen);
        Port port;
        port.placed = moved;
        port.Wire(scene);
        static_cast<void>(Client::Tests::DrawThePiece(scene, StateNamed(pointed.state)));
        port.placed = std::nullopt;
        const auto litAt = [&scene, &port, &pointed](const Client::Kernel::LayoutBox& box)
        {
            scene.mouse = {box.left + box.width / 2, box.top + box.height / 2};
            DrawTheTrainerOnce(scene);
            return pointed.lit(port);
        };
        SCOPED_TRACE(std::format("{} {},{}", pointed.state, pointed.box(moved).left, pointed.box(moved).top));
        EXPECT_TRUE(litAt(pointed.box(moved)));
        EXPECT_FALSE(litAt(pointed.box(TrainerLayout{})));
        EXPECT_TRUE(litAt(pointed.box(moved))) << "a port that answers nothing keeps the last boxes";
        EXPECT_EQ(scene.world.GameUi().npcLayouts.trainer, moved);
    }
}

// With a port the trainer draws nothing, so only its last lines set the batch the next piece gets: white with the Alpha
// blend after the menu and the recovery; white after the box and, with a help, the blend it found set again.
TEST_F(TrainerViewTest, TheWindowsLeaveWhiteAndTheirBlendWithAPort)
{
    using Client::Render::BlendMode;
    using Client::Tests::BatchHandOff;
    constexpr Client::Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
    const BatchHandOff small{.color = White, .blend = BlendMode::Alpha, .alphaTest = true, .texture = true};
    const BatchHandOff box{.color = White, .blend = BlendMode::Opaque, .alphaTest = false, .texture = false};
    const BatchHandOff helped{.color = White, .blend = BlendMode::Opaque, .alphaTest = false, .texture = true};
    const std::array<std::pair<std::string_view, BatchHandOff>, 5> cases{{{"entrenador-menu", small},
                                                                          {"entrenador-las-dos", small},
                                                                          {"entrenador-caja-caballo", box},
                                                                          {"entrenador-caja-boton-encima", helped},
                                                                          {"entrenador-caja-ayuda-cerrar", helped}}};
    for (const auto& [name, left] : cases)
    {
        SCOPED_TRACE(name);
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        StateNamed(name).setUp(scene);
        scene.sprites.SetColor({0.5f, 0.25f, 0.125f, 1.0f});
        scene.sprites.SetBlend(BlendMode::Opaque);
        scene.sprites.ColorQuad(0.0f, 0.0f, 1.0f, 1.0f);
        scene.sprites.Restart();

        DrawTheTrainerOnce(scene);

        EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), left);
    }
}

// An accented text in each the trainer reads.
void AccentEveryText(ShopScene& scene)
{
    namespace Texts = Client::Tables::Texts;
    scene.ownTexts = Client::Tests::TextsWith(scene.data, {{1227, "t\xEDtulo"},
                                                           {1202, "men\xFA"},
                                                           {1203, "se\xF1or %s"},
                                                           {1204, "vol\xF3"},
                                                           {1205, "c\xE1ja"},
                                                           {1228, "recuper\xF3"},
                                                           {1229, "n\xF3 est\xE1"},
                                                           {1230, "ent\xE9ro"},
                                                           {1231, "falt\xE1n %s"},
                                                           {1232, "cuest\xE1 %s"},
                                                           {1212, "mezcl\xE1r"},
                                                           {1213, "s\xEDn %s"},
                                                           {Texts::DarkHorseText, "cab\xE1llo"},
                                                           {Texts::DarkRavenText, "cu\xE9rvo"},
                                                           {Texts::CloseText, "cerr\xE1r"},
                                                           {Texts::SuccessRateText, "r\xE1te %s %d"},
                                                           {Texts::ZenNeededText, "z\xE9n %s %s"},
                                                           {Texts::ChaosJewelRequiredText, "j\xF3ya %s"},
                                                           {Texts::ToCombineTheItemsText, "s\xE9gunda"},
                                                           {Texts::TaxRateText, "tas\xE1 %d"}});
}

TEST_F(TrainerViewTest, TheFillConvertsEveryTextOfTheSmallWindowsToUtf8)
{
    const auto accented = [](ShopScene& scene)
    {
        AccentEveryText(scene);
        scene.mouse = {400, 277};
    };
    const Port menu = FillOf("entrenador-menu", accented);
    ASSERT_EQ(menu.small.size(), 1U);
    const TrainerSmallView& view = menu.small.front();
    EXPECT_EQ(view.title, "título");
    EXPECT_EQ(view.line, "menú");
    EXPECT_EQ(view.name, "señor Darklord");
    EXPECT_EQ(view.buttons[0].label, "voló");
    EXPECT_EQ(view.buttons[1].label, "cája");
    EXPECT_EQ(view.closeHelp.text, "cerrár");
    const Port recovery = FillOf("entrenador-caballo-precio", accented);
    ASSERT_EQ(recovery.small.size(), 1U);
    const TrainerSmallView& recovered = recovery.small.front();
    EXPECT_EQ(recovered.title, "título");
    EXPECT_EQ(recovered.line, "recuperó");
    EXPECT_EQ(recovered.buttons[0].label, "cabállo");
    EXPECT_TRUE(recovered.buttons[0].price.starts_with("cuestá ")) << recovered.buttons[0].price;
    EXPECT_EQ(recovered.buttons[1].label, "cuérvo");
    EXPECT_EQ(recovered.buttons[1].price, "nó está");
    EXPECT_EQ(recovered.closeHelp.text, "cerrár");
    const Port whole = FillOf("entrenador-caballo-entero", accented);
    ASSERT_EQ(whole.small.size(), 1U);
    EXPECT_EQ(whole.small.front().buttons[0].price, "entéro");
    const Port missing = FillOf("entrenador-caballo-falta", accented);
    ASSERT_EQ(missing.small.size(), 1U);
    EXPECT_TRUE(missing.small.front().buttons[0].price.starts_with("faltán "));
}

TEST_F(TrainerViewTest, TheFillConvertsEveryTextOfTheBoxToUtf8)
{
    const auto pointing = [](std::int32_t x, std::int32_t y)
    {
        return [x, y](ShopScene& scene)
        {
            AccentEveryText(scene);
            scene.mouse = {x, y};
        };
    };
    const Port port = FillOf("entrenador-caja-caballo", pointing(357, 316));
    ASSERT_EQ(port.box.size(), 1U);
    const TrainerBoxView& view = port.box.front();
    EXPECT_EQ(view.title, "cája");
    EXPECT_EQ(view.tax, "tasá 0");
    EXPECT_EQ(view.name, "cabállo mezclár");
    EXPECT_EQ(view.rate, "ráte mezclár 60");
    EXPECT_TRUE(view.price.starts_with("zén ")) << view.price;
    EXPECT_EQ(view.jewel, "jóya mezclár");
    EXPECT_EQ(view.jewelSecond, "ségunda");
    EXPECT_EQ(view.mixHelp.text, "mezclár");
    const Port empty = FillOf("entrenador-caja-vacia", pointing(292, 407));
    ASSERT_EQ(empty.box.size(), 1U);
    EXPECT_EQ(empty.box.front().name, "sín mezclár");
    EXPECT_EQ(empty.box.front().price, "");
    EXPECT_EQ(empty.box.front().closeHelp.text, "cerrár");
}

// Texts of their own, so a view says which each of its lines is.
void NameEveryText(ShopScene& scene)
{
    namespace Texts = Client::Tables::Texts;
    scene.ownTexts = Client::Tests::TextsWith(scene.data, {{1227, "Entrenador"},
                                                           {1202, "elegi"},
                                                           {1203, "hola %s"},
                                                           {1204, "recuperar"},
                                                           {1205, "mezclar"},
                                                           {1228, "a quien"},
                                                           {1229, "no esta"},
                                                           {1230, "esta entero"},
                                                           {1231, "faltan %s"},
                                                           {1232, "cuesta %s"},
                                                           {1212, "mezcla"},
                                                           {1213, "sin %s"},
                                                           {Texts::DarkHorseText, "caballo"},
                                                           {Texts::DarkRavenText, "cuervo"},
                                                           {Texts::CloseText, "cerrar"},
                                                           {Texts::SuccessRateText, "%s: %d%%"},
                                                           {Texts::ZenNeededText, "zen %s (%s)"},
                                                           {Texts::ChaosJewelRequiredText, "joya para %s"},
                                                           {Texts::ToCombineTheItemsText, "y nada mas"},
                                                           {Texts::TaxRateText, "tasa %d%%"}});
}

TEST_F(TrainerViewTest, TheIdleModesShowNothing)
{
    for (const std::int32_t mode : {0, 4, 5, -1})
    {
        const Port port =
            FillOf("entrenador-menu", [mode](ShopScene& scene) { scene.world.Panels().delegated.trainer = mode; });
        EXPECT_TRUE(port.small.empty()) << mode;
        EXPECT_TRUE(port.box.empty()) << mode;
    }
}

TEST_F(TrainerViewTest, TheMenuHandsItsTitleLinesAndLabels)
{
    const Port port = FillOf("entrenador-menu", NameEveryText);
    ASSERT_EQ(port.small.size(), 1U);
    const TrainerSmallView& view = port.small.front();
    EXPECT_FALSE(view.recovery);
    EXPECT_EQ(view.title, "Entrenador");
    EXPECT_EQ(view.line, "elegi");
    EXPECT_EQ(view.name, "hola Darklord");
    EXPECT_EQ(view.buttons[0].label, "recuperar");
    EXPECT_EQ(view.buttons[1].label, "mezclar");
    EXPECT_EQ(view.buttons[0].price, "");
    EXPECT_EQ(view.buttons[0].look, TrainerLabel::Normal);
    EXPECT_FALSE(view.closeHelp.shown);
}

TEST_F(TrainerViewTest, TheRecoveryHandsEachPetsPriceAndLook)
{
    const Port missing = FillOf("entrenador-caballo-falta", NameEveryText);
    ASSERT_EQ(missing.small.size(), 1U);
    const TrainerSmallView& view = missing.small.front();
    EXPECT_TRUE(view.recovery);
    EXPECT_EQ(view.line, "a quien");
    EXPECT_EQ(view.buttons[0].label, "caballo");
    EXPECT_TRUE(view.buttons[0].price.starts_with("faltan ")) << view.buttons[0].price;
    EXPECT_EQ(view.buttons[0].priceLook, TrainerPrice::Short);
    EXPECT_EQ(view.buttons[1].label, "cuervo");
    EXPECT_EQ(view.buttons[1].price, "no esta");
    EXPECT_EQ(view.buttons[1].look, TrainerLabel::NoPet);

    const Port paid = FillOf("entrenador-caballo-precio", NameEveryText);
    ASSERT_EQ(paid.small.size(), 1U);
    EXPECT_TRUE(paid.small.front().buttons[0].price.starts_with("cuesta "));
    EXPECT_EQ(paid.small.front().buttons[0].priceLook, TrainerPrice::Normal);

    const Port whole = FillOf("entrenador-caballo-entero", NameEveryText);
    ASSERT_EQ(whole.small.size(), 1U);
    EXPECT_EQ(whole.small.front().buttons[0].price, "esta entero");
}

TEST_F(TrainerViewTest, TheBoxHandsTheMixOfTheLastStep)
{
    const Port empty = FillOf("entrenador-caja-vacia", NameEveryText);
    ASSERT_EQ(empty.box.size(), 1U);
    EXPECT_FALSE(empty.box.front().named);
    EXPECT_EQ(empty.box.front().name, "sin mezcla");
    EXPECT_EQ(empty.box.front().rate, "mezcla: 0%");
    EXPECT_EQ(empty.box.front().price, "");
    EXPECT_EQ(empty.box.front().jewel, "joya para mezcla");
    EXPECT_EQ(empty.box.front().jewelSecond, "y nada mas");

    for (const auto& [state, pet, price] : {std::tuple{"entrenador-caja-caballo", "caballo", "5,000,000"},
                                            std::tuple{"entrenador-caja-cuervo", "cuervo", "1,000,000"}})
    {
        const Port mixed = FillOf(state, NameEveryText);
        ASSERT_EQ(mixed.box.size(), 1U) << state;
        const TrainerBoxView& view = mixed.box.front();
        EXPECT_TRUE(view.named) << state;
        EXPECT_EQ(view.name, std::string(pet) + " mezcla") << state;
        EXPECT_EQ(view.rate, "mezcla: 60%") << state;
        EXPECT_NE(view.price.find(price), std::string::npos) << view.price;
    }
}

TEST_F(TrainerViewTest, TheBoxHandsItsHelpsAndThePressedButton)
{
    const Port pressed = FillOf("entrenador-caja-boton-apretado", NameEveryText);
    ASSERT_EQ(pressed.box.size(), 1U);
    EXPECT_TRUE(pressed.box.front().mixPressed);
    EXPECT_EQ(pressed.box.front().mixHelp, (Client::Ui::HelpView{.shown = true, .text = "mezcla"}));
    EXPECT_FALSE(pressed.box.front().closeHelp.shown);

    const Port cross = FillOf("entrenador-caja-ayuda-cerrar", NameEveryText);
    ASSERT_EQ(cross.box.size(), 1U);
    EXPECT_FALSE(cross.box.front().mixPressed);
    EXPECT_FALSE(cross.box.front().mixHelp.shown);
    EXPECT_EQ(cross.box.front().closeHelp, (Client::Ui::HelpView{.shown = true, .text = "cerrar"}));
}
} // namespace

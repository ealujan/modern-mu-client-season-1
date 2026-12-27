#include "Warehouse/WarehouseKeypad.h"
#include "ChaosMix/ChaosMixState.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Hud/InventoryView.h"
#include "Hud/GridNumbersView.h"
#include "Hud/TradeView.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Kernel/MouseState.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Session/RuntimeStates.h"
#include "Social/SocialState.h"
#include "Tables/GameData.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"
#include "Ui/ChatInput.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "support/Bytes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/LinesInPieces.h"
#include "support/ShopScenes.h"
#include "support/TradeScenes.h"
#include "support/WindowPresses.h"
#include "support/InventoryScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <initializer_list>
#include <ostream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The trade and the personal shops as they were before they became documents (shop Task 8): the quads of each state and
// what it leaves (data/shop/comercio/ and tienda-personal/), and every button pressed inside and outside each edge with
// what it sends.
namespace
{
using Client::Input::Key;
using Client::Kernel::LayoutBox;
using Client::Render::Canvas;
using Client::Tests::AnySent;
using Client::Tests::Away;
using Client::Tests::BatchHandOff;
using Client::Tests::Bytes;
using Client::Tests::ClickOn;
using Client::Tests::EdgesOf;
using Client::Tests::Gesture;
using Client::Tests::Has;
using Client::Tests::Lines;
using Client::Tests::PersonalShopBoxes;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::PressAt;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
using Client::Tests::SentCount;
using Client::Tests::ShopGrid;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Tests::Showed;
using Client::Tests::Spot;
using Client::Tests::TradeBoxes;
using Client::Tests::Walked;
using Client::Tests::WindowCornerX;
using Client::Tests::WindowSeam;
using Client::Tests::WithoutTheTexts;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

struct Window
{
    std::string_view folder;
    ShopPiece piece;
};

constexpr std::array<Window, 2> Windows{{{"comercio", ShopPiece::Trade}, {"tienda-personal", ShopPiece::PersonalShop}}};

std::vector<Client::Core::PixelSize> ScreensOf(const PieceState& state)
{
    if (state.screen)
        return {*state.screen};
    return {Screens.begin(), Screens.end()};
}

std::filesystem::path DataOf(std::string_view folder, std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / folder / name;
}

constexpr std::string_view HandOffHeader =
    "shop Task 8: the batch at the window's draw. \"in <state>\" and \"out <state>\" are its entry and exit in the\n"
    "recording's scene; \"in frame <name>\" and \"out frame <name>\" the ones of a real GuiScene frame.";

bool IsAFrameSeam(const RecordedCase& recorded)
{
    return recorded.name.starts_with("in frame ") || recorded.name.starts_with("out frame ");
}

// Writes or compares the cases of handoff.txt of one kind (the states' or the real frames'), keeping the other's.
void CheckTheHandOffs(const Window& window, const std::vector<RecordedCase>& played, bool frames)
{
    const std::filesystem::path path = DataOf(window.folder, "handoff.txt");
    std::vector<RecordedCase> mine;
    std::vector<RecordedCase> others;
    if (std::filesystem::exists(path))
    {
        for (RecordedCase& recorded : Client::Tests::ReadRecordedCases(path))
            (IsAFrameSeam(recorded) == frames ? mine : others).push_back(std::move(recorded));
    }
    if (Client::Tests::RecordingGuiData())
    {
        std::vector<RecordedCase> all = frames ? others : played;
        const std::vector<RecordedCase>& rest = frames ? played : others;
        all.insert(all.end(), rest.begin(), rest.end());
        Client::Tests::WriteRecordedCases(path, all, HandOffHeader);
        Client::Tests::FailBecauseRecorded(path);
        return;
    }
    ASSERT_EQ(mine.size(), played.size()) << window.folder;
    for (std::size_t line = 0; line < mine.size(); ++line)
    {
        EXPECT_EQ(mine[line].name, played[line].name);
        EXPECT_EQ(mine[line].handOff, played[line].handOff) << mine[line].name;
    }
}

// What each state leaves on the game, against the recording. Its quads and its texts are season1's documents' oracle
// (test_season1_trade and test_season1_personal_shop).
void ExpectTheRecordedLeaves(const std::filesystem::path& path, std::vector<std::string> played)
{
    std::vector<std::string> recorded = Client::Tests::ReadLines(path);
    std::erase_if(recorded, [](const std::string& line) { return line.empty() || line.front() == '#'; });
    std::ranges::transform(recorded, recorded.begin(), WithoutTheTexts);
    std::ranges::transform(played, played.begin(), WithoutTheTexts);
    EXPECT_EQ(played, recorded) << path;
}

class TradeRecordingTest : public Client::Tests::GoldenDataTest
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

    PieceDrawing Drawn(const PieceState& state, Client::Core::PixelSize screen)
    {
        ShopScene scene(m_data, screen);
        return Client::Tests::DrawThePiece(scene, state);
    }

    Client::Tables::GameData m_data;
};

TEST_F(TradeRecordingTest, TheWindowsLeaveWhatWasRecorded)
{
    for (const Window& window : Windows)
    {
        std::vector<RecordedCase> handOffs;
        std::vector<std::string> after;
        for (const PieceState& state : Client::Tests::TradeStates(window.piece))
        {
            for (const Client::Core::PixelSize screen : ScreensOf(state))
            {
                const PieceDrawing drawing = Drawn(state, screen);
                handOffs.push_back({.name = "in " + state.name, .screen = screen, .handOff = drawing.in});
                handOffs.push_back({.name = "out " + state.name, .screen = screen, .handOff = drawing.out});
                after.push_back(std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after));
            }
        }
        ExpectTheRecordedLeaves(DataOf(window.folder, "after.txt"), after);
        CheckTheHandOffs(window, handOffs, false);
    }
}

// The texts' bytes in a drawing's line of after.txt.
std::string TextsOf(const PieceDrawing& drawing)
{
    const std::size_t from = drawing.after.find(" texts=");
    return drawing.after.substr(from, drawing.after.find(" counts=") - from);
}

// A state as its ported window left it (data/shop/comercio/ or tienda-personal/), at one size.
PieceDrawing RecordedDrawing(const std::vector<RecordedCase>& quads, const std::vector<std::string>& after,
                             const std::string& name, Client::Core::PixelSize screen)
{
    PieceDrawing drawing;
    for (const RecordedCase& recorded : quads)
    {
        if (recorded.name != name || recorded.screen != screen)
            continue;
        drawing.vertices = recorded.vertices;
        drawing.out = recorded.handOff;
    }
    const std::string start = std::format("{} {}x{} ", name, screen.width, screen.height);
    const auto line = std::ranges::find_if(after, [&start](const std::string& one) { return one.starts_with(start); });
    EXPECT_NE(line, after.end()) << start;
    if (line != after.end())
        drawing.after = *line;
    return drawing;
}

// Lesson 13: two states draw the same only if one says it is the other's twin.
TEST_F(TradeRecordingTest, EveryStateDiffersFromItsTwin)
{
    for (const Window& window : Windows)
    {
        const std::vector<PieceState> states = Client::Tests::TradeStates(window.piece);
        const std::vector<RecordedCase> quads = Client::Tests::TradeDrawingsOf(DataOf(window.folder, "quads.txt"));
        const std::vector<std::string> after = Client::Tests::ReadLines(DataOf(window.folder, "after.txt"));
        std::vector<std::vector<PieceDrawing>> drawings;
        for (const PieceState& state : states)
        {
            std::vector<PieceDrawing>& ofState = drawings.emplace_back();
            for (const Client::Core::PixelSize screen : ScreensOf(state))
                ofState.push_back(RecordedDrawing(quads, after, state.name, screen));
        }
        const auto looksLike = [&drawings, &states](std::size_t one, std::size_t other)
        {
            if (states[one].screen != states[other].screen)
                return false;
            for (std::size_t size = 0; size < drawings[one].size(); ++size)
            {
                const PieceDrawing& first = drawings[one][size];
                const PieceDrawing& second = drawings[other][size];
                if (first.vertices != second.vertices || first.out != second.out || TextsOf(first) != TextsOf(second))
                    return false;
            }
            return true;
        };
        const auto rootOf = [](const PieceState& state) { return state.sameAs.empty() ? state.name : state.sameAs; };
        for (std::size_t one = 0; one < states.size(); ++one)
        {
            for (std::size_t other = one + 1; other < states.size(); ++other)
            {
                EXPECT_NE(states[one].name, states[other].name);
                EXPECT_EQ(looksLike(one, other), rootOf(states[one]) == rootOf(states[other]))
                    << states[one].name << " and " << states[other].name;
            }
        }
    }
}

// ------------------------------------------------------------------------------------------------------------------
// The real frames

constexpr std::size_t ZenHelpText = 227;
constexpr std::size_t BadTitleText = 1130;

enum class Opened : std::uint8_t
{
    Trade,
    OwnShop,
    OthersShop,
};

void ExpectTheTextTheStatesStartFrom(const Client::Kernel::HudState& frame, const std::string& name)
{
    Client::Kernel::HudState states;
    Client::Tests::LeaveTheTextAsTheInventory(states);
    EXPECT_EQ(frame.dcFont, states.dcFont) << name;
    EXPECT_EQ(frame.textColors.text, states.textColors.text) << name;
    EXPECT_EQ(frame.textColors.background, states.textColors.background) << name;
}

class TradeFrameTest : public Client::Tests::ShopGuiScene
{
protected:
    void Open(Opened window)
    {
        Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
        switch (window)
        {
        case Opened::Trade:
            OpenByPacket(ShopPiece::Trade);
            break;
        case Opened::OwnShop:
            ASSERT_TRUE(panels.Open(Client::Ui::InventoryPanel).HasValue());
            ASSERT_TRUE(panels.Open(Client::Ui::PersonalShopPanel).HasValue());
            break;
        case Opened::OthersShop:
            OpenByPacket(ShopPiece::PersonalShop);
            break;
        }
    }

    // One real frame with the window open, `spot` under the mouse if it is not (0, 0).
    void TheSeamsOf(Opened window, const std::string& name, Client::Core::PixelSize screen, Client::Ui::Point spot,
                    std::vector<RecordedCase>& seams)
    {
        ASSERT_NO_FATAL_FAILURE(Open(window));
        if (spot != Client::Ui::Point{})
            MoveTo(static_cast<float>(spot.x), static_cast<float>(spot.y), Canvas::Right);
        Run("opened");
        {
            const Client::Ui::PanelId turn =
                window == Opened::Trade ? Client::Ui::TradePanel : Client::Ui::PersonalShopPanel;
            // The text globals at the seam's entry and exit.
            std::vector<Client::Kernel::HudState> huds;
            WindowSeam seam(*m_world, turn,
                            [this, &huds]
                            {
                                huds.push_back(m_world->Hud());
                                return Client::Tests::HandOffOf(m_target.Sprites());
                            });
            const std::string line = FrameLine("real-frame");
            // The frame with the mouse on the zen button draws its help.
            if (spot != Client::Ui::Point{})
            {
                EXPECT_TRUE(Showed({line}, std::string(Client::Tables::TextOr(*m_data->text, ZenHelpText)))) << name;
            }
            ASSERT_EQ(seam.draws, 1) << name;
            if (window == Opened::Trade)
                ExpectTheTextTheStatesStartFrom(huds.front(), name);
            seams.push_back({.name = "in frame " + name, .screen = screen, .handOff = seam.in});
            seams.push_back({.name = "out frame " + name, .screen = screen, .handOff = seam.out});
        }
        Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
        const auto closed = panels.CloseAll();
        ASSERT_TRUE(closed.HasValue()) << closed.Error();
        static_cast<void>(Sent());
        Run("closed");
    }
};

// Lessons 3 and 17: each recorded state enters the draw as a real frame does, and the real frames hand over what
// handoff.txt says.
TEST_F(TradeFrameTest, TheHandOffsAreARealFrames)
{
    for (const Window& window : Windows)
    {
        std::vector<RecordedCase> seams;
        const std::string name(window.folder);
        for (const Client::Core::PixelSize screen : Screens)
        {
            m_target.SetScreen(screen);
            m_gui->Resize(screen);
            if (window.piece == ShopPiece::Trade)
            {
                ASSERT_NO_FATAL_FAILURE(TheSeamsOf(Opened::Trade, name, screen, {}, seams));
                continue;
            }
            ASSERT_NO_FATAL_FAILURE(TheSeamsOf(Opened::OwnShop, name, screen, {}, seams));
            ASSERT_NO_FATAL_FAILURE(TheSeamsOf(Opened::OthersShop, name + "-otra", screen, {}, seams));
        }
        // With a help drawn, which only the trade has.
        if (window.piece == ShopPiece::Trade)
        {
            ASSERT_NO_FATAL_FAILURE(
                TheSeamsOf(Opened::Trade, name + "-ayuda", Screens[1], {WindowCornerX + 38, 402}, seams));
        }
        CheckTheHandOffs(window, seams, true);
        ShopScene scene(*m_data, Screens[1]);
        const std::vector<PieceState> states = Client::Tests::TradeStates(window.piece);
        const BatchHandOff entry = Client::Tests::DrawThePiece(scene, states.front()).in;
        for (const RecordedCase& seam : seams)
        {
            if (seam.name.starts_with("in "))
            {
                EXPECT_EQ(seam.handOff, entry) << seam.name << ": the states do not start as a frame does";
            }
        }
    }
}

// ------------------------------------------------------------------------------------------------------------------
// The presses

constexpr std::string_view PressesHeader =
    "shop Task 8: each frame of the presses on the window (test_trade_scenes.cpp) at 1920 x 1080, on the Right\n"
    "canvas (the dialogs' buttons on the Hud canvas), recorded from the ported window: the state after the step, the\n"
    "rand() after the draw with the texts it drew, the packets the GameServer got, ShopProbe and the windows' fields.";

constexpr std::string_view CancelPacket = "c1033d";
constexpr std::string_view OkPacket = "c1043c";
constexpr std::string_view ZenPacket = "c1083a";
constexpr std::string_view OpenShopPacket = "c1283f02";
constexpr std::string_view CloseShopPacket = "c1043f03";
constexpr std::string_view PricePacket = "c1093f01";
constexpr std::string_view BuyPacket = "c1113f06";

// The dialogs the presses open.
constexpr std::string_view ZenDialog = " dialog=115 ";
constexpr std::string_view WarningDialog = " dialog=148 ";
constexpr std::string_view ShopDialog = " dialog=145 ";
constexpr std::string_view ConfirmDialog = " dialog=156 ";

// The item of another's shop: a potion, at cell 10 of its grid, which the 3F 05 puts at slot 0x4c + 10.
constexpr std::uint8_t ShopSlot = 0x4c + 10;
constexpr std::uint16_t SellerKey = 0x0234;
constexpr std::size_t Seller = 5;

enum class Script : std::uint8_t
{
    Trade,
    OwnShop,
    OthersShop,
};

void PrintTo(const Script script, std::ostream* out)
{
    constexpr std::array<std::string_view, 3> Names{"comercio", "propia", "otra"};
    *out << Names.at(static_cast<std::size_t>(script));
}

class TradePressTest : public Client::Tests::ShopGuiScene, public ::testing::WithParamInterface<Script>
{
protected:
    // The world as a new session leaves it for the windows: nothing open, nothing held and no corner drawn yet.
    void Reset()
    {
        // Long enough for the mouse's counter to reach its maximum, or the first click would not walk.
        for (int frame = 0; frame < 30; ++frame)
            Run("settle");
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->Cursor() = Client::Kernel::CursorItem{};
        m_world->Trade() = Client::Kernel::TradeState{};
        m_world->PersonalShop() = Client::Kernel::PersonalShopState{};
        m_world->States().social.confirmBox = Client::Social::ConfirmBoxState{};
        Client::Ui::ResetTheTextBuffers(m_world->ChatInput(), false);
        m_world->ChatInput().moneyField = 0;
        m_world->ChatInput().typedMoney = 0;
        m_world->OwnCharacter().zen = 1'000'000;
        Client::Ui::GameUiState& ui = m_world->GameUi();
        ui.mouseOnUi = 0;
        ui.capture = 0;
        ui.chatOpen = false;
        ui.rightClick = false;
        ui.field5767954 = 0;
        ui.field78abb39 = 0;
        ui.automaticMove = false;
        ui.chatModes.placement = 0;
        m_world->Mouse().pendingClick = false;
        m_world->Mouse().releasedClick = false;
        m_world->Mouse().leftHeld = false;
        m_world->Hud().tradeX = 0;
        m_world->Hud().tradeY = 0;
        m_world->Inventory().ClearForInventoryReply();
        Client::Tests::EmptyTheShopGrids(*m_world);
        static_cast<void>(Sent());
    }

    // What the windows keep that ShopProbe does not show.
    [[nodiscard]] static Client::Tests::Probe Probe()
    {
        return [](const Client::Tests::GuiScene& scene)
        {
            const Client::Kernel::WorldState& world = scene.World();
            const Client::Kernel::TradeState& trade = world.Trade();
            const Client::Kernel::PersonalShopState& shops = world.PersonalShop();
            std::string prices;
            for (const auto& [slot, price] : shops.ownPrices)
                prices += std::format("{}:{},", slot, price);
            return std::format("{} money={},{},{} zen={},{},{} warning-byte={} shop-open={} mode={} asked={} title={} "
                               "prices={}",
                               Client::Tests::ShopProbe(scene), trade.otherMoney, trade.ownMoney, trade.sentMoney,
                               world.Trade().field78abacc, world.ChatInput().moneyField, world.ChatInput().typedMoney,
                               trade.warningByte, shops.ownOpen, shops.mode, shops.dialogMode,
                               Client::Tests::Escaped(shops.ownTitle), prices.empty() ? "-" : prices);
        };
    }

    void Begin(std::string_view stretch)
    {
        Reset();
        m_lines.push_back(std::format("stretch {}", stretch));
        m_stretch = stretch;
    }

    // The press's frames, kept for the recording and returned for the checks.
    Lines Do(const ScenePress& press)
    {
        Lines lines = Play(press, Probe());
        m_lines.insert(m_lines.end(), lines.begin(), lines.end());
        return lines;
    }

    Lines Idle()
    {
        return Do(Away());
    }

    // A frame after a packet of the server.
    Lines Answered(std::string_view label, std::vector<std::byte> packet)
    {
        Receive(std::move(packet));
        EXPECT_FALSE(m_pollFailure.has_value()) << m_stretch << " " << label;
        Lines lines{FrameLine(label, Probe())};
        m_lines.push_back(lines.front());
        return lines;
    }

    Lines Type(std::string text)
    {
        ScenePress type = Away();
        type.gesture = Gesture::Text;
        type.text = std::move(text);
        type.note = "type";
        return Do(type);
    }

    Lines Hit(Key key, std::string note)
    {
        ScenePress press = Away();
        press.gesture = Gesture::Key;
        press.key = key;
        press.note = std::move(note);
        Lines lines = Do(press);
        const Lines idle = Idle();
        lines.insert(lines.end(), idle.begin(), idle.end());
        return lines;
    }

    // The yes/no dialog's button `index` (0 yes, 1 no): at (0xd5, 0x64) from where the box puts it.
    Lines AnswerTheWarning(std::size_t index)
    {
        const Client::Ui::DialogButton& button = World().DialogBox().buttons[index];
        Lines lines = Do(PressAt(Gesture::Left, button.x + 0xd5 + button.width / 2, button.y + 0x64 + button.height / 2,
                                 index == 0 ? "yes" : "no", Canvas::Hud));
        const Lines idle = Idle();
        lines.insert(lines.end(), idle.begin(), idle.end());
        return lines;
    }

    // Every edge of a button: the four outside presses in one stretch, each inside one in its own. `acted` says whether
    // the press did what the button does.
    void PressTheEdges(std::string_view name, const LayoutBox& box, const std::function<void()>& open,
                       const std::function<bool(const Lines&)>& acted)
    {
        Begin(std::format("{} fuera", name));
        open();
        for (const Spot& spot : EdgesOf(box, WindowCornerX))
        {
            if (spot.inside)
                continue;
            const Lines lines = Do(PressAt(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_FALSE(acted(lines)) << m_stretch << " " << spot.name;
        }
        Idle();
        for (const Spot& spot : EdgesOf(box, WindowCornerX))
        {
            if (!spot.inside)
                continue;
            Begin(std::format("{} {}", name, spot.name));
            open();
            const Lines lines = Do(PressAt(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_TRUE(acted(lines)) << m_stretch;
            Idle();
        }
    }

    // --- the trade ---

    void OpenTheTrade()
    {
        OpenByPacket(ShopPiece::Trade);
        Run("opened");
        static_cast<void>(Sent());
    }

    void TradeHelps()
    {
        const TradeBoxes layout;
        for (const auto& [name, box, text] :
             {std::tuple<std::string_view, LayoutBox, std::size_t>{"zen", layout.money, ZenHelpText},
              std::tuple<std::string_view, LayoutBox, std::size_t>{"ok", layout.ok, Client::Tables::Texts::ConfirmText},
              std::tuple<std::string_view, LayoutBox, std::size_t>{"salir", layout.close,
                                                                   Client::Tables::Texts::CancelText}})
        {
            Begin(std::format("{} ayuda", name));
            OpenTheTrade();
            const std::string help(Client::Tables::TextOr(*m_data->text, text));
            for (const Spot& spot : EdgesOf(box, WindowCornerX))
            {
                const Lines lines = Do(PressAt(Gesture::Hover, spot.x, spot.y, std::string(spot.name)));
                EXPECT_EQ(Showed(lines, help), spot.inside) << m_stretch << " " << spot.name;
            }
        }
    }

    void TradeButtons()
    {
        const TradeBoxes layout;
        const auto open = [this] { OpenTheTrade(); };
        PressTheEdges("zen", layout.money, open, [](const Lines& lines) { return Has(lines, ZenDialog); });
        PressTheEdges("ok", layout.ok, open, [](const Lines& lines) { return SentCount(lines, OkPacket) == 1; });
        PressTheEdges("salir", layout.close, open,
                      [](const Lines& lines) { return SentCount(lines, CancelPacket) == 1; });
    }

    // The zen dialog opened by its button, `typed` and Enter.
    Lines OfferTheZen(const std::string& typed)
    {
        Do(ClickOn(TradeBoxes{}.money, WindowCornerX, "zen"));
        if (!typed.empty())
            Type(typed);
        return Hit(Key::Enter, "enter");
    }

    void TradeZen()
    {
        Begin("zen-contestado");
        OpenTheTrade();
        EXPECT_EQ(SentCount(OfferTheZen("500"), ZenPacket), 1u);
        Answered("3A-aceptado", Bytes({0xc1, 0x04, 0x3a, 0x01}));
        // With zen already in the trade, the next offer makes the OK wait.
        EXPECT_EQ(SentCount(OfferTheZen("900"), ZenPacket), 1u);
        const Lines waiting = Do(ClickOn(TradeBoxes{}.ok, WindowCornerX, "ok-en-espera"));
        EXPECT_EQ(SentCount(waiting, OkPacket), 0u);
        for (int frame = 0; frame < 160; ++frame)
            Run("waiting");
        EXPECT_EQ(SentCount(Do(ClickOn(TradeBoxes{}.ok, WindowCornerX, "ok-tras-la-espera")), OkPacket), 1u);
        Idle();
        Answered("3A-rechazado", Bytes({0xc1, 0x04, 0x3a, 0x00}));

        Begin("zen-con-el-ok-puesto");
        OpenTheTrade();
        Do(ClickOn(TradeBoxes{}.ok, WindowCornerX, "ok"));
        const Lines offered = OfferTheZen("700");
        EXPECT_EQ(SentCount(offered, OkPacket), 1u);
        EXPECT_EQ(SentCount(offered, ZenPacket), 1u);

        Begin("zen-de-mas");
        OpenTheTrade();
        EXPECT_EQ(SentCount(OfferTheZen("2000000"), ZenPacket), 0u);
        Hit(Key::Enter, "enter-al-aviso");

        Begin("zen-sin-cantidad");
        OpenTheTrade();
        EXPECT_EQ(SentCount(OfferTheZen(""), ZenPacket), 1u);
    }

    void TradeOks()
    {
        const TradeBoxes layout;
        const auto ok = [&layout](std::string note) { return ClickOn(layout.ok, WindowCornerX, std::move(note)); };

        Begin("ok-otra-vez-y-tras-el-cambio-si");
        OpenTheTrade();
        EXPECT_EQ(SentCount(Do(ok("ok")), OkPacket), 1u);
        EXPECT_EQ(SentCount(Do(ok("ok-apagado")), OkPacket), 1u);
        const Lines warned = Do(ok("ok-tras-el-cambio"));
        EXPECT_EQ(SentCount(warned, OkPacket), 0u);
        EXPECT_TRUE(Has(warned, WarningDialog));
        EXPECT_EQ(SentCount(AnswerTheWarning(0), OkPacket), 1u);

        Begin("ok-tras-el-cambio-no");
        OpenTheTrade();
        Do(ok("ok"));
        Do(ok("ok-apagado"));
        Do(ok("ok-tras-el-cambio"));
        const Lines refused = AnswerTheWarning(1);
        EXPECT_EQ(SentCount(refused, OkPacket), 0u);
        EXPECT_TRUE(Has(refused, " dialog=0 "));

        // With an item on the cursor the frame's own steps decide what each button does: each one in its own stretch.
        for (const auto& [box, note] : {std::pair<LayoutBox, std::string_view>{layout.ok, "ok"},
                                        std::pair<LayoutBox, std::string_view>{layout.close, "salir"}})
        {
            Begin(std::format("{}-con-el-objeto-en-el-cursor", note));
            OpenTheTrade();
            Client::Tests::PutInventoryItem(*m_world, 2 * 8 + 2, 0x1c01, 1, 1, 3);
            Do(PressAt(Gesture::Left, Client::Tests::InventoryCornerX + 15 + 2 * 20 + 9, 200 + 2 * 20 + 9, "take"));
            EXPECT_EQ(m_world->Cursor().count, 1);
            const Lines lines = Do(ClickOn(box, WindowCornerX, std::string(note)));
            EXPECT_FALSE(AnySent(lines)) << note;
            Idle();
        }
    }

    void TradeFromTheOther()
    {
        const TradeBoxes layout;
        Begin("el-otro");
        OpenTheTrade();
        Answered("3C-ok-otra", Bytes({0xc1, 0x04, 0x3c, 0x01}));
        Answered("3C-ok-otra-apagado", Bytes({0xc1, 0x04, 0x3c, 0x00}));
        Answered("3B-zen", Bytes({0xc1, 0x08, 0x3b, 0x00, 0x40, 0x42, 0x0f, 0x00}));
        // The other puts a potion (0x1c00) in cell 9 of their grid and takes it back.
        Answered("39-objeto", Bytes({0xc1, 0x0b, 0x39, 0x09, 0x00, 0x00, 0x05, 0x00, 0x00, 0xe0, 0x00}));
        Answered("38-quita", Bytes({0xc1, 0x04, 0x38, 0x09}));
        // Their copy stayed: the same potion with less durability is marked as changed.
        Answered("39-peor", Bytes({0xc1, 0x0b, 0x39, 0x09, 0x00, 0x00, 0x02, 0x00, 0x00, 0xe0, 0x00}));
        const Lines warned = Do(ClickOn(layout.ok, WindowCornerX, "ok-tras-el-cambio"));
        EXPECT_TRUE(Has(warned, WarningDialog));
        AnswerTheWarning(1);
        Do(ClickOn(layout.close, WindowCornerX, "salir"));
        Answered("3D-cancelado", Bytes({0xc1, 0x04, 0x3d, 0x00}));
        EXPECT_EQ(OpenPanels() & Client::Ui::TradePanel, 0u);

        Begin("el-otro-apaga-el-propio");
        OpenTheTrade();
        Do(ClickOn(layout.ok, WindowCornerX, "ok"));
        const Lines off = Answered("3C-propio-apagado", Bytes({0xc1, 0x04, 0x3c, 0x02}));
        EXPECT_TRUE(Has(off, " trade=0,0,0,"));
    }

    // The step right after the packet, before any draw: it reads the corner of the last draw (Q-C650).
    Lines FirstStep(std::string_view name, const std::function<void()>& open, int x, int y, bool reopened)
    {
        Begin(std::format("primer-paso-{}", name));
        if (reopened)
        {
            open();
            Run("earlier");
            Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
            EXPECT_TRUE(panels.CloseAll().HasValue());
            static_cast<void>(Sent());
            Run("closed");
        }
        open();
        MoveTo(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, Canvas::Right);
        Lines lines;
        Button(Client::Input::MouseButton::Left, true);
        lines.push_back(FrameLine(std::format("primer-paso down@{},{}", x, y), Probe()));
        Button(Client::Input::MouseButton::Left, false);
        lines.push_back(FrameLine("primer-paso up", Probe()));
        m_lines.insert(m_lines.end(), lines.begin(), lines.end());
        Idle();
        // A walk ends before the next stretch.
        for (int frame = 0; Walked(lines) && frame < 200; ++frame)
            Run("walk");
        return lines;
    }

    void TradeFirstSteps()
    {
        const auto open = [this] { OpenByPacket(ShopPiece::Trade); };
        const Lines atZero = FirstStep("comercio-en-la-esquina", open, 36, 400, false);
        EXPECT_TRUE(Has(atZero, ZenDialog));
        EXPECT_FALSE(Walked(atZero));
        const Lines seen = FirstStep("comercio-donde-se-ve", open, 298, 402, false);
        EXPECT_TRUE(Has(seen, " dialog=0 "));
        EXPECT_TRUE(Walked(seen));
        EXPECT_EQ(SentCount(seen, CancelPacket), 1u);
        const Lines reopened = FirstStep("comercio-reabierto", open, 298, 402, true);
        EXPECT_TRUE(Has(reopened, ZenDialog));
        EXPECT_FALSE(Walked(reopened));
        const Lines missed = FirstStep("comercio-reabierto-fuera", open, 36, 400, true);
        EXPECT_TRUE(Has(missed, " dialog=0 "));
        EXPECT_TRUE(Walked(missed));
    }

    // --- the own shop ---

    // Opened as the inventory's button opens it.
    void OpenTheOwnShop()
    {
        Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
        ASSERT_TRUE(panels.Open(Client::Ui::InventoryPanel).HasValue());
        ASSERT_TRUE(panels.Open(Client::Ui::PersonalShopPanel).HasValue());
        Run("opened");
        static_cast<void>(Sent());
    }

    // A potion in cell 10 of the shop's grid with its price, and the shop's title.
    void TheShopWithAPricedItem(const std::string& title)
    {
        OpenTheOwnShop();
        Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::OwnShop), 10, 0x1c00, 1, 1, 5);
        m_world->PersonalShop().ownPrices[ShopSlot] = 1000;
        m_world->PersonalShop().ownTitle = title;
    }

    Lines WriteTheTitle(const std::string& title)
    {
        const Lines opened = Do(ClickOn(PersonalShopBoxes{}.title, WindowCornerX, "title"));
        EXPECT_TRUE(Has(opened, ShopDialog)) << m_stretch;
        Type(title);
        return Hit(Key::Enter, "enter");
    }

    void OwnShopButtons()
    {
        const PersonalShopBoxes layout;
        const auto ready = [this] { TheShopWithAPricedItem("Arcos"); };
        PressTheEdges("abrir", layout.open, ready, [](const Lines& lines) { return Has(lines, ConfirmDialog); });
        PressTheEdges(
            "cerrar", layout.close,
            [this]
            {
                TheShopWithAPricedItem("Arcos");
                m_world->PersonalShop().ownOpen = 1;
            },
            [](const Lines& lines) { return SentCount(lines, CloseShopPacket) == 1; });
        PressTheEdges(
            "titulo", layout.title, [this] { OpenTheOwnShop(); },
            [](const Lines& lines) { return Has(lines, ShopDialog); });
    }

    // The confirm box's yes and no (0x4716e0), under its lines: each the letters' step plus 2 tall.
    [[nodiscard]] int ConfirmButtonY() const
    {
        const auto lines = static_cast<int>(m_world->States().social.confirmBox.lines.size());
        const int step = Client::Render::Text::FontStepFor(Client::Render::ScreenLayout::For(Screen()));
        constexpr int TopOfTheButtons = 120 + 20;
        constexpr int HalfAButton = 8;
        return (step + 2) * lines + TopOfTheButtons + HalfAButton;
    }

    void OwnShopScripts()
    {
        const PersonalShopBoxes layout;
        const auto open = [&layout](std::string note) { return ClickOn(layout.open, WindowCornerX, std::move(note)); };
        const auto close = [&layout](std::string note)
        { return ClickOn(layout.close, WindowCornerX, std::move(note)); };

        // Without items, a price or a title, the open button only says why.
        Begin("abrir-sin-nada");
        OpenTheOwnShop();
        EXPECT_FALSE(AnySent(Do(open("open"))));
        Begin("abrir-sin-titulo");
        TheShopWithAPricedItem("");
        const Lines untitled = Do(open("open"));
        EXPECT_FALSE(AnySent(untitled));
        EXPECT_TRUE(Has(untitled, " dialog=0 "));

        Begin("titulo-y-abrir");
        TheShopWithAPricedItem("");
        WriteTheTitle("Arcos baratos");
        EXPECT_TRUE(Has(Do(open("open")), ConfirmDialog));
        // Enter answers no box of this kind: its yes is at its zone.
        const Lines yes = Do(PressAt(Gesture::Left, (0xff + 0x133) / 2, ConfirmButtonY(), "yes", Canvas::Hud));
        EXPECT_EQ(SentCount(yes, OpenShopPacket), 1u);
        Idle();

        Begin("abrir-no");
        TheShopWithAPricedItem("Arcos");
        Do(open("open"));
        const Lines no = Do(PressAt(Gesture::Left, (0x14a + 0x17e) / 2, ConfirmButtonY(), "no", Canvas::Hud));
        EXPECT_FALSE(AnySent(no));
        Idle();

        Begin("titulo-cancelar");
        OpenTheOwnShop();
        Do(ClickOn(layout.title, WindowCornerX, "title"));
        Do(PressAt(Gesture::Left, (0x14a + 0x17e) / 2, 0xa8, "cancel", Canvas::Hud));
        Idle();
        EXPECT_TRUE(Has(Idle(), " title= "));
        Do(ClickOn(layout.title, WindowCornerX, "title"));
        Type("Arcos");
        Do(PressAt(Gesture::Left, (0xff + 0x133) / 2, 0xa8, "ok", Canvas::Hud));
        EXPECT_TRUE(Has(Idle(), " title=Arcos "));

        Begin("aplicar");
        TheShopWithAPricedItem("Arcos");
        Answered("3F02-abierta", Bytes({0xc1, 0x05, 0x3f, 0x02, 0x01}));
        const Lines applied = Do(open("apply"));
        EXPECT_EQ(SentCount(applied, OpenShopPacket), 1u);
        Idle();

        Begin("cerrar-cerrada");
        TheShopWithAPricedItem("Arcos");
        const Lines closed = Do(close("close"));
        EXPECT_FALSE(AnySent(closed));
        EXPECT_TRUE(Has(closed, " click=0 "));
        Idle();
    }

    void OwnShopPrices()
    {
        // The inventory's potion at (2, 2) taken and dropped on cell 10 of the shop's grid: the price's dialog.
        const auto drop = [this]
        {
            OpenTheOwnShop();
            Client::Tests::PutInventoryItem(*m_world, 2 * 8 + 2, 0x1c00, 1, 1, 3);
            Do(PressAt(Gesture::Left, Client::Tests::InventoryCornerX + 15 + 2 * 20 + 9, 200 + 2 * 20 + 9, "take"));
            const Lines dropped = Do(PressAt(Gesture::Left, WindowCornerX + 15 + 2 * 20 + 9, 110 + 20 + 9, "drop"));
            EXPECT_TRUE(Has(dropped, ShopDialog)) << m_stretch;
        };

        Begin("precio-tras-soltar");
        drop();
        Type("500000");
        EXPECT_EQ(SentCount(Hit(Key::Enter, "enter"), PricePacket), 1u);
        Answered("3F01-puesto", Bytes({0xc1, 0x06, 0x3f, 0x01, 0x01, ShopSlot}));

        Begin("precio-bajo-si");
        drop();
        Type("1");
        const Lines low = Hit(Key::Enter, "enter");
        EXPECT_EQ(SentCount(low, PricePacket), 0u);
        EXPECT_TRUE(Has(low, " warning=6 "));
        EXPECT_EQ(SentCount(AnswerTheWarning(0), PricePacket), 1u);

        Begin("precio-bajo-no");
        drop();
        Type("1");
        Hit(Key::Enter, "enter");
        const Lines again = AnswerTheWarning(1);
        EXPECT_TRUE(Has(again, ShopDialog));
        Hit(Key::Escape, "escape");

        Begin("precio-cancelado");
        drop();
        const Lines cancelled = Do(PressAt(Gesture::Left, (0x14a + 0x17e) / 2, 0xa8, "cancel", Canvas::Hud));
        EXPECT_EQ(SentCount(cancelled, PricePacket), 0u);
        Idle();
    }

    // The own shop's step writes its corner before it reads it: the step right after opening, with nothing drawn yet,
    // finds the open button where it will be seen.
    void OwnShopFirstStep()
    {
        const auto open = [this]
        {
            Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
            ASSERT_TRUE(panels.Open(Client::Ui::InventoryPanel).HasValue());
            ASSERT_TRUE(panels.Open(Client::Ui::PersonalShopPanel).HasValue());
            Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::OwnShop), 10, 0x1c00, 1, 1, 5);
            m_world->PersonalShop().ownPrices[ShopSlot] = 1000;
            m_world->PersonalShop().ownTitle = "Arcos";
        };
        const Lines seen = FirstStep("propia-donde-se-ve", open, 318, 408, false);
        EXPECT_TRUE(Has(seen, ConfirmDialog));
        EXPECT_FALSE(Walked(seen));
    }

    // Two spaces at the start: a title the game refuses, with its message. Last: the message stays in the chat.
    void OwnShopRefusedTitle()
    {
        Begin("titulo-rechazado");
        OpenTheOwnShop();
        Do(ClickOn(PersonalShopBoxes{}.title, WindowCornerX, "title"));
        Type("  Arcos");
        const Lines refused = Do(PressAt(Gesture::Left, (0xff + 0x133) / 2, 0xa8, "ok-rechazado", Canvas::Hud));
        const Lines said = Idle();
        const std::string message(Client::Tables::TextOr(*m_data->text, BadTitleText));
        EXPECT_TRUE(Showed(refused, message) || Showed(said, message));
        EXPECT_TRUE(Has(said, " title= "));
    }

    // --- another's shop ---

    // The seller in sight and their 3F 05 with a potion at cell 10, for 1,000 zen.
    void OpenTheOthersShop()
    {
        Client::Kernel::ActorState& seller = m_world->Actors()[Seller];
        seller.alive = true;
        seller.key = SellerKey;
        // The buy and the leave packets carry the seller's name.
        constexpr std::string_view Name = "Vende";
        seller.name = {};
        std::ranges::transform(Name, seller.name.begin(), [](char letter) { return static_cast<std::byte>(letter); });
        std::vector<std::byte> list = Bytes({0xc2, 0x00, 0x43, 0x3f, 0x05, 0x01, 0x02, 0x34});
        list.resize(0x37 + 0xc);
        list[0x12] = std::byte{'A'};
        list[0x36] = std::byte{1};
        list[0x37] = std::byte{ShopSlot};
        list[0x37 + 1 + 2] = std::byte{5};
        list[0x37 + 1 + 5] = std::byte{0xe0};
        list[0x37 + 8] = std::byte{0xe8};
        list[0x37 + 9] = std::byte{0x03};
        Receive(std::move(list), false);
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
        static_cast<void>(Sent());
    }

    ScenePress Buy() const
    {
        return PressAt(Gesture::Left, WindowCornerX + 15 + 2 * 20 + 9, 110 + 20 + 9, "buy");
    }

    void Purchases()
    {
        const PersonalShopBoxes layout;
        Begin("los-lugares-del-pie");
        OpenTheOthersShop();
        Run("opened");
        for (const LayoutBox& box : {layout.open, layout.close, layout.title})
        {
            const Lines lines = Do(ClickOn(box, WindowCornerX, "nothing"));
            EXPECT_FALSE(AnySent(lines));
            EXPECT_TRUE(Has(lines, " dialog=0 "));
        }

        Begin("compra-no");
        OpenTheOthersShop();
        Run("opened");
        EXPECT_TRUE(Has(Do(Buy()), WarningDialog));
        EXPECT_FALSE(AnySent(AnswerTheWarning(1)));

        const auto answer = [](std::uint8_t result)
        {
            std::vector<std::byte> packet = Bytes({0xc1, 0x0f, 0x3f, 0x06, result, 0, 0, 0, 0, 0x05, 0, 0, 0xe0, 0});
            packet.push_back(std::byte{0x0c + 3 * 8});
            return packet;
        };
        for (const std::uint8_t result :
             {std::uint8_t{1}, std::uint8_t{6}, std::uint8_t{7}, std::uint8_t{8}, std::uint8_t{0}})
        {
            Begin(std::format("compra-respuesta-{}", result));
            OpenTheOthersShop();
            Run("opened");
            Do(Buy());
            EXPECT_EQ(SentCount(AnswerTheWarning(0), BuyPacket), 1u);
            Answered(std::format("3F06-{}", result), answer(result));
            Idle();
        }
    }

    void OthersFirstSteps()
    {
        const auto open = [this] { OpenTheOthersShop(); };
        const Lines atZero = FirstStep("otra-en-la-esquina", open, 64, 139, false);
        EXPECT_TRUE(Has(atZero, WarningDialog));
        EXPECT_FALSE(Walked(atZero));
        const Lines seen = FirstStep("otra-donde-se-ve", open, 324, 139, false);
        EXPECT_TRUE(Has(seen, " dialog=0 "));
        EXPECT_TRUE(Walked(seen));
        const Lines reopened = FirstStep("otra-reabierta", open, 324, 139, true);
        EXPECT_TRUE(Has(reopened, WarningDialog));
        const Lines missed = FirstStep("otra-reabierta-fuera", open, 64, 139, true);
        EXPECT_TRUE(Has(missed, " dialog=0 "));
    }

    Lines m_lines;
    std::string m_stretch;
};

TEST_P(TradePressTest, ThePressesDoWhatTheyDid)
{
    std::filesystem::path path;
    switch (GetParam())
    {
    case Script::Trade:
        path = DataOf("comercio", "presses.txt");
        TradeHelps();
        TradeButtons();
        TradeZen();
        TradeOks();
        TradeFromTheOther();
        // Last: their walks move the hero.
        TradeFirstSteps();
        break;
    case Script::OwnShop:
        path = DataOf("tienda-personal", "presses.txt");
        OwnShopButtons();
        OwnShopScripts();
        OwnShopPrices();
        OwnShopFirstStep();
        OwnShopRefusedTitle();
        break;
    case Script::OthersShop:
        path = DataOf("tienda-personal", "presses-otra.txt");
        Purchases();
        OthersFirstSteps();
        break;
    }
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(path, Client::Tests::JoinedAsRecorded(path, m_lines), PressesHeader))
        ADD_FAILURE() << differ;
}

INSTANTIATE_TEST_SUITE_P(Windows, TradePressTest,
                         ::testing::Values(Script::Trade, Script::OwnShop, Script::OthersShop));
} // namespace

// ------------------------------------------------------------------------------------------------------------------
// The trade's document in the frame (shop Task 10)

namespace
{
class TradeDocumentTest : public Client::Tests::ShopGuiScene
{
protected:
    void OpenAndDraw()
    {
        OpenByPacket(ShopPiece::Trade);
        static_cast<void>(Sent());
        Run("opened");
    }

    // The left button down and up on (x, y) of the Right canvas; the lines of those two frames.
    Lines Press(int x, int y)
    {
        Lines lines = Play(PressAt(Gesture::Left, x, y, "press"));
        const Lines away = Play(Away());
        lines.insert(lines.end(), away.begin(), away.end());
        return lines;
    }
};

// Drawn at its turn: after the inventory and before the personal shop, the next window.
TEST_F(TradeDocumentTest, TheTradeIsDrawnAtItsTurn)
{
    OpenAndDraw();
    std::vector<std::pair<std::string_view, std::size_t>> shown;
    Client::Session::RuntimeStates& states = m_world->States();
    states.inventoryPorts.show = [this, &shown, show = states.inventoryPorts.show](
                                     Client::Hud::InventoryLayer layer, const Client::Hud::InventoryView& view)
    {
        if (layer == Client::Hud::InventoryLayer::Window)
            shown.emplace_back("inventory", m_guiPoints.size());
        show(layer, view);
    };
    states.tradePorts.show = [this, &shown, show = states.tradePorts.show](const Client::Hud::TradeView& view)
    {
        shown.emplace_back("trade", m_guiPoints.size());
        return show(view);
    };
    WindowSeam next(*m_world, Client::Ui::PersonalShopPanel,
                    [this, &shown]
                    {
                        shown.emplace_back("next", m_guiPoints.size());
                        return BatchHandOff{};
                    });

    Run("turn");

    ASSERT_GE(shown.size(), 3u);
    EXPECT_EQ(shown[0].first, "inventory");
    EXPECT_EQ(shown[1].first, "trade");
    EXPECT_EQ(shown[2].first, "next");
    ASSERT_LT(shown[1].second, m_guiPoints.size());
    EXPECT_TRUE(m_guiPoints[shown[1].second].drew);
    EXPECT_GT(m_guiPoints[shown[1].second].vertices, 6u * 64u);
    EXPECT_EQ(shown[1].second + 1, shown[2].second);
}

// The skin `movida` has the own grid 10 lower (280), the other's 8 to the right (23) and the OK 20 to the left (77):
// the pick-up, the numbers and the click go with them.
class MovedTradeTest : public TradeDocumentTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

TEST_F(MovedTradeTest, AMovedTradeMovesBothGridsAndTheOk)
{
    OpenAndDraw();
    Client::Kernel::TradeLayout moved;
    moved.ownGrid.top = 280;
    moved.otherGrid.left = 23;
    moved.ok.left = 77;
    EXPECT_EQ(m_world->Hud().tradeLayout, moved);

    EXPECT_EQ(SentCount(Press(WindowCornerX + 97 + 20, 402), OkPacket), 0u) << "where the OK was";
    EXPECT_EQ(SentCount(Press(WindowCornerX + 77 + 4, 402), OkPacket), 1u);
}

TEST_F(MovedTradeTest, AMovedOthersGridMovesItsNumber)
{
    OpenAndDraw();
    Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::TradeOther), 0, 0x1c00, 1, 1, 5);
    std::vector<Client::Hud::GridNumber> numbers;
    auto& port = m_world->States().gridNumbersPorts.show;
    port = [&numbers, show = port](const Client::Hud::GridNumbersView& view)
    {
        numbers = view.numbers;
        show(view);
    };
    Run("numbers");
    const int top = Client::Kernel::TradeLayout{}.otherGrid.top;
    EXPECT_EQ(numbers,
              (std::vector<Client::Hud::GridNumber>{{.left = WindowCornerX + 23 + 13, .top = top, .value = 5}}));
}

TEST_F(MovedTradeTest, AMovedOwnGridMovesItsPickUpAndItsNumber)
{
    OpenAndDraw();
    Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::TradeOwn), 0, 0x1c00, 1, 1, 5);
    std::vector<Client::Hud::GridNumber> numbers;
    auto& port = m_world->States().gridNumbersPorts.show;
    port = [&numbers, show = port](const Client::Hud::GridNumbersView& view)
    {
        numbers = view.numbers;
        show(view);
    };
    Run("numbers");
    EXPECT_EQ(numbers,
              (std::vector<Client::Hud::GridNumber>{{.left = WindowCornerX + 15 + 13, .top = 280, .value = 5}}));

    Press(WindowCornerX + 15 + 9, 275);
    EXPECT_EQ(m_world->Cursor().count, 0) << "the original's first row";
    Press(WindowCornerX + 15 + 9, 280 + 9);
    EXPECT_EQ(m_world->Cursor().count, 1) << "the moved grid's first row";
}

// The skin `movida` has "open" and "close" swapped and the shop's title 10 lower: the clicks go with them.
class MovedPersonalShopTest : public MovedTradeTest
{
protected:
    void OpenAndDrawTheOwnShop(bool open)
    {
        Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
        ASSERT_TRUE(panels.Open(Client::Ui::InventoryPanel).HasValue());
        ASSERT_TRUE(panels.Open(Client::Ui::PersonalShopPanel).HasValue());
        m_world->PersonalShop().ownOpen = open ? 1 : 0;
        static_cast<void>(Sent());
        for (int frame = 0; frame < 30; ++frame)
            Run("settle");
    }

    // The middle of `box`, counted from the window's corner.
    Lines PressOn(const LayoutBox& box)
    {
        return Press(WindowCornerX + box.left + box.width / 2, box.top + box.height / 2);
    }
};

TEST_F(MovedPersonalShopTest, SwappedButtonsSwapTheirClicks)
{
    ASSERT_NO_FATAL_FAILURE(OpenAndDrawTheOwnShop(true));
    Client::Kernel::PersonalShopLayout moved;
    std::swap(moved.open.left, moved.close.left);
    moved.title.top = 75;
    EXPECT_EQ(m_world->PersonalShop().layout, moved);

    // Where "open" was, now "close" stands.
    EXPECT_EQ(SentCount(PressOn(PersonalShopBoxes{}.open), CloseShopPacket), 1u);
    // Where "close" was, now "open" (apply) stands: with an item, its price and a title it sends the shop, whose window
    // closes with it.
    Client::Kernel::PersonalShopState& shops = m_world->PersonalShop();
    Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::OwnShop), 10, 0x1c00, 1, 1, 5);
    shops.ownPrices[ShopSlot] = 1000;
    shops.ownTitle = "Arcos";
    const Lines applied = PressOn(PersonalShopBoxes{}.close);
    EXPECT_EQ(SentCount(applied, OpenShopPacket), 1u);
    EXPECT_EQ(SentCount(applied, CloseShopPacket), 0u);
}

TEST_F(MovedPersonalShopTest, AMovedTitleMovesItsClick)
{
    ASSERT_NO_FATAL_FAILURE(OpenAndDrawTheOwnShop(false));

    Press(WindowCornerX + 30, 65 + 4);
    EXPECT_NE(m_world->Dialogs().current, 0x91) << "the original's first rows";
    Press(WindowCornerX + 30, 75 + 20);
    EXPECT_EQ(m_world->Dialogs().current, 0x91) << "the moved box";
}

TEST_F(TradeDocumentTest, LeavingTheSceneClearsThePortsAndKeepsThePlaces)
{
    OpenAndDraw();
    Client::Session::RuntimeStates& states = m_world->States();
    ASSERT_TRUE(static_cast<bool>(states.tradePorts.show));
    ASSERT_TRUE(static_cast<bool>(states.personalShopPorts.show));
    ASSERT_TRUE(static_cast<bool>(states.npcWindows.ports.showShop));
    ASSERT_TRUE(static_cast<bool>(states.chaosMix.ports.show));
    ASSERT_TRUE(static_cast<bool>(states.keypadPorts.show));
    ASSERT_TRUE(static_cast<bool>(states.npcWindows.trainerPorts.showSmall));
    ASSERT_TRUE(static_cast<bool>(states.npcWindows.trainerPorts.showBox));
    Client::Kernel::NpcWindowLayouts& layouts = m_world->GameUi().npcLayouts;
    m_world->Hud().tradeLayout.ok.left = 1;
    m_world->PersonalShop().layout.open.left = 1;
    layouts.shop.buy.left = 1;
    layouts.vault.deposit.left = 1;
    layouts.agreement.window.left = 1;

    m_scene->Leave();

    EXPECT_FALSE(static_cast<bool>(states.tradePorts.show));
    EXPECT_FALSE(static_cast<bool>(states.personalShopPorts.show));
    EXPECT_FALSE(static_cast<bool>(states.chaosMix.ports.show));
    EXPECT_FALSE(static_cast<bool>(states.keypadPorts.show));
    EXPECT_FALSE(static_cast<bool>(states.npcWindows.trainerPorts.showSmall));
    EXPECT_FALSE(static_cast<bool>(states.npcWindows.trainerPorts.showBox));
    // As the corners the same draws wrote: the next show writes both again.
    EXPECT_EQ(m_world->Hud().tradeLayout.ok.left, 1);
    EXPECT_EQ(m_world->PersonalShop().layout.open.left, 1);
    EXPECT_EQ(layouts.shop.buy.left, 1);
    EXPECT_EQ(layouts.vault.deposit.left, 1);
    EXPECT_EQ(layouts.agreement.window.left, 1);
}
} // namespace

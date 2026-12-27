#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Items/InventoryMoves.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowState.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteVertex.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Warehouse/KeypadView.h"
#include "Warehouse/WarehouseKeypad.h"
#include "Render/TextureSlot.h"
#include "support/GuiAudit.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/KeypadScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/ShopScenes.h"
#include "support/WindowPresses.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The warehouse keypad as its ported drawing and step have it (shop Task 12, data/shop/teclado/).
namespace
{
using Client::Kernel::LayoutBox;
using Client::Render::Canvas;
using Client::Tests::AnySent;
using Client::Tests::BatchHandOff;
using Client::Tests::CancelKey;
using Client::Tests::DrawnVertex;
using Client::Tests::DrawTheKeypadState;
using Client::Tests::EdgesOf;
using Client::Tests::EraseKey;
using Client::Tests::Gesture;
using Client::Tests::Has;
using Client::Tests::KeyBoxes;
using Client::Tests::KeyName;
using Client::Tests::KeypadDrawing;
using Client::Tests::KeypadState;
using Client::Tests::KeypadStates;
using Client::Tests::Lines;
using Client::Tests::MiddleOfKey;
using Client::Tests::OkKey;
using Client::Tests::PressAt;
using Client::Tests::RecordedCase;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Tests::Spot;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / "teclado" / name;
}

constexpr std::string_view HandOffHeader =
    "shop Task 12: the batch at the keypad's draw. \"in <state>\" and \"out <state>\" are its entry and exit in the\n"
    "recording's scene; \"in frame teclado\" and \"out frame teclado\" the ones of a real GuiScene frame.";

class KeypadRecordingTest : public Client::Tests::GoldenDataTest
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

    Client::Tables::GameData m_data;
};

// What a line of after.txt leaves but its texts and their styles.
[[nodiscard]] std::string WhatIsLeft(const std::string& after)
{
    return Client::Tests::WithoutTheTexts(after.substr(0, after.find(" styles=")));
}

// The keypad is drawn by its document: quads.txt is what the ported one drew, which its pixel test reads, and here only
// what each draw leaves is compared (the texts are the view test's).
TEST_F(KeypadRecordingTest, TheKeypadLeavesWhatWasRecorded)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    const std::vector<std::string> after = Client::Tests::ReadLines(DataOf("after.txt"));
    const std::vector<KeypadState> states = KeypadStates();
    ASSERT_EQ(quads.size(), states.size() * Screens.size());
    ASSERT_EQ(after.size(), quads.size());
    std::size_t at = 0;
    for (const KeypadState& state : states)
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            const KeypadDrawing drawing = DrawTheKeypadState(m_data, state, screen);
            EXPECT_TRUE(drawing.vertices.empty()) << state.name;
            EXPECT_EQ(drawing.out, quads[at].handOff) << state.name;
            EXPECT_EQ(WhatIsLeft(std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after)),
                      WhatIsLeft(after[at]))
                << state.name;
            ++at;
        }
    }
}

TEST_F(KeypadRecordingTest, EveryStateDiffersFromItsTwin)
{
    const std::vector<KeypadState> states = KeypadStates();
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    const std::vector<std::string> after = Client::Tests::ReadLines(DataOf("after.txt"));
    std::vector<std::vector<KeypadDrawing>> drawings;
    std::size_t at = 0;
    for (const KeypadState& state : states)
    {
        std::vector<KeypadDrawing>& ofState = drawings.emplace_back();
        for (const Client::Core::PixelSize screen : Screens)
        {
            KeypadDrawing& drawing = ofState.emplace_back(DrawTheKeypadState(m_data, state, screen));
            // What the ported keypad drew and wrote.
            drawing.vertices = quads.at(at).vertices;
            drawing.after = after.at(at++);
        }
    }
    // What is seen: the quads (the texts are among them), the texts' fonts and colours and what the next piece gets.
    const auto looksLike = [&drawings](std::size_t one, std::size_t other)
    {
        for (std::size_t size = 0; size < Screens.size(); ++size)
        {
            const KeypadDrawing& first = drawings[one][size];
            const KeypadDrawing& second = drawings[other][size];
            const auto styles = [](const std::string& line) { return line.substr(line.find(" styles=")); };
            if (first.vertices != second.vertices || first.out != second.out ||
                styles(first.after) != styles(second.after))
                return false;
        }
        return true;
    };
    const auto rootOf = [](const KeypadState& state) { return state.sameAs.empty() ? state.name : state.sameAs; };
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

// The vault's lock button, from the window's corner at (260, 0).
constexpr LayoutBox LockButton{126, 390, 24, 24};
constexpr LayoutBox VaultZenButton{26, 390, 24, 24};
// Whether a frame sent anything but the hero's turn to the mouse (C1 05 18), which goes out whatever is open.
[[nodiscard]] bool SentMoreThanTurns(const Lines& lines)
{
    return std::ranges::any_of(lines,
                               [](const std::string& line)
                               {
                                   const std::string sent = Client::Tests::SentOf(line);
                                   for (std::size_t at = sent.find(" c"); at != std::string::npos;
                                        at = sent.find(" c", at + 1))
                                   {
                                       if (sent.compare(at + 1, 6, "c10518") != 0)
                                           return true;
                                   }
                                   return false;
                               });
}

constexpr std::int32_t SameDigitsDialog = 0x87;
constexpr std::int32_t WrongRepeatDialog = 0x88;

class KeypadSceneTest : public Client::Tests::ShopGuiScene
{
protected:
    // The vault open as the server opens it and its lock button pressed: the keypad in 4, or in 3 with the lock.
    void OpenByTheLockButton(bool locked)
    {
        OpenByPacket(ShopPiece::Vault);
        m_world->WarehouseLock().locked = locked ? 1 : 0;
        Run("opened");
        Play(Client::Tests::ClickOn(LockButton, Client::Tests::WindowCornerX, "lock"));
        ASSERT_EQ(m_world->GameUi().field78abb20, locked ? 3 : 4);
        static_cast<void>(Sent());
    }
};

// Lessons 3 and 17: the states enter the draw as a real frame does, and the real frame hands over what handoff.txt
// says.
class KeypadFrameTest : public KeypadSceneTest
{
protected:
    // The guild war's outcome, which the seams draw after the keypad, is not a document yet.
    Client::Tests::PortedTexts TextsOfTheScript() const override
    {
        return Client::Tests::PortedTexts::Accepted;
    }

    // The batch when the keypad's document is handed its view, whose color is the piece's before it, and when the
    // keypad returns: the batch of the next quad, which is the event outcome's frame, drawn with whatever it got.
    void TheSeamsOfTheFrame(const BatchHandOff& entry, const BatchHandOff& exit, std::vector<RecordedCase>& seams)
    {
        auto& ports = m_world->States().keypadPorts;
        const auto show = ports.show;
        ASSERT_TRUE(show);
        std::vector<BatchHandOff> seen;
        std::size_t drawn = 0;
        ports.show = [this, &show, &seen, &drawn](const Client::Warehouse::KeypadView& view)
        {
            seen.push_back(Client::Tests::HandOffOf(m_target.Sprites()));
            const auto placed = show(view);
            drawn = m_target.frames.back().events.size();
            return placed;
        };
        m_world->GuildBattle().guildWarOutcome.firstName[0] = 'A';
        Run("real-frame");
        m_world->GuildBattle().guildWarOutcome.firstName[0] = '\0';
        ports.show = show;
        ASSERT_EQ(seen.size(), 1U);
        // Only the color the keypad finds is another piece's: the recording starts in white.
        seen.front().color = Client::Render::Color{1.0f, 1.0f, 1.0f, 1.0f};
        const auto& events = m_target.frames.back().events;
        // The first quad or text after it, so that no other piece stands between the two.
        const auto next = std::find_if(events.begin() + static_cast<std::ptrdiff_t>(drawn), events.end(),
                                       [](const Client::Tests::FrameEvent& event) {
                                           return event.kind == Client::Tests::FrameEvent::Kind::Quad ||
                                                  event.kind == Client::Tests::FrameEvent::Kind::Text;
                                       });
        ASSERT_NE(next, events.end());
        ASSERT_EQ(next->kind, Client::Tests::FrameEvent::Kind::Quad);
        ASSERT_EQ(next->texture, Client::Render::TextureSlot{0xfc});
        const BatchHandOff left{
            .color = next->vertices[0].color, .blend = next->blend, .alphaTest = next->alphaTest, .texture = true};
        EXPECT_EQ(seen.front(), entry);
        EXPECT_EQ(left, exit);
        seams.push_back({.name = "in frame teclado", .screen = Screen(), .handOff = seen.front()});
        seams.push_back({.name = "out frame teclado", .screen = Screen(), .handOff = left});
    }
};

TEST_F(KeypadFrameTest, TheHandOffsAreARealFrames)
{
    std::vector<RecordedCase> seams;
    for (const KeypadState& state : KeypadStates())
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            const KeypadDrawing drawing = DrawTheKeypadState(*m_data, state, screen);
            seams.push_back({.name = "in " + state.name, .screen = screen, .handOff = drawing.in});
            seams.push_back({.name = "out " + state.name, .screen = screen, .handOff = drawing.out});
        }
    }
    const BatchHandOff entry = seams.front().handOff;
    const auto opened = std::ranges::find(seams, std::string("out teclado-modo-4"), &RecordedCase::name);
    ASSERT_NE(opened, seams.end());
    const BatchHandOff exit = opened->handOff;
    ASSERT_NO_FATAL_FAILURE(OpenByTheLockButton(false));
    for (const Client::Core::PixelSize screen : Screens)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        ASSERT_NO_FATAL_FAILURE(TheSeamsOfTheFrame(entry, exit, seams));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("handoff.txt"), seams, HandOffHeader))
        ADD_FAILURE() << differ;
}

// Stage 30: the keypad's document is drawn after the bar's, on the Hud canvas.
TEST_F(KeypadFrameTest, TheKeypadIsDrawnOverTheBar)
{
    ASSERT_NO_FATAL_FAILURE(OpenByTheLockButton(false));
    constexpr Client::Core::PixelSize Wide{1920, 1080};
    m_target.SetScreen(Wide);
    m_gui->Resize(Wide);
    auto& ports = m_world->States().keypadPorts;
    const auto show = ports.show;
    ASSERT_TRUE(show);
    std::size_t before = 0;
    std::size_t after = 0;
    ports.show = [this, &show, &before, &after](const Client::Warehouse::KeypadView& view)
    {
        before = m_target.frames.back().events.size();
        const auto placed = show(view);
        after = m_target.frames.back().events.size();
        return placed;
    };
    Run("real-frame");
    ports.show = show;

    const auto& events = m_target.frames.back().events;
    const Client::Render::CanvasTransform hud = Client::Render::ScreenLayout::For(Wide).Transform(Canvas::Hud);
    // The bar lies in the screen's bottom 48 units, under every window of the Right canvas, which ends at 433 of 480.
    // The GUI's vertices count from the screen's bottom, downwards negative.
    const auto drawsTheBar = [&hud](const Client::Tests::FrameEvent& event)
    {
        const float top = -(hud.Y(480.0f) - hud.Y(430.0f));
        return std::ranges::any_of(event.guiCommands,
                                   [top](const Client::Tests::RecordedGuiCommand& command)
                                   {
                                       return std::ranges::any_of(
                                           command.vertices, [&](const Client::Render::GuiVertex& vertex)
                                           { return vertex.position.y + command.command.translation.y > top; });
                                   });
    };
    EXPECT_TRUE(std::any_of(events.begin(), events.begin() + static_cast<std::ptrdiff_t>(before), drawsTheBar))
        << "the bar is drawn before the keypad";
    EXPECT_TRUE(std::none_of(events.begin() + static_cast<std::ptrdiff_t>(after), events.end(), drawsTheBar))
        << "nothing of the bar after the keypad";
    float left = 1.0e9f;
    for (std::size_t at = before; at < after; ++at)
    {
        for (const Client::Tests::RecordedGuiCommand& command : events.at(at).guiCommands)
        {
            for (const Client::Render::GuiVertex& vertex : command.vertices)
                left = std::min(left, vertex.position.x + command.command.translation.x);
        }
    }
    // The frame's left edge, 213, on the Hud canvas, which leaves margins on a wide screen.
    EXPECT_FLOAT_EQ(left, hud.X(213.0f));
}

// The skin `movida` has the whole keypad 40 to the left and OK and Cancel swapped: the clicks go with them, on the Hud
// canvas of a wide screen.
class MovedKeypadTest : public KeypadSceneTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }

    void OpenWide()
    {
        constexpr Client::Core::PixelSize Wide{1920, 1080};
        m_target.SetScreen(Wide);
        m_gui->Resize(Wide);
        OpenByTheLockButton(false);
        Run("placed");
    }

    void ClickOnHud(int x, int y)
    {
        Play(PressAt(Gesture::Left, x, y, "press", Canvas::Hud));
        for (int frame = 0; frame < 30; ++frame)
            Run("released");
    }

    [[nodiscard]] std::int32_t Typed() const
    {
        const auto& number = World().WarehouseLock().typedNumber;
        return static_cast<std::int32_t>(std::ranges::find(number, 0) - number.begin());
    }
};

TEST_F(MovedKeypadTest, AMovedKeyAndOkMoveTheirClicks)
{
    ASSERT_NO_FATAL_FAILURE(OpenWide());
    const Client::Kernel::KeypadLayout original;
    const Client::Kernel::KeypadLayout& placed = World().GameUi().npcLayouts.keypad;
    ASSERT_EQ(placed.keys[0].left, original.keys[0].left - 40);
    ASSERT_EQ(placed.ok.left, 303);
    ASSERT_EQ(placed.cancel.left, 225);

    // The last key of the first row stood at 383: only its moved place types.
    ClickOnHud(original.keys[4].left + 30, original.keys[4].top + 16);
    EXPECT_EQ(Typed(), 0);
    for (int key = 0; key < 4; ++key)
        ClickOnHud(original.keys[static_cast<std::size_t>(key)].left - 40 + 16, original.keys[0].top + 16);
    EXPECT_EQ(Typed(), 4);
    ASSERT_EQ(World().GameUi().field78abb20, 4);
    ClickOnHud(303 + 35, 245);
    EXPECT_NE(World().GameUi().field78abb20, 4) << "OK where the skin has it";
}

TEST_F(MovedKeypadTest, AMovedCancelMovesItsClick)
{
    ASSERT_NO_FATAL_FAILURE(OpenWide());

    ClickOnHud(343 + 35, 245);
    ASSERT_EQ(World().GameUi().field78abb20, 4) << "where Cancel was";
    ClickOnHud(225 + 35, 245);
    EXPECT_EQ(World().GameUi().field78abb20, 0);
}

constexpr std::string_view PressesHeader =
    "shop Task 12: each frame of the presses on the warehouse keypad (test_chaos_family_scenes.cpp) at 1920 x 1080,\n"
    "the keypad's on the Hud canvas, recorded from the ported keypad: the state after the step, the rand() after the\n"
    "draw with the texts it drew, the packets the GameServer got, ShopProbe, the held key and the lock.";

class KeypadPressTest : public KeypadSceneTest
{
protected:
    [[nodiscard]] static Client::Tests::Probe Probe()
    {
        return [](const Client::Tests::GuiScene& scene)
        {
            return std::format("{} pressed={} locked={}", Client::Tests::ShopProbe(scene),
                               scene.World().States().npcWindows.keypadPressed, scene.World().WarehouseLock().locked);
        };
    }

    void Reset()
    {
        for (int frame = 0; frame < 30; ++frame)
            Run("settle");
        Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
        ASSERT_TRUE(panels.CloseAll().HasValue());
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->Cursor() = Client::Kernel::CursorItem{};
        m_world->GameUi().field78abb20 = 0;
        m_world->GameUi().mouseOnUi = 0;
        m_world->WarehouseLock().typedNumber.fill(0);
        m_world->States().npcWindows.keypadPressed = 0;
        m_world->Mouse().pendingClick = false;
        m_world->Mouse().releasedClick = false;
        m_world->Mouse().leftHeld = false;
        m_world->Inventory().ClearForInventoryReply();
        static_cast<void>(Sent());
    }

    void Begin(std::string_view stretch, bool locked = false)
    {
        m_lines.push_back(std::format("stretch {}", stretch));
        m_stretch = stretch;
        ASSERT_NO_FATAL_FAILURE(Reset());
        OpenByTheLockButton(locked);
    }

    Lines Do(const Client::Tests::ScenePress& press)
    {
        Lines lines = Play(press, Probe());
        m_lines.insert(m_lines.end(), lines.begin(), lines.end());
        return lines;
    }

    Lines Click(int x, int y, std::string note, Canvas canvas = Canvas::Hud)
    {
        return Do(PressAt(Gesture::Left, x, y, std::move(note), canvas));
    }

    Lines Hit(std::size_t key)
    {
        const Client::Ui::Point middle = MiddleOfKey(key);
        return Click(middle.x, middle.y, KeyName(key));
    }

    // The key that shows `digit` in the shuffled keypad.
    [[nodiscard]] std::size_t KeyOf(int digit) const
    {
        const auto& keypad = m_world->WarehouseLock().keypad;
        return static_cast<std::size_t>(std::ranges::find(keypad, digit) - keypad.begin());
    }

    void Type(std::string_view digits)
    {
        for (const char digit : digits)
            Hit(KeyOf(digit - '0'));
    }

    [[nodiscard]] std::size_t TypedLength() const
    {
        const auto& typed = m_world->WarehouseLock().typedNumber;
        return static_cast<std::size_t>(std::ranges::find(typed, std::uint8_t{0}) - typed.begin());
    }

    [[nodiscard]] std::int32_t Mode() const
    {
        return m_world->GameUi().field78abb20;
    }

    void TheEdges()
    {
        for (std::size_t key = 0; key <= CancelKey; ++key)
        {
            Begin(std::format("bordes-{}", KeyName(key)));
            // One digit for erase to take, the four the OK asks for.
            const std::string_view ready = key == OkKey ? "1234" : (key == EraseKey ? "1" : "");
            Type(ready);
            const std::size_t length = TypedLength();
            for (const Spot& spot : EdgesOf(KeyBoxes.at(key), 0))
            {
                if (spot.inside)
                    continue;
                EXPECT_FALSE(SentMoreThanTurns(Click(spot.x, spot.y, std::string(spot.name)))) << m_stretch;
                EXPECT_EQ(TypedLength(), length) << m_stretch << " " << spot.name;
                EXPECT_EQ(Mode(), 4) << m_stretch << " " << spot.name;
            }
            for (const Spot& spot : EdgesOf(KeyBoxes.at(key), 0))
            {
                if (spot.inside)
                    PressInside(key, spot);
            }
        }
    }

    // A press inside `key`'s box does the key's thing; what it did is undone for the next.
    void PressInside(std::size_t key, const Spot& spot)
    {
        SCOPED_TRACE(std::format("{} {}", m_stretch, spot.name));
        Click(spot.x, spot.y, std::string(spot.name));
        if (key == CancelKey)
        {
            EXPECT_EQ(Mode(), 0);
            Begin(std::format("{} otra-vez", m_stretch.substr(0, m_stretch.find(' '))));
        }
        else if (key == OkKey)
        {
            // A new password asks for its repeat.
            EXPECT_EQ(Mode(), 5);
            Begin(std::format("{} otra-vez", m_stretch.substr(0, m_stretch.find(' '))));
            Type("1234");
        }
        else if (key == EraseKey)
        {
            EXPECT_EQ(TypedLength(), 0U);
            Type("1");
        }
        else
        {
            EXPECT_EQ(TypedLength(), 1U);
            Hit(EraseKey);
        }
    }

    void TheScripts()
    {
        Begin("aceptar-con-pocos-digitos");
        Type("123");
        EXPECT_FALSE(SentMoreThanTurns(Hit(OkKey)));
        EXPECT_EQ(Mode(), 4);
        EXPECT_EQ(TypedLength(), 3U);

        Begin("un-quinto-digito-no-entra");
        Type("12345");
        EXPECT_EQ(TypedLength(), 4U);

        Begin("cuatro-iguales");
        Type("7777");
        EXPECT_FALSE(SentMoreThanTurns(Hit(OkKey)));
        EXPECT_EQ(m_world->Dialogs().current, SameDigitsDialog);
        EXPECT_EQ(TypedLength(), 0U);

        TheNewPassword();
        TheOtherModes();

        Begin("cancelar");
        Type("12");
        EXPECT_FALSE(SentMoreThanTurns(Hit(CancelKey)));
        EXPECT_EQ(Mode(), 0);
        EXPECT_NE(OpenPanels() & Client::Ui::WarehousePanel, 0U);
    }

    void TheNewPassword()
    {
        Begin("clave-nueva");
        Type("1234");
        EXPECT_FALSE(SentMoreThanTurns(Hit(OkKey)));
        EXPECT_EQ(Mode(), 5);
        Type("1234");
        EXPECT_FALSE(SentMoreThanTurns(Hit(OkKey)));
        EXPECT_EQ(Mode(), 2);
        Type("7654321");
        EXPECT_EQ(Client::Tests::SentCount(Hit(OkKey), "c1108301d20437363534333231000000"), 1U);
        EXPECT_EQ(Mode(), 0);

        Begin("repeticion-mala");
        Type("1234");
        Hit(OkKey);
        Type("4321");
        EXPECT_FALSE(SentMoreThanTurns(Hit(OkKey)));
        EXPECT_EQ(m_world->Dialogs().current, WrongRepeatDialog);
    }

    void TheOtherModes()
    {
        Begin("quitar-la-clave", true);
        Type("7654321");
        EXPECT_EQ(Client::Tests::SentCount(Hit(OkKey), "c1108302000037363534333231000000"), 1U);
        EXPECT_EQ(Mode(), 0);

        // The unlock of an item's withdrawal writes the mode 1 (Items/InventoryMoves.cpp); the OK sends the password
        // with the first ten bytes of the chat's buffer as the number (Q-C924).
        Begin("desbloqueo", true);
        m_world->GameUi().field78abb20 = 1;
        constexpr std::string_view Said = "hola a todos";
        std::ranges::copy(Said, m_world->ChatInput().messageBuffer.begin());
        Type("1234");
        // "hola a tod" after the type 0 and the password 1234.
        EXPECT_EQ(Client::Tests::SentCount(Hit(OkKey), "c1108300d204686f6c61206120746f64"), 1U);
        EXPECT_EQ(Mode(), 0);

        // The mode 6 is the yes of the NPC's warning (Npc/NpcWindowSteps.cpp); it closes everything (Q-C925).
        Begin("numero-personal", true);
        m_world->GameUi().field78abb20 = 6;
        Type("7654321");
        const Lines sent = Hit(OkKey);
        EXPECT_EQ(Client::Tests::SentCount(sent, "c10d9937363534333231000000"), 1U);
        EXPECT_EQ(Client::Tests::SentCount(sent, "c10331"), 1U);
        EXPECT_EQ(OpenPanels(), 0U);
    }

    // A press that the keypad takes: nothing sent, nothing picked up and no window closed or opened.
    void ThePressesBeside()
    {
        Begin("fuera-y-en-las-otras-ventanas");
        Client::Tests::PutInventoryItem(*m_world, 0, 0x1c00, 1, 1, 3);
        const std::uint32_t open = OpenPanels();
        const auto nothing = [this, open](const Lines& lines, std::string_view what)
        {
            EXPECT_FALSE(SentMoreThanTurns(lines)) << what;
            EXPECT_EQ(OpenPanels(), open) << what;
            EXPECT_EQ(m_world->Cursor().count, 0) << what;
            EXPECT_EQ(Mode(), 4) << what;
            EXPECT_TRUE(Has(lines, " dialog=0 ")) << what;
        };
        nothing(Click(100, 100, "fuera"), "outside");
        nothing(Click(Client::Tests::InventoryCornerX + 24, 209, "el-objeto", Canvas::Right), "the inventory's item");
        nothing(Do(Client::Tests::ClickOn(LockButton, Client::Tests::WindowCornerX, "candado")), "the vault's lock");
        nothing(Do(Client::Tests::ClickOn(VaultZenButton, Client::Tests::WindowCornerX, "guardar-zen")),
                "the vault's deposit");
        nothing(Click(Client::Tests::InventoryCornerX + 37, 407, "la-cruz", Canvas::Right), "the inventory's cross");
    }

    Lines m_lines;
    std::string m_stretch;
};

TEST_F(KeypadPressTest, ThePressesDoWhatTheyDid)
{
    TheScripts();
    ThePressesBeside();
    TheEdges();
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("presses.txt"), m_lines, PressesHeader))
        ADD_FAILURE() << differ;
}
} // namespace

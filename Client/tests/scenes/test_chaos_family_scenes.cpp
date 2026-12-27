#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Items/InventoryMoves.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowState.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Warehouse/WarehouseKeypad.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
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
#include <functional>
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
using Client::Tests::DrawnVertex;
using Client::Tests::EdgesOf;
using Client::Tests::Gesture;
using Client::Tests::Has;
using Client::Tests::Lines;
using Client::Tests::PressAt;
using Client::Tests::RecordedCase;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Tests::Spot;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

// The original's click boxes, on the Hud canvas, written here and not read from the layout: the keys 0 to 9, erase,
// OK and cancel. The keys are drawn 4 units lower than they are clicked in the first row and 2 in the second (Q-C923).
constexpr std::array<LayoutBox, 13> KeyBoxes{{{223, 150, 32, 32},
                                              {263, 150, 32, 32},
                                              {303, 150, 32, 32},
                                              {343, 150, 32, 32},
                                              {383, 150, 32, 32},
                                              {223, 190, 32, 32},
                                              {263, 190, 32, 32},
                                              {303, 190, 32, 32},
                                              {343, 190, 32, 32},
                                              {383, 190, 32, 32},
                                              {223, 230, 32, 32},
                                              {265, 235, 70, 21},
                                              {343, 235, 70, 21}}};
constexpr std::size_t EraseKey = 10;
constexpr std::size_t OkKey = 11;
constexpr std::size_t CancelKey = 12;

[[nodiscard]] std::string KeyName(std::size_t key)
{
    if (key == EraseKey)
        return "borrar";
    if (key == OkKey)
        return "aceptar";
    if (key == CancelKey)
        return "cancelar";
    return std::format("tecla-{}", key);
}

[[nodiscard]] Client::Ui::Point MiddleOfKey(std::size_t key)
{
    const LayoutBox& box = KeyBoxes.at(key);
    return {box.left + box.width / 2, box.top + box.height / 2};
}

std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / "teclado" / name;
}

struct KeypadState
{
    std::string name;
    std::function<void(ShopScene&)> setUp;
    // The state it must equal, when the code cannot tell them apart.
    std::string sameAs{};
};

// 0x5e7aa0 as Npc::OpenTheKeypad does it, which libGame does not export: the exported shuffle, nothing typed, the mode.
void Open(ShopScene& scene, std::int32_t mode)
{
    Client::Items::ShuffleTheKeypad(scene.random, scene.world.WarehouseLock().keypad);
    scene.world.WarehouseLock().typedNumber.fill(0);
    scene.world.GameUi().field78abb20 = mode;
}

[[nodiscard]] std::function<void(ShopScene&)> InMode(std::int32_t mode)
{
    return [mode](ShopScene& scene) { Open(scene, mode); };
}

// With `length` digits typed. No opener types them, and the keys stop at the mode's 4 or 7.
[[nodiscard]] std::function<void(ShopScene&)> Typed(std::int32_t mode, std::size_t length)
{
    return [mode, length](ShopScene& scene)
    {
        Open(scene, mode);
        std::fill_n(scene.world.WarehouseLock().typedNumber.begin(), length, std::uint8_t{'1'});
    };
}

// The mouse at `spot` in mode 1, with the key held or not (0x78abb3a, which the step writes).
[[nodiscard]] std::function<void(ShopScene&)> Pointing(Client::Ui::Point spot, bool pressed)
{
    return [spot, pressed](ShopScene& scene)
    {
        Open(scene, 1);
        scene.mouse = spot;
        scene.world.States().npcWindows.keypadPressed = pressed ? 1 : 0;
    };
}

[[nodiscard]] std::vector<KeypadState> KeypadStates()
{
    std::vector<KeypadState> states{{.name = "teclado-cerrado", .setUp = [](ShopScene&) {}}};
    for (std::int32_t mode = 1; mode <= 6; ++mode)
        states.push_back({.name = std::format("teclado-modo-{}", mode),
                          .setUp = InMode(mode),
                          // 6 has the title of 2 and asks for the personal number as 2 does.
                          .sameAs = mode == 6 ? "teclado-modo-2" : ""});
    for (const std::size_t length : {1U, 4U, 10U})
        states.push_back({.name = std::format("teclado-escrito-{}", length), .setUp = Typed(1, length)});
    states.push_back({.name = "teclado-personal-escrito-4", .setUp = Typed(2, 4)});
    for (const std::size_t key : {0U, 4U, 5U, 9U, 10U, 11U, 12U})
    {
        const std::string hovered = std::format("teclado-encima-{}", KeyName(key));
        states.push_back({.name = hovered, .setUp = Pointing(MiddleOfKey(key), false)});
        // The OK and the cancel have no pressed art.
        states.push_back({.name = std::format("teclado-apretada-{}", KeyName(key)),
                          .setUp = Pointing(MiddleOfKey(key), true),
                          .sameAs = key >= OkKey ? hovered : ""});
    }
    // 4 units above the art of the first row, which is at 154: the key is lit (Q-C923).
    states.push_back({.name = "teclado-encima-sobre-el-arte",
                      .setUp = Pointing({MiddleOfKey(0).x, 150}, false),
                      .sameAs = "teclado-encima-tecla-0"});
    states.push_back({.name = "teclado-un-renglon-mas-arriba",
                      .setUp = Pointing({MiddleOfKey(0).x, 149}, false),
                      .sameAs = "teclado-modo-1"});
    states.push_back({.name = "teclado-apretada-fuera", .setUp = Pointing({}, true), .sameAs = "teclado-modo-1"});
    return states;
}

struct KeypadDrawing
{
    std::vector<DrawnVertex> vertices;
    BatchHandOff in{};
    BatchHandOff out{};
    std::string after;
};

// Stage 30 over the state, on the Hud canvas, from the batch a real frame hands to it: white, Alpha and the alpha test
// (KeypadFrameTest pins it).
[[nodiscard]] KeypadDrawing DrawTheState(const Client::Tables::GameData& data, const KeypadState& state,
                                         Client::Core::PixelSize screen)
{
    ShopScene scene(data, screen);
    scene.sprites.SetColor(Client::Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    state.setUp(scene);
    Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
    KeypadDrawing drawing;
    drawing.in = Client::Tests::HandOffOf(scene.sprites);
    const auto drawn = Client::Warehouse::DrawTheKeypad(context, scene.world.States().npcWindows);
    EXPECT_TRUE(drawn.HasValue()) << state.name << ": " << drawn.Error();
    drawing.out = Client::Tests::HandOffOf(scene.sprites);
    drawing.vertices =
        Client::Tests::VerticesOf(scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                  { return Client::Tests::InventoryTextureName(scene.store, slot); });
    const auto& typed = scene.world.WarehouseLock().typedNumber;
    drawing.after =
        std::format("{} keypad={} typed={} pressed={} styles={}", Client::Tests::AfterOf(scene, "-"),
                    scene.world.GameUi().field78abb20, std::ranges::find(typed, std::uint8_t{0}) - typed.begin(),
                    scene.world.States().npcWindows.keypadPressed, scene.noted.Styles());
    return drawing;
}

constexpr std::string_view QuadsHeader =
    "shop Task 12: the warehouse keypad's quads (0x5e9b10, the Hud canvas) with each state's exit of the batch.";
constexpr std::string_view AfterHeader =
    "shop Task 12: what each state of the keypad leaves after its draw: rand(), the DC, the corners, the mouse, the\n"
    "texts in hex with their fonts and colours, and the keypad's mode, typed length and held key.";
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

TEST_F(KeypadRecordingTest, TheKeypadDrawsAndLeavesWhatWasRecorded)
{
    std::vector<RecordedCase> quads;
    std::vector<std::string> after;
    for (const KeypadState& state : KeypadStates())
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            const KeypadDrawing drawing = DrawTheState(m_data, state, screen);
            EXPECT_EQ(drawing.vertices.empty(), state.name == "teclado-cerrado") << state.name;
            quads.push_back(
                {.name = state.name, .screen = screen, .vertices = drawing.vertices, .handOff = drawing.out});
            after.push_back(std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after));
        }
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("quads.txt"), quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), after, AfterHeader))
        ADD_FAILURE() << differ;
}

TEST_F(KeypadRecordingTest, EveryStateDiffersFromItsTwin)
{
    const std::vector<KeypadState> states = KeypadStates();
    std::vector<std::vector<KeypadDrawing>> drawings;
    for (const KeypadState& state : states)
    {
        std::vector<KeypadDrawing>& ofState = drawings.emplace_back();
        for (const Client::Core::PixelSize screen : Screens)
            ofState.push_back(DrawTheState(m_data, state, screen));
    }
    // What is seen: the quads (the texts are among them), the texts' fonts and colours and what the next piece gets.
    const auto looksLike = [&drawings](std::size_t one, std::size_t other)
    {
        for (std::size_t size = 0; size < Screens.size(); ++size)
        {
            const KeypadDrawing& first = drawings[one][size];
            const KeypadDrawing& second = drawings[other][size];
            const auto styles = [](const std::string& after) { return after.substr(after.find(" styles=")); };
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
    void TheSeamsOfTheFrame(const BatchHandOff& entry, const BatchHandOff& exit, std::vector<RecordedCase>& seams)
    {
        const auto& events = m_target.frames.back().events;
        // The keypad's first quad is its frame's top edge (slot 0xfc) and the last its cancel button (0xf3).
        const auto isSlot = [](std::uint16_t slot)
        {
            return [slot](const Client::Tests::FrameEvent& event) {
                return event.kind == Client::Tests::FrameEvent::Kind::Quad &&
                       event.texture == Client::Render::TextureSlot{slot};
            };
        };
        const auto first = std::ranges::find_if(events, isSlot(0xfc));
        const auto last = std::ranges::find_if(events, isSlot(0xf3));
        ASSERT_NE(first, events.end());
        ASSERT_NE(last, events.end());
        // The keypad's draw ends with its last button and changes nothing of the batch after it, so that quad says how
        // the batch is left.
        const auto handOffOf = [](const Client::Tests::FrameEvent& quad)
        {
            return BatchHandOff{
                .color = quad.vertices[0].color, .blend = quad.blend, .alphaTest = quad.alphaTest, .texture = true};
        };
        EXPECT_EQ(handOffOf(*first), entry);
        EXPECT_EQ(handOffOf(*last), exit);
        seams.push_back({.name = "in frame teclado", .screen = Screen(), .handOff = handOffOf(*first)});
        seams.push_back({.name = "out frame teclado", .screen = Screen(), .handOff = handOffOf(*last)});
    }
};

TEST_F(KeypadFrameTest, TheHandOffsAreARealFrames)
{
    std::vector<RecordedCase> seams;
    for (const KeypadState& state : KeypadStates())
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            const KeypadDrawing drawing = DrawTheState(*m_data, state, screen);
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
        Run("real-frame");
        ASSERT_NO_FATAL_FAILURE(TheSeamsOfTheFrame(entry, exit, seams));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("handoff.txt"), seams, HandOffHeader))
        ADD_FAILURE() << differ;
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

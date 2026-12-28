#include "Network/Xor32Packet.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/MouseState.h"
#include "Warehouse/KeypadView.h"
#include "Warehouse/WarehouseKeypad.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Network/Delivery.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Render/SpriteBatch.h"
#include "Kernel/ActorState.h"
#include "Ui/FramePaint.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Items/InventoryMoves.h"
#include "Npc/NpcWindowState.h"
#include "Npc/NpcWindows.h"
#include "Kernel/WarehouseLock.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"
#include "support/Bytes.h"
#include "support/NpcStates.h"
#include "support/RecordingTextDrawer.h"
#include "support/RegisteredPanel.h"
#include "support/SameBytes.h"
#include "support/SceneDataFiles.h"
#include "Render/SpriteVertex.h"
#include "Ui/ChatInput.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The warehouse password box (CL9 milestone 6, phase 3; 06 § Los dibujos de las ventanas de los NPC and 04 § Las
// ventanas de los NPC): what is under the mouse (0x5e7b50), the step (0x5e7bf0, with the 83 and the 99 byte by byte
// and their rand()) and the drawing (0x5e9b10), in 640 × 480. The texts, the numbers and the chat are made up and the
// texts measure 6 columns per letter. Each test runs in Lorencia, Devias and Noria.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Network::Delivery;
using Client::Network::Xor32Decode;
using Client::Render::SpriteBatch;
using Client::Tests::Bytes;
using Client::Tests::SameBytes;
using Client::Ui::GameHudContext;
using Client::Warehouse::KeyLook;
using Client::Warehouse::KeypadKeyAt;
using Client::Warehouse::KeypadView;
using Client::Warehouse::KeyView;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::uint32_t Seed = 0x2b7e1516u;
constexpr std::int32_t Lorencia = 0;
constexpr std::int32_t Devias = 2;
constexpr std::int32_t Noria = 3;
// The padding's rand() and the serial's of a C1 in C3; 0x657a90's trade (0x20) and shop (0x10000) queries.
constexpr std::uint32_t C3 = 2;
constexpr std::uint32_t CloseAllRandoms = 2;
constexpr int EraseKey = 10;
constexpr int OkKey = 11;
constexpr int CancelKey = 12;

CrtRandom Advanced(CrtRandom random, std::uint32_t count)
{
    random.Discard(count);
    return random;
}

std::map<std::size_t, std::string> KeypadTexts()
{
    return {{690, "Clave"},   {691, "Cambiar"}, {692, "Quitar"},   {693, "Nueva"},
            {694, "Repetir"}, {695, "Cuatro"},  {696, "Otra vez"}, {697, "Siete"}};
}

class WarehouseKeypadTest : public ::testing::TestWithParam<std::int32_t>
{
protected:
    WarehouseKeypadTest() : m_world(std::make_unique<WorldState>()), m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        m_world->CurrentMap() = Client::Maps::MapId{GetParam()};
        // A made-up shuffled keypad.
        m_world->WarehouseLock().keypad = {7, 3, 9, 0, 5, 1, 8, 2, 6, 4};
    }

    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }

    Client::Core::Expected<void, std::string> Draw(std::int32_t x, std::int32_t y)
    {
        m_view.reset();
        const Client::Warehouse::KeypadPorts ports{.show = [this](const KeypadView& view)
                                                   {
                                                       m_view = view;
                                                       return std::optional<Client::Kernel::KeypadLayout>{};
                                                   }};
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = m_world->Hero();
        GameHudContext context{.world = *m_world,
                               .random = m_random,
                               .ownRecordDepth = m_world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = runtime.hud,
                               .crywolfSandOverlay = runtime.crywolf.sandOverlay,
                               .sound = m_sound,
                               .canvas = m_sprites.ActiveCanvas(),
                               .paint = m_paint,
                               .measure = m_text,
                               .texts = m_drawnTexts,
                               .mouse = {.x = x, .y = y}};
        auto drawn = Client::Warehouse::DrawTheKeypad(context, m_world->States().npcWindows, &ports);
        m_paint = context.paint;
        return drawn;
    }

    // The view of the last draw.
    [[nodiscard]] const KeypadView& View() const
    {
        EXPECT_TRUE(m_view.has_value());
        static const KeypadView None{};
        return m_view ? *m_view : None;
    }

    void Type(std::string_view digits)
    {
        m_world->WarehouseLock().typedNumber.fill(0);
        for (std::size_t i = 0; i < digits.size(); ++i)
            m_world->WarehouseLock().typedNumber[i] = static_cast<std::uint8_t>(digits[i]);
    }

    // 0x5e7bf0 with the mouse at (x, y), with the NPC windows' wiring as the UI step lends it.
    Client::Core::Expected<bool, std::string> Step(std::int32_t x, std::int32_t y)
    {
        const auto send = [this](Client::Protocol::Outgoing packet)
        {
            m_sent.push_back(std::move(packet));
            return Client::Core::Expected<void, std::string>{};
        };
        Client::Tests::RegisteredPanel<Client::Npc::NpcPanels> npcs(*m_world, Client::Tests::NpcStatesOf(*m_world),
                                                                    m_random, Client::Items::InventoryServices{}, send);
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        const Client::Ui::GameUiContext context{
            .world = *m_world, .random = m_random, .input = m_input, .mouseX = x, .mouseY = y, .sendNpcWindow = send};
        return Client::Warehouse::StepTheKeypad(context, panels, m_world->States().npcWindows);
    }

    // The click on key `key` (0 to 12), inside what 0x5e7b50 hits.
    Client::Core::Expected<bool, std::string> Press(int key)
    {
        Client::Kernel::LatchTheLeftButton(m_world->Mouse(), true, true);
        if (key == OkKey || key == CancelKey)
            return Step(0x109 + 0x4e * (key - OkKey) + 5, 0xeb + 5);
        return Step((key % 5) * 40 + 0xdf + 5, (key / 5) * 40 + 0x96 + 5);
    }

    // The keys with the digits of `digits`, per the shuffled keypad.
    void PressDigits(std::string_view digits)
    {
        for (const char digit : digits)
        {
            const auto& keys = m_world->WarehouseLock().keypad;
            const auto found = std::ranges::find(keys, static_cast<std::uint16_t>(digit - '0'));
            ASSERT_NE(found, keys.end()) << digit;
            const auto pressed = Press(static_cast<int>(std::distance(keys.begin(), found)));
            ASSERT_TRUE(pressed.HasValue()) << pressed.Error();
            ASSERT_TRUE(pressed.Value());
        }
    }

    [[nodiscard]] std::string Typed()
    {
        const auto& typed = m_world->WarehouseLock().typedNumber;
        return {typed.begin(), std::ranges::find(typed, std::uint8_t{0})};
    }

    // Packet `index`'s C1 without the XOR32.
    [[nodiscard]] Client::Network::Packet Plain(std::size_t index) const
    {
        return Xor32Decode(m_sent.at(index).packet);
    }

    std::unique_ptr<WorldState> m_world;
    CrtRandom m_random{Seed};
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    Client::Ui::FramePaint m_paint{};
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(KeypadTexts());
    const Client::Tables::TextTable* m_drawnTexts = &m_texts;
    Client::Input::InputState m_input;
    std::vector<Client::Protocol::Outgoing> m_sent;
    std::optional<KeypadView> m_view{};
};

// 0x5e7b50: the eleven keys of 32 from (0xdf, 0x96) every 40, and the OK and cancel of 0x46 × 0x15 from (0x109, 0xeb)
// every 0x4e, with the top and left edges inside.
TEST_P(WarehouseKeypadTest, TheKeyUnderTheMouse)
{
    for (const auto& [x, y, key] :
         {std::tuple{0xdf, 0x96, 0}, std::tuple{0xdf + 31, 0x96 + 31, 0}, std::tuple{0xdf + 32, 0x96, -1},
          std::tuple{0xdf + 40, 0x96, 1}, std::tuple{0xdf + 160, 0x96, 4}, std::tuple{0xdf, 0x96 + 40, 5},
          std::tuple{0xdf, 0x96 + 39, -1}, std::tuple{0xdf + 160, 0xbe, 9}, std::tuple{0xdf, 0xe6, 10},
          std::tuple{0xdf + 40, 0xe6, -1}, std::tuple{0x109, 0xeb, 11}, std::tuple{0x109 + 0x45, 0xff, 11},
          std::tuple{0x109 + 0x46, 0xff, -1}, std::tuple{0x157, 0xeb, 12}, std::tuple{0x157, 0x100, -1},
          std::tuple{0x157, 0xea, -1}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        EXPECT_EQ(KeypadKeyAt(Client::Kernel::KeypadLayout{}, x, y), key);
    }
}

// 0x5e9b16..0x5e9b1d
TEST_P(WarehouseKeypadTest, ClosedItDrawsNothing)
{
    ASSERT_TRUE(Draw(0, 0).HasValue());

    EXPECT_FALSE(m_view.has_value());
}

// The ten digits of the shuffled keypad in their order, the erase key without one, and none lit.
void ExpectTheShuffledKeys(const KeypadView& view)
{
    constexpr std::array<std::string_view, 11> Digits{"7", "3", "9", "0", "5", "1", "8", "2", "6", "4", ""};
    for (std::size_t key = 0; key < view.keys.size(); ++key)
        EXPECT_EQ(view.keys[key], (KeyView{.digit = std::string(Digits[key]), .look = KeyLook::Normal})) << key;
}

// 0x5e9b23..0x5ea042 with mode 1 (the four-digit password): the two lines (690 and 695), the 52 bar centered on 320,
// the keys with their number and the OK and cancel. No rand().
TEST_P(WarehouseKeypadTest, ThePasswordModeDrawsTheFrameTheBarAndTheKeys)
{
    m_world->GameUi().field78abb20 = 1;

    ASSERT_TRUE(Draw(0, 0).HasValue());

    EXPECT_EQ(m_random.State(), Seed);
    const KeypadView& view = View();
    EXPECT_EQ(view.title, "Clave");
    EXPECT_EQ(view.prompt, "Cuatro");
    EXPECT_EQ(view.barLeft, 294.0f);
    EXPECT_EQ(view.barWidth, 52.0f);
    EXPECT_EQ(view.stars, "");
    ExpectTheShuffledKeys(view);
    EXPECT_FALSE(view.okHovered);
    EXPECT_FALSE(view.cancelHovered);
}

// 0x5e9d7b..0x5e9e12: the typed digits, a "*" per byte, from digits − _ftol(half − 320): with four digits, 4 + 294;
// with seven (modes 2, 3 and 6), the 91 bar and 7 − _ftol(−274.5) = 281.
TEST_P(WarehouseKeypadTest, TheTypedDigitsAreStars)
{
    m_world->GameUi().field78abb20 = 1;
    Type("1234");
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_EQ(View().stars, "****");
    EXPECT_EQ(View().starsLeft, 298);

    m_world->GameUi().field78abb20 = 2;
    Type("98765");
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_EQ(View().barLeft, 274.5f);
    EXPECT_EQ(View().barWidth, 91.0f);
    EXPECT_EQ(View().title, "Cambiar");
    EXPECT_EQ(View().prompt, "Siete");
    EXPECT_EQ(View().stars, "*****");
    EXPECT_EQ(View().starsLeft, 281);
}

// 0x5e9c15..0x5e9cb3: title 690 + (mode − 1) between 0 and 4, 6 with 691; prompt 697 with 2, 3 and 6, 696 with 5 and
// 695 with the others.
TEST_P(WarehouseKeypadTest, TheModeChoosesTheTitleAndThePrompt)
{
    for (const auto& [mode, title, prompt] :
         {std::tuple{1, "Clave", "Cuatro"}, std::tuple{2, "Cambiar", "Siete"}, std::tuple{3, "Quitar", "Siete"},
          std::tuple{4, "Nueva", "Cuatro"}, std::tuple{5, "Repetir", "Otra vez"}, std::tuple{6, "Cambiar", "Siete"}})
    {
        SCOPED_TRACE(mode);
        m_world->GameUi().field78abb20 = mode;
        ASSERT_TRUE(Draw(0, 0).HasValue());
        EXPECT_EQ(View().title, title);
        EXPECT_EQ(View().prompt, prompt);
    }
}

// 0x5e9e1c..0x5e9fb4: the hovered key (by 0x5e7b50, every 40 from 0x96) lights up, and pressed (0x78abb3a) goes down.
// Key 8 is drawn at y = 192 and is hit from y = 190.
TEST_P(WarehouseKeypadTest, TheKeyUnderTheMouseLightsUpAndPresses)
{
    m_world->GameUi().field78abb20 = 1;
    const int mouseX = 0xdf + 3 * 40;
    const int mouseY = 0x96 + 40;
    ASSERT_TRUE(Draw(mouseX, mouseY).HasValue());
    for (std::size_t key = 0; key < View().keys.size(); ++key)
        EXPECT_EQ(View().keys[key].look, key == 8 ? KeyLook::Hovered : KeyLook::Normal) << key;
    EXPECT_EQ(View().keys[8].digit, "6");

    States().npcWindows.keypadPressed = 1;
    ASSERT_TRUE(Draw(mouseX, mouseY).HasValue());
    for (std::size_t key = 0; key < View().keys.size(); ++key)
        EXPECT_EQ(View().keys[key].look, key == 8 ? KeyLook::Pressed : KeyLook::Normal) << key;
}

// 0x5e9ee3..0x5e9f27 and 0x5e9fee..0x5ea02a: erase lights and presses like a key; the OK and cancel light when hovered.
TEST_P(WarehouseKeypadTest, TheEraseKeyAndTheButtonsLightUp)
{
    m_world->GameUi().field78abb20 = 5;
    ASSERT_TRUE(Draw(0xdf, 0x96 + 80).HasValue());
    EXPECT_EQ(View().keys[10], (KeyView{.digit = "", .look = KeyLook::Hovered}));

    States().npcWindows.keypadPressed = 1;
    ASSERT_TRUE(Draw(0xdf, 0x96 + 80).HasValue());
    EXPECT_EQ(View().keys[10].look, KeyLook::Pressed);

    ASSERT_TRUE(Draw(0x109, 0xeb).HasValue());
    EXPECT_EQ(View().keys[10].look, KeyLook::Normal);
    EXPECT_TRUE(View().okHovered);
    EXPECT_FALSE(View().cancelHovered);
    ASSERT_TRUE(Draw(0x157, 0xff).HasValue());
    EXPECT_FALSE(View().okHovered);
    EXPECT_TRUE(View().cancelHovered);
}

TEST_P(WarehouseKeypadTest, AMissingTextStopsWithItsAddress)
{
    m_world->GameUi().field78abb20 = 3;
    m_drawnTexts = nullptr;

    const auto drawn = Draw(0, 0);

    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x5e9c63"), std::string::npos) << drawn.Error();
}

// 0x5e7c12..0x5e7c19: with the mode at 0 it returns 0 without touching the click, and 0x5ee140 goes on.
TEST_P(WarehouseKeypadTest, ClosedTheStepLetsTheClickThrough)
{
    Client::Kernel::LatchTheLeftButton(m_world->Mouse(), true, true);

    const auto stepped = Step(0xdf + 5, 0x96 + 5);

    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_FALSE(stepped.Value());
    EXPECT_TRUE(m_world->Mouse().pendingClick);
    EXPECT_TRUE(m_world->Mouse().leftHeld);
    EXPECT_EQ(States().npcWindows.keypadPressed, 0);
    EXPECT_FALSE(m_world->LastSoundId().has_value());
}

// 0x5e7c2b..0x5e7ce5 and 0x5e9aad..0x5e9ae1: the key's digit is appended with sound 0x19 up to mode 1's four; the key
// stays pressed (0x78abb3a) and the click and the button down at 0. Erase removes the last; without a click the step
// also returns 1, and the released button releases the key. No rand().
TEST_P(WarehouseKeypadTest, TheKeysTypeEraseAndPress)
{
    m_world->GameUi().field78abb20 = 1;

    PressDigits("90");
    EXPECT_EQ(Typed(), "90");
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x19});
    EXPECT_EQ(States().npcWindows.keypadPressed, 1);
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_FALSE(m_world->Mouse().leftHeld);

    PressDigits("123");
    EXPECT_EQ(Typed(), "9012");
    ASSERT_TRUE(Press(EraseKey).HasValue());
    EXPECT_EQ(Typed(), "901");
    ASSERT_TRUE(Press(EraseKey).HasValue());
    ASSERT_TRUE(Press(EraseKey).HasValue());
    ASSERT_TRUE(Press(EraseKey).HasValue());
    ASSERT_TRUE(Press(EraseKey).HasValue());
    EXPECT_EQ(Typed(), "");

    m_world->Mouse().releasedClick = true;
    const auto released = Step(0, 0);
    ASSERT_TRUE(released.HasValue()) << released.Error();
    EXPECT_TRUE(released.Value());
    EXPECT_EQ(States().npcWindows.keypadPressed, 0);
    EXPECT_EQ(m_world->GameUi().field78abb20, 1);

    // The click outside the keys also presses it and is spent.
    m_world->Mouse().releasedClick = false;
    Client::Kernel::LatchTheLeftButton(m_world->Mouse(), true, true);
    ASSERT_TRUE(Step(0, 0).HasValue());
    EXPECT_EQ(States().npcWindows.keypadPressed, 1);
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_EQ(m_random.State(), Seed);
    EXPECT_TRUE(m_sent.empty());
}

// 0x5e7cf9..0x5e7d0a and 0x5e7cea: the OK with fewer digits does nothing; cancel sets the mode to 0 and keeps the
// typed digits.
TEST_P(WarehouseKeypadTest, OkWaitsForEveryDigitAndCancelCloses)
{
    m_world->GameUi().field78abb20 = 2;
    PressDigits("123456");
    ASSERT_TRUE(Press(OkKey).HasValue());
    EXPECT_EQ(m_world->GameUi().field78abb20, 2);
    EXPECT_TRUE(m_sent.empty());

    ASSERT_TRUE(Press(CancelKey).HasValue());
    EXPECT_EQ(m_world->GameUi().field78abb20, 0);
    EXPECT_EQ(Typed(), "123456");
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x5e931c..0x5e9a88 (Q-C924): mode 1's OK sends C1 10 83 00, the atoi of the typed digits and the first ten bytes of
// the chat message buffer (0x7798bf8), with the XOR32 and in C3 (its 2 rand()), and leaves the mode at 0.
TEST_P(WarehouseKeypadTest, UnlockingSends83WithTheChatBuffer)
{
    m_world->GameUi().field78abb20 = 1;
    constexpr std::string_view Chat = "hola mundo, chau";
    std::ranges::copy(Chat, m_world->ChatInput().messageBuffer.begin());
    PressDigits("4821");
    const CrtRandom expected = Advanced(m_random, C3);

    ASSERT_TRUE(Press(OkKey).HasValue());

    EXPECT_EQ(m_random.State(), expected.State());
    EXPECT_EQ(m_world->GameUi().field78abb20, 0);
    ASSERT_EQ(m_sent.size(), 1U);
    EXPECT_EQ(m_sent[0].delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Plain(0).Bytes(), Bytes({0xc1, 0x10, 0x83, 0x00, 0xd5, 0x12, 'h', 'o', 'l', 'a', ' ', 'm',
                                                   'u', 'n', 'd', 'o'})));
    EXPECT_EQ(Typed(), "4821");
}

// 0x5e7d10..0x5e7d5b: with four digits, four equal ones empty the typed digits and open the 0x87 without closing the
// keypad; with the personal number's seven, they are not checked.
TEST_P(WarehouseKeypadTest, FourEqualDigitsOpenTheDialog)
{
    m_world->GameUi().field78abb20 = 4;
    PressDigits("5555");
    ASSERT_TRUE(Press(OkKey).HasValue());
    EXPECT_EQ(m_world->Dialogs().current, 0x87);
    EXPECT_EQ(m_world->GameUi().field78abb20, 4);
    EXPECT_EQ(Typed(), "");
    EXPECT_EQ(m_random.State(), Seed);

    m_world->Dialogs().current = 0;
    m_world->GameUi().field78abb20 = 3;
    PressDigits("5555555");
    ASSERT_TRUE(Press(OkKey).HasValue());
    EXPECT_EQ(m_world->Dialogs().current, 0);
    ASSERT_EQ(m_sent.size(), 1U);
}

// 0x5e7d80..0x5e7e8b and 0x5e7e90..0x5e854d: mode 4 stores the password (0x78aba07) and shuffles again (40 rand()) in
// 5; the same one moves its atoi to 0x78abb24 and goes on in 2 without shuffling; the personal number sends
// C1 10 83 01 with the password and the ten bytes of the typed digits, with the XOR32 and in C3.
TEST_P(WarehouseKeypadTest, SettingAPasswordSends83WithOne)
{
    m_world->GameUi().field78abb20 = 4;
    PressDigits("2580");
    CrtRandom keys = m_random;
    std::array<std::uint16_t, Client::Kernel::WarehouseKeyCount> keypad{};
    Client::Items::ShuffleTheKeypad(keys, keypad);

    ASSERT_TRUE(Press(OkKey).HasValue());
    EXPECT_EQ(m_random.State(), keys.State());
    EXPECT_EQ(m_world->WarehouseLock().keypad, keypad);
    EXPECT_EQ(m_world->GameUi().field78abb20, 5);
    EXPECT_EQ(Typed(), "");
    EXPECT_EQ(States().npcWindows.newPassword, (std::array<std::uint8_t, 4>{'2', '5', '8', '0'}));

    PressDigits("2580");
    ASSERT_TRUE(Press(OkKey).HasValue());
    EXPECT_EQ(m_random.State(), keys.State());
    EXPECT_EQ(m_world->WarehouseLock().keypad, keypad);
    EXPECT_EQ(m_world->GameUi().field78abb20, 2);
    EXPECT_EQ(States().npcWindows.warehousePassword, 2580);
    EXPECT_EQ(Typed(), "");

    PressDigits("1234567");
    const CrtRandom expected = Advanced(m_random, C3);
    ASSERT_TRUE(Press(OkKey).HasValue());
    EXPECT_EQ(m_random.State(), expected.State());
    EXPECT_EQ(m_world->GameUi().field78abb20, 0);
    ASSERT_EQ(m_sent.size(), 1U);
    EXPECT_EQ(m_sent[0].delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Plain(0).Bytes(), Bytes({0xc1, 0x10, 0x83, 0x01, 0x14, 0x0a, '1', '2', '3', '4', '5', '6',
                                                   '7', 0x00, 0x00, 0x00})));
}

// 0x5e7e7e..0x5e7e8b: a different repeated password opens the 0x88 with the keypad already closed.
TEST_P(WarehouseKeypadTest, ADifferentRepeatOpensTheDialog)
{
    m_world->GameUi().field78abb20 = 5;
    States().npcWindows.newPassword = {'2', '5', '8', '0'};
    PressDigits("2581");

    ASSERT_TRUE(Press(OkKey).HasValue());

    EXPECT_EQ(m_world->Dialogs().current, 0x88);
    EXPECT_EQ(m_world->GameUi().field78abb20, 0);
    EXPECT_EQ(States().npcWindows.warehousePassword, 0);
    EXPECT_EQ(Typed(), "2581");
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x5e8c02..0x5e931a: mode 3 (the lock) sends C1 10 83 02 with the password at 0 and the typed digits.
TEST_P(WarehouseKeypadTest, RemovingThePasswordSends83WithTwo)
{
    m_world->GameUi().field78abb20 = 3;
    States().npcWindows.warehousePassword = 2580;
    PressDigits("7654321");
    const CrtRandom expected = Advanced(m_random, C3);

    ASSERT_TRUE(Press(OkKey).HasValue());

    EXPECT_EQ(m_random.State(), expected.State());
    ASSERT_EQ(m_sent.size(), 1U);
    EXPECT_EQ(m_sent[0].delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Plain(0).Bytes(), Bytes({0xc1, 0x10, 0x83, 0x02, 0x00, 0x00, '7', '6', '5', '4', '3', '2',
                                                   '1', 0x00, 0x00, 0x00})));
}

// 0x5e8552..0x5e8bfd (Q-C925): mode 6 sends the C1 03 31 in the clear, closes everything (0x657a90: the warehouse
// sends its C1 03 82) and sends C1 0D 99 with the typed digits, with the XOR32 and in C3.
TEST_P(WarehouseKeypadTest, ThePersonalNumberClosesEverythingAndSends99)
{
    m_world->GameUi().field78abb20 = 6;
    m_world->Panels().warehouse = 1;
    m_world->Panels().inventory = 1;
    PressDigits("1112223");
    const CrtRandom expected = Advanced(m_random, CloseAllRandoms + C3);

    const auto pressed = Press(OkKey);

    ASSERT_TRUE(pressed.HasValue()) << pressed.Error();
    EXPECT_EQ(m_random.State(), expected.State());
    EXPECT_EQ(m_world->GameUi().field78abb20, 0);
    EXPECT_EQ(m_world->Panels().warehouse, 0);
    EXPECT_EQ(m_world->Panels().inventory, 0);
    ASSERT_EQ(m_sent.size(), 3U);
    EXPECT_EQ(m_sent[0].delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(m_sent[0].packet.Bytes(), Bytes({0xc1, 0x03, 0x31})));
    EXPECT_TRUE(SameBytes(m_sent[1].packet.Bytes(), Bytes({0xc1, 0x03, 0x82})));
    EXPECT_EQ(m_sent[2].delivery, Delivery::Encrypted);
    EXPECT_TRUE(
        SameBytes(Plain(2).Bytes(), Bytes({0xc1, 0x0d, 0x99, '1', '1', '1', '2', '2', '2', '3', 0x00, 0x00, 0x00})));
}

INSTANTIATE_TEST_SUITE_P(Maps, WarehouseKeypadTest, ::testing::Values(Lorencia, Devias, Noria));

// With a port the keypad draws nothing, so only its last line sets the colour the next piece gets.
TEST_P(WarehouseKeypadTest, TheKeypadLeavesWhiteWithAPort)
{
    using Client::Render::BlendMode;
    m_world->GameUi().field78abb20 = 4;
    m_paint = {.color = {0.5f, 0.25f, 0.125f, 1.0f}, .blend = BlendMode::Opaque};

    ASSERT_TRUE(Draw(0, 0).HasValue());

    EXPECT_EQ(m_paint.color, (Client::Render::Color{1.0f, 1.0f, 1.0f, 1.0f}));
    EXPECT_EQ(m_paint.blend, BlendMode::Opaque);
}

} // namespace

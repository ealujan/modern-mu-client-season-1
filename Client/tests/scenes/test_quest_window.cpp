#include "Quests/QuestWindow.h"
#include "Kernel/MouseState.h"
#include "Tables/TablesState.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Session/SessionContexts.h"
#include "Tables/ItemTable.h"
#include "Tables/QuestTable.h"
#include "Tables/DialogTable.h"
#include "Tables/TextTable.h"
#include "Tables/ItemCode.h"
#include "Input/InputState.h"
#include "Protocol/Player/OptionData.h"
#include "Protocol/Outgoing.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextStyle.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Movement/GameMovementState.h"
#include "Hud/GameUi.h"
#include "Items/ItemNames.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Kernel/WindowLayouts.h"
#include "Quests/Quests.h"
#include "Items/UiItemDrawing.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/ZenText.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "Audio/SoundId.h"
#include "support/GameHudContexts.h"
#include "support/RecordingTextDrawer.h"
#include "support/RegisteredPanel.h"
#include "support/SceneDataFiles.h"
#include "support/TableFiles.h"
#include "support/UiInput.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// The quest window (CL9 milestone 2; 06 § Las misiones, "La ventana"): the step 0x41b5a0 (0x41a9e0, 0x419bd0 and
// 0x41b170), the view its drawing 0x41ca40 (0x41ba20, 0x41b680, 0x41b810 and 0x41c600) takes (its document draws it:
// tests/gui/test_season1_quest.cpp) and the 3D 0x41b9e0, in 640 × 480. The
// quests, dialogs, texts and names are made up. Each test runs in Lorencia and in Devias: nothing in the window looks
// at the map.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Quests::FinishKind;
using Client::Quests::FinishLabelKind;
using Client::Quests::QuestView;
using Client::Render::SpriteBatch;
using Client::Render::Text::TextColors;
using Client::Ui::GameHudContext;
using Client::Ui::GameUiContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::uint32_t Seed = 0x5eed4242u;
constexpr std::int32_t Lorencia = 0;
constexpr std::int32_t Devias = 2;
// An own record closed down to 0 spends 3848 rand() (0x40b4d0); the C3 draws the padding and the serial.
constexpr int OwnRecordClose = 0xf08;
constexpr int C3Randoms = 2;
// 0x41b5bb..0x41b64c.
constexpr std::int32_t Alone = 0x1c2;
constexpr std::int32_t Beside = 0x104;
// Quest 0's scroll, the first of the quest items (group 14, index 23).
constexpr Client::Tables::ItemCode ScrollType = Client::Tables::ItemCodes::ScrollOfTheEmperor;
constexpr std::int32_t NpcType = 0xeb;
// 0x419bf7..0x419c3a with one line and three answers: the text at 93 and the answers from 111 with state 1, or from
// 0xfa with another.
constexpr std::int32_t TextRowTop = 93;
constexpr std::int32_t AnswersTopInProgress = 111;
constexpr std::int32_t AnswersTopOtherwise = 0xfa;
constexpr std::int32_t AnswersCenterX = 0x236;

std::map<std::size_t, std::string> QuestTexts()
{
    return {{198, "Zen"},           {609, "Cerrar"},          {699, "Terminar"},     {906, "Pergamino de nivel"},
            {907, "Otro de nivel"}, {927, "Cerrar (%s)"},     {930, "Sin empezar"},  {931, "En curso"},
            {932, "Terminada"},     {1002, "Cerrar ventana"}, {1140, "Misiones"},    {1141, "Pestana dos"},
            {1142, "Pestana tres"}, {1145, "Titulo dos"},     {1146, "Titulo tres"}, {868, "Cuenta %d"},
            {869, "%d de %s y %s"}, {877, "Renglon uno"},     {878, "Renglon dos"}};
}

void PutText(std::span<char> to, std::string_view value)
{
    std::ranges::copy(value, to.begin());
}

// Item.bmd with the names of the four quest items, that of a sword (type 1) and nothing else.
Client::Tables::ItemTable QuestItems()
{
    using Client::Tables::ItemRecordSize;
    std::vector<std::byte> plain(Client::Tables::ItemTableSize);
    const std::vector<std::pair<std::int32_t, std::string_view>> names{
        {0x1c17, "Pergamino"}, {0x1c18, "Hueso"}, {0x1c19, "Cuerno"}, {0x1c1a, "Pluma"}, {0x0001, "Espada"}};
    for (const auto& [type, name] : names)
    {
        const auto base = static_cast<std::size_t>(type) * ItemRecordSize;
        for (std::size_t i = 0; i < name.size(); ++i)
            plain[base + i] = static_cast<std::byte>(name[i]);
    }
    const std::vector<std::byte> encrypted = Client::Tests::EncryptRecords(std::move(plain), ItemRecordSize);
    return Client::Tables::ItemTable(std::span<const std::byte>(encrypted));
}

CrtRandom Advanced(CrtRandom random, int count)
{
    for (int i = 0; i < count; ++i)
        static_cast<void>(random.Next());
    return random;
}

class RecordingRequests final : public Client::Ui::IGameUiRequests
{
public:
    void SendOptionData(const Client::Protocol::Player::OptionBody& /*body*/) override
    {
        requests.emplace_back("F3 30");
    }
    void RequestLogout(std::uint8_t /*kind*/) override
    {
        requests.emplace_back("F1 02");
    }
    void SendGamePacket(Client::Protocol::Outgoing /*outgoing*/) override
    {
        requests.emplace_back("juego");
    }
    void SendWindowClose() override
    {
        requests.emplace_back("31");
    }
    void SendSetQuest(std::uint8_t quest, std::uint8_t state) override
    {
        requests.push_back("A2 " + std::to_string(quest) + " " + std::to_string(state));
    }
    void SendGuildPacket(Client::Protocol::Outgoing /*packet*/) override {}
    void SendFriendPacket(Client::Protocol::Outgoing /*packet*/) override
    {
        requests.emplace_back("amigos");
    }
    Client::Core::Expected<void, std::string> SaveMacros(std::string_view /*content*/) override
    {
        requests.emplace_back("Macro.txt");
        return {};
    }
    void Log(std::string_view /*line*/) override
    {
        requests.emplace_back("log");
    }

    std::vector<std::string> requests;
};

class QuestWindowTest : public ::testing::TestWithParam<std::int32_t>
{
protected:
    QuestWindowTest() : m_world(std::make_unique<WorldState>()), m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        Client::Session::RuntimeStates& runtime = States();
        m_world->CurrentMap() = Client::Maps::MapId{GetParam()};
        m_world->SetHero(3);
        Hero().alive = true;
        Hero().characterClass = 0;
        Client::Quests::QuestState& quest = Quest();
        quest.characterClass = 0;
        // Quest 0: the scroll for class 0, with level 10 and 1000 zen.
        Client::Tables::QuestRecord& first = quest.records[0];
        first.entryCount = 1;
        first.conditionCount = 1;
        first.npcType = NpcType;
        PutText(first.name, "La primera");
        auto& entry = first.entries[0];
        entry.byte0 = 1;
        entry.kind = 1;
        entry.itemGroup = 14;
        entry.itemIndex = 23;
        entry.itemCount = 1;
        entry.classes = {1, 0, 0, 0, 0};
        entry.dialogs = {10, 11, 12, 13};
        auto& condition = first.conditions[0];
        condition.byte0 = 1;
        condition.needQuest = -1;
        condition.minLevel = 10;
        condition.zen = 1000;
        condition.failDialog = 20;
        PutText(quest.records[1].name, "La segunda");
        quest.records[2].npcType = 0xe5;
        PutText(quest.records[2].name, "La tercera");
        // Dialog.bmd: dialog 10 with three answers (check and accept → 11, close, accept → 12).
        runtime.tables.dialogs.assign(Client::Tables::DialogCount, {});
        for (const std::size_t index : {10U, 11U, 12U, 20U})
            PutText(runtime.tables.dialogs[index].text, "Un texto inventado");
        auto& dialog = runtime.tables.dialogs[10];
        dialog.answerCount = 3;
        PutText(dialog.answers[0], "Acepto");
        PutText(dialog.answers[1], "Me voy");
        PutText(dialog.answers[2], "Dale");
        dialog.actions = {1, 2, 3};
        dialog.next = {11, 0, 12};
        m_world->OwnCharacter().level = 20;
        m_world->OwnCharacter().zen = 5000;
    }

    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }
    Client::Quests::QuestState& Quest()
    {
        return States().quest;
    }
    Client::Kernel::ActorState& Hero()
    {
        return m_world->Hero();
    }
    Client::Kernel::MouseState& Mouse()
    {
        return m_world->Mouse();
    }

    Client::Movement::GameMovementState& Movement()
    {
        return States().movement;
    }
    std::uint8_t& Window()
    {
        return m_world->Panels().delegated.quest;
    }

    // The NPC dialog window with quest 0 in `state` and dialog 10 (0x4198b0 without its 0x419600).
    void OpenTheDialog(std::uint8_t state)
    {
        Window() = Client::Quests::QuestDialogWindow;
        Quest().current = 0;
        Quest().currentState = state;
        ASSERT_TRUE(Client::Ui::ShowTheQuestDialog(m_world->DialogBox(), m_world->Dialogs(), &States().tables.dialogs,
                                                   &m_texts, 10)
                        .HasValue());
        m_world->Dialogs() = {};
    }

    void GiveTheScroll()
    {
        Client::Kernel::ItemState& item = m_world->Inventory().cells[5];
        item.id = Client::Tables::Word(ScrollType);
        item.occupied = 1;
    }

    void Click()
    {
        Client::Kernel::LatchTheLeftButton(Mouse(), true, true);
    }

    GameUiContext UiContext(std::int32_t x, std::int32_t y, Client::Ui::IGameUiRequests* requests)
    {
        // Each piece reads the mouse from the input on its canvas (ADR 0032).
        Client::Tests::MoveMouse(m_input, x, y);
        return GameUiContext{.world = *m_world,
                             .random = m_random,
                             .input = m_input,
                             .mouseX = x,
                             .mouseY = y,
                             .texts = &m_texts,
                             .requests = requests};
    }

    Client::Core::Expected<void, std::string> Step(std::int32_t x, std::int32_t y, RecordingRequests* requests)
    {
        std::function<void(Client::Protocol::Outgoing)> send{};
        if (requests != nullptr)
            send = [requests](Client::Protocol::Outgoing /*packet*/) { requests->SendWindowClose(); };
        Client::Tests::RegisteredPanel<Client::Quests::QuestPanels> quests(*m_world, Quest(), m_world->States().tables,
                                                                           m_random, &m_texts, std::move(send));
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        return Client::Quests::StepTheQuestWindow(UiContext(x, y, requests), panels, Quest(), m_world->States().tables);
    }

    GameHudContext HudContext(std::int32_t x, std::int32_t y, CrtRandom& random)
    {
        GameHudContext context = Client::Tests::HudContextOf(*m_world, random, m_sound, m_sprites, m_text);
        context.texts = &m_texts;
        context.items = &m_items;
        context.mouse = {.x = x, .y = y};
        return context;
    }

    Client::Core::Expected<void, std::string> Draw(std::int32_t x, std::int32_t y)
    {
        GameHudContext context = HudContext(x, y, m_random);
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        Quest().ports.show = [this](const QuestView& view) -> std::optional<Client::Kernel::QuestLayout>
        {
            m_seen = view;
            return std::nullopt;
        };
        return Client::Quests::DrawTheQuestWindow(context, panels, Quest(), m_world->States().tables);
    }

    // The names the last turn asks for.
    [[nodiscard]] std::vector<std::string> AskedNames() const
    {
        std::vector<std::string> names;
        for (const Client::Quests::AskedItem& item : m_seen.askedItems)
            names.push_back(item.text);
        return names;
    }

    std::unique_ptr<WorldState> m_world;
    CrtRandom m_random{Seed};
    Client::Input::InputState m_input;
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text;
    QuestView m_seen;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(QuestTexts());
    Client::Tables::ItemTable m_items = QuestItems();
};

// 0x41b5bb..0x41b64c: the corner, (0x104, 0) with the character open and (0x1c2, 0) without it, every step. With the
// window closed it does nothing more and draws no rand().
TEST_P(QuestWindowTest, TheCornerFollowsTheCharacterWindow)
{
    Quest().x = 7;
    Quest().y = 9;
    ASSERT_TRUE(Step(0, 0, nullptr).HasValue());
    EXPECT_EQ(Quest().x, Alone);
    EXPECT_EQ(Quest().y, 0);
    m_world->Panels().character = 1;
    ASSERT_TRUE(Step(0, 0, nullptr).HasValue());
    EXPECT_EQ(Quest().x, Beside);
    EXPECT_EQ(Quest().y, 0);
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x41b5cf..0x41b63b: with the character open, the click in [0x1f9, 0x211) × [0x18b, 0x1a3) opens the list (Open(8),
// 0x419840 with the highest quest's dialog) and another closes it (Close(8), the C1 03 31); both sound. Without the
// character, the button is not there.
TEST_P(QuestWindowTest, TheCharacterButtonOpensAndClosesTheList)
{
    RecordingRequests requests;
    Quest().states[0] = Client::Quests::QuestAvailable;
    Click();
    ASSERT_TRUE(Step(0x1f9, 0x18b, &requests).HasValue());
    EXPECT_EQ(Window(), 0) << "sin el personaje";
    EXPECT_TRUE(Mouse().pendingClick);

    m_world->Panels().character = 1;
    for (const auto& [x, y] :
         {std::pair{0x1f8, 0x18b}, std::pair{0x211, 0x18b}, std::pair{0x1f9, 0x18a}, std::pair{0x1f9, 0x1a3}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        ASSERT_TRUE(Step(x, y, &requests).HasValue());
        EXPECT_EQ(Window(), 0);
        EXPECT_TRUE(Mouse().pendingClick);
    }
    Mouse().updateTime = 4;
    Mouse().updateTimeMax = 12;
    ASSERT_TRUE(Step(0x210, 0x1a2, &requests).HasValue());
    EXPECT_EQ(Window(), Client::Quests::QuestListWindow);
    EXPECT_FALSE(Mouse().pendingClick);
    EXPECT_EQ(Mouse().updateTime, 0);
    EXPECT_EQ(Mouse().updateTimeMax, 6);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    // 0x419840: quest 0 available, with the conditions without the zen, and its dialog 10.
    EXPECT_EQ(m_world->DialogBox().dialogIndex, 10);
    EXPECT_TRUE(requests.requests.empty());

    m_world->LastSoundId() = Client::Audio::SoundId{0};
    Click();
    ASSERT_TRUE(Step(0x1f9, 0x18b, &requests).HasValue());
    EXPECT_EQ(Window(), 0);
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"31"}));
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
}

// 0x419bd0, action 2: the click on the second answer (the answers at 0xfa with state 3) spends the click, releases the
// button, closes with 0x419900 (the C1 03 31, without the registry's sound) and sounds; dialog 0 is not shown.
TEST_P(QuestWindowTest, TheCloseAnswerClosesTheWindow)
{
    RecordingRequests requests;
    OpenTheDialog(Client::Quests::QuestAvailable);
    ASSERT_TRUE(Step(AnswersCenterX, AnswersTopOtherwise + 18, &requests).HasValue());
    EXPECT_EQ(Window(), Client::Quests::QuestDialogWindow) << "sin el clic";

    Click();
    Mouse().updateTime = 4;
    ASSERT_TRUE(Step(AnswersCenterX, AnswersTopOtherwise + 18, &requests).HasValue());
    EXPECT_EQ(Window(), 0);
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"31"}));
    EXPECT_FALSE(Mouse().pendingClick);
    EXPECT_FALSE(Mouse().leftHeld);
    EXPECT_EQ(Mouse().updateTime, 0);
    EXPECT_EQ(Mouse().updateTimeMax, 6);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_world->DialogBox().dialogIndex, 10);
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x419bd0, action 3: the A2 with the quest and 1 (the C3's two rand()) and dialog 12 that the answer leads to.
TEST_P(QuestWindowTest, TheAcceptAnswerSendsTheQuestAndShowsTheNextDialog)
{
    RecordingRequests requests;
    OpenTheDialog(Client::Quests::QuestAvailable);
    Click();
    ASSERT_TRUE(Step(AnswersCenterX, AnswersTopOtherwise + 36, &requests).HasValue());
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"A2 0 1"}));
    EXPECT_EQ(Window(), Client::Quests::QuestDialogWindow);
    EXPECT_EQ(m_world->DialogBox().dialogIndex, 12);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_random.State(), Advanced(CrtRandom{Seed}, C3Randoms).State());

    // Without the wiring, the A2 cuts before drawing the rand().
    OpenTheDialog(Client::Quests::QuestAvailable);
    Click();
    const std::uint32_t before = m_random.State();
    const auto cut = Step(AnswersCenterX, AnswersTopOtherwise + 36, nullptr);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x41a35b"), std::string::npos) << cut.Error();
    EXPECT_EQ(m_random.State(), before);
}

// 0x419bd0, action 1: with the conditions (the level and the zen, each with its own record opening), the A2 and dialog
// 11; without the zen, the condition's dialog (20) and neither the A2 nor 11.
TEST_P(QuestWindowTest, TheCheckingAnswerLooksAtTheConditionsWithTheZen)
{
    RecordingRequests requests;
    OpenTheDialog(Client::Quests::QuestAvailable);
    Click();
    ASSERT_TRUE(Step(AnswersCenterX, AnswersTopOtherwise, &requests).HasValue());
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"A2 0 1"}));
    EXPECT_EQ(m_world->DialogBox().dialogIndex, 11);
    EXPECT_EQ(m_random.State(), Advanced(CrtRandom{Seed}, 2 * OwnRecordClose + C3Randoms).State());

    m_world->OwnCharacter().zen = 999;
    OpenTheDialog(Client::Quests::QuestAvailable);
    m_world->LastSoundId() = Client::Audio::SoundId{0};
    const std::uint32_t before = m_random.State();
    Click();
    ASSERT_TRUE(Step(AnswersCenterX, AnswersTopOtherwise + 17, &requests).HasValue());
    EXPECT_EQ(requests.requests.size(), 1U);
    EXPECT_EQ(Quest().currentState, Client::Quests::QuestConditionFailed);
    EXPECT_EQ(m_world->DialogBox().dialogIndex, 20);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_random.State(), Advanced(CrtRandom{before}, 2 * OwnRecordClose).State());
}

// Each answer takes the click on its own row of the window, alone or beside the character, and nothing else does: not
// the text above the first one, nor what is under the last one or out of the window. The original took the rows up to
// 17 pixels above the first, spent any click over them, and measured the x from the screen (Q-C870, Q-C871).
TEST_P(QuestWindowTest, OnlyTheAnswersTakeTheClick)
{
    constexpr std::int32_t WindowWidth = 190;
    constexpr std::int32_t FirstRow = AnswersTopInProgress;
    constexpr std::int32_t PastTheLast = AnswersTopInProgress + 3 * 18;
    for (const std::int32_t corner : {Alone, Beside})
    {
        SCOPED_TRACE(corner);
        m_world->Panels().character = corner == Beside ? 1 : 0;
        const std::int32_t middle = corner + WindowWidth / 2;
        // The first answer sends the A2.
        for (const auto& [x, y] : {std::pair{middle, FirstRow}, std::pair{corner, FirstRow + 17},
                                   std::pair{corner + WindowWidth - 1, FirstRow + 9}})
        {
            SCOPED_TRACE(testing::Message() << x << ", " << y);
            RecordingRequests requests;
            OpenTheDialog(Client::Quests::QuestInProgress);
            Click();
            ASSERT_TRUE(Step(x, y, &requests).HasValue());
            EXPECT_EQ(requests.requests, (std::vector<std::string>{"A2 0 1"}));
            EXPECT_FALSE(Mouse().pendingClick);
        }
        for (const auto& [x, y] :
             {std::pair{middle, FirstRow - 1}, std::pair{middle, FirstRow - 18}, std::pair{middle, PastTheLast},
              std::pair{corner - 1, FirstRow + 9}, std::pair{corner + WindowWidth, FirstRow + 9}})
        {
            SCOPED_TRACE(testing::Message() << x << ", " << y);
            RecordingRequests requests;
            OpenTheDialog(Client::Quests::QuestInProgress);
            m_world->LastSoundId() = Client::Audio::SoundId{0};
            const std::uint32_t before = m_random.State();
            Click();
            ASSERT_TRUE(Step(x, y, &requests).HasValue());
            EXPECT_TRUE(requests.requests.empty());
            EXPECT_EQ(Window(), Client::Quests::QuestDialogWindow);
            EXPECT_TRUE(Mouse().pendingClick);
            EXPECT_TRUE(Mouse().leftHeld);
            EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0});
            EXPECT_EQ(m_random.State(), before);
        }
    }
}

// 0x41aa4a..0x41b0cc: with the quest in progress and the scroll in the inventory (0x419b10), the click on the finish
// button, [x + 0x23, + 0x78) × [0x163, 0x17b), sends the A2, spends the click and releases the button, and sounds;
// 0x77f3b10 and 0x6c8dcc stay. Without the scroll, the button does nothing.
TEST_P(QuestWindowTest, TheFinishButtonNeedsTheItems)
{
    RecordingRequests requests;
    OpenTheDialog(Client::Quests::QuestInProgress);
    Click();
    ASSERT_TRUE(Step(Alone + 0x23, 0x163, &requests).HasValue());
    EXPECT_TRUE(requests.requests.empty());
    EXPECT_TRUE(Mouse().pendingClick);

    GiveTheScroll();
    for (const auto& [x, y] : {std::pair{Alone + 0x22, 0x163}, std::pair{Alone + 0x9b, 0x163},
                               std::pair{Alone + 0x23, 0x162}, std::pair{Alone + 0x23, 0x17b}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        ASSERT_TRUE(Step(x, y, &requests).HasValue());
        EXPECT_TRUE(requests.requests.empty());
    }
    Mouse().updateTime = 4;
    Mouse().updateTimeMax = 12;
    ASSERT_TRUE(Step(Alone + 0x9a, 0x17a, &requests).HasValue());
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"A2 0 1"}));
    EXPECT_FALSE(Mouse().pendingClick);
    EXPECT_FALSE(Mouse().leftHeld);
    EXPECT_EQ(Mouse().updateTime, 4);
    EXPECT_EQ(Mouse().updateTimeMax, 12);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_random.State(), Advanced(CrtRandom{Seed}, C3Randoms).State());
}

// 0x41aa0e..0x41aa3a and 0x41b0e7..0x41b14c: the mouse over the window belongs to the UI; the close button spends the
// click and closes with 0x419900 without sounding; the release (0x7d366ec) goes off every step.
TEST_P(QuestWindowTest, TheDialogCloseButtonAndTheMouse)
{
    RecordingRequests requests;
    OpenTheDialog(Client::Quests::QuestAvailable);
    Mouse().releasedClick = true;
    ASSERT_TRUE(Step(Alone, 0, &requests).HasValue());
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);
    EXPECT_FALSE(Mouse().releasedClick);
    m_world->GameUi().mouseOnUi = 0;
    ASSERT_TRUE(Step(Alone - 1, 0, &requests).HasValue());
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 0);

    Click();
    ASSERT_TRUE(Step(Alone + 0x19 + 0x17, 0x18b + 0x17, &requests).HasValue());
    EXPECT_EQ(Window(), 0);
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"31"}));
    EXPECT_FALSE(Mouse().pendingClick);
    EXPECT_TRUE(Mouse().leftHeld);
    EXPECT_EQ(Mouse().updateTimeMax, 6);
    EXPECT_EQ(m_world->LastSoundId(), std::nullopt);
}

// 0x41b170: tab 0 is chosen and spends the click, without the C1 9F (Q-C845); tabs 1 and 2 spend nothing. The chosen
// one goes from 0xeb to 0xfb and the others from 0xed; the close button closes with Close(8), which sounds.
TEST_P(QuestWindowTest, TheListTabsAndItsCloseButton)
{
    RecordingRequests requests;
    Window() = Client::Quests::QuestListWindow;
    Quest().tab = 1;
    Click();
    ASSERT_TRUE(Step(Alone + 0x14 + 0x33, 0xeb, &requests).HasValue());
    EXPECT_TRUE(Mouse().pendingClick) << "la pestaña 1";
    EXPECT_EQ(Quest().tab, 1);
    ASSERT_TRUE(Step(Alone + 0x14, 0xec, &requests).HasValue());
    EXPECT_TRUE(Mouse().pendingClick) << "la 0 sin elegir arranca en 0xed";
    ASSERT_TRUE(Step(Alone + 0x14 + 0x30, 0xfa, &requests).HasValue());
    EXPECT_FALSE(Mouse().pendingClick);
    EXPECT_EQ(Quest().tab, 0);
    EXPECT_EQ(Mouse().updateTimeMax, 6);
    EXPECT_TRUE(requests.requests.empty());

    Click();
    ASSERT_TRUE(Step(Alone + 0x19, 0x18b, &requests).HasValue());
    EXPECT_EQ(Window(), 0);
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"31"}));
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x5ee20d: the UI step reaches the window after the commands; with the character open, the button opens the list.
TEST_P(QuestWindowTest, TheGameUiStepsTheWindow)
{
    RecordingRequests requests;
    m_world->Panels().character = 1;
    // 0x424230: the dark horse request already went out.
    m_world->Panels().delegated.pet = 1;
    Quest().states[0] = Client::Quests::QuestAvailable;
    const Client::Tests::RegisteredPanel<Client::Quests::QuestPanels> quests(
        *m_world, Quest(), m_world->States().tables, m_random, &m_texts,
        [&requests](Client::Protocol::Outgoing /*packet*/) { requests.SendWindowClose(); });
    Click();
    const auto stepped =
        Client::Hud::StepTheGameUi(UiContext(0x1f9, 0x18b, &requests), Client::Session::HudModuleStatesOf(*m_world));
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Window(), Client::Quests::QuestListWindow);
    EXPECT_EQ(Quest().x, Beside);
}

// 0x41ba20 with the quest in progress: the background with the line, the line at y + 325, the scroll "Pergamino x 1"
// in bold at (0x1fe, 240), the finish button (white with the scroll, gray without it) with 699, the close one, the
// quest's name in its box of 150, the text and the answers from 111.
TEST_P(QuestWindowTest, TheDialogInProgressDrawsTheItemsAndTheFinishButton)
{
    OpenTheDialog(Client::Quests::QuestInProgress);
    GiveTheScroll();
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_EQ(m_seen.window, Client::Quests::QuestDialogWindow);
    EXPECT_FALSE(m_seen.beside);
    EXPECT_TRUE(m_seen.finishShown);
    EXPECT_FALSE(m_seen.zenShown);
    EXPECT_EQ(m_seen.finish, FinishKind::Normal);
    EXPECT_EQ(m_seen.finishLabel, "Terminar");
    EXPECT_EQ(m_seen.finishLabelKind, FinishLabelKind::Complete);
    ASSERT_EQ(AskedNames(), std::vector<std::string>{"Pergamino x 1"});
    EXPECT_FALSE(m_seen.askedItems[0].missing);
    EXPECT_TRUE(m_seen.questNameShown);
    EXPECT_EQ(m_seen.questName, "La primera");
    EXPECT_EQ(m_seen.lines, std::vector<std::string>{"Un texto inventado"});
    EXPECT_EQ(m_seen.linesTop, TextRowTop);
    ASSERT_EQ(m_seen.answers.size(), 3u);
    for (const auto& [index, answer, y] :
         {std::tuple{0U, "1) Acepto", AnswersTopInProgress}, std::tuple{1U, "2) Me voy", AnswersTopInProgress + 18},
          std::tuple{2U, "3) Dale", 147}})
    {
        SCOPED_TRACE(answer);
        EXPECT_EQ(m_seen.answers[index].text, answer);
        EXPECT_EQ(m_seen.answers[index].top, y);
        EXPECT_FALSE(m_seen.answers[index].hovered);
    }
    // Without the table at 0x7681eb8 (P-C174), the NPC has no name: there is no title.
    EXPECT_FALSE(m_seen.titleShown);
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x5b1c70 from 0x41b810 (Items::ItemNameOf): the 0x1c17 and the 0x1c18 with level 1 are named with texts 906 and 907;
// with another level other than 0 the buffer stays uninitialized and it cuts (Q-C874), as does another type with an
// unnamed level (the 0x1c09 with 2). An item that is not a quest item takes its Item.bmd name and, with a level,
// " +level"; with a group of 128 or more the type reads outside Item.bmd.
TEST_P(QuestWindowTest, TheAskedItemNamesFollowTheLevel)
{
    auto& entry = Quest().records[0].entries[0];
    entry.itemLevel = 1;
    OpenTheDialog(Client::Quests::QuestInProgress);
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_EQ(AskedNames(), std::vector<std::string>{"Pergamino de nivel x 1"});

    entry.itemIndex = 24;
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_EQ(AskedNames(), std::vector<std::string>{"Otro de nivel x 1"});

    for (const auto& [index, where] : {std::pair{23, "0x5b1cb1"}, std::pair{24, "0x5b1cf3"}, std::pair{9, "0x41b924"}})
    {
        SCOPED_TRACE(where);
        entry.itemIndex = static_cast<std::uint8_t>(index);
        entry.itemLevel = 2;
        const auto cut = Draw(0, 0);
        ASSERT_FALSE(cut.HasValue());
        EXPECT_TRUE(cut.Error().starts_with(where)) << cut.Error();
        EXPECT_NE(cut.Error().find("Q-C874"), std::string::npos) << cut.Error();
    }

    entry.itemGroup = 0;
    entry.itemIndex = 1;
    for (const auto& [level, name] : {std::pair{0, "Espada x 1"}, std::pair{3, "Espada +3 x 1"}})
    {
        SCOPED_TRACE(level);
        entry.itemLevel = static_cast<std::uint8_t>(level);
        const auto drawn = Draw(0, 0);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(AskedNames(), std::vector<std::string>{name});
    }

    entry.itemGroup = 0x80;
    entry.itemLevel = 0;
    const auto cut = Draw(0, 0);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_TRUE(cut.Error().starts_with("0x5b1c76")) << cut.Error();
}

TEST_P(QuestWindowTest, WithoutTheItemsTheFinishButtonIsGrey)
{
    OpenTheDialog(Client::Quests::QuestInProgress);
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_EQ(m_seen.finish, FinishKind::Missing);
    EXPECT_EQ(m_seen.finishLabelKind, FinishLabelKind::LastMissing);
    ASSERT_EQ(AskedNames(), std::vector<std::string>{"Pergamino x 1"});
    EXPECT_TRUE(m_seen.askedItems[0].missing);
}

// 0x41bb03..0x41bb84: with the click over the finish button, darker; on release, the click and the button down are
// spent.
TEST_P(QuestWindowTest, ThePressedFinishButtonSpendsTheReleasedClick)
{
    OpenTheDialog(Client::Quests::QuestInProgress);
    GiveTheScroll();
    Click();
    ASSERT_TRUE(Draw(Alone + 35, 355).HasValue());
    EXPECT_EQ(m_seen.finish, FinishKind::Pressed);
    EXPECT_TRUE(Mouse().pendingClick) << "sin el soltado";

    Mouse().releasedClick = true;
    ASSERT_TRUE(Draw(Alone + 154, 378).HasValue());
    EXPECT_FALSE(Mouse().pendingClick);
    EXPECT_FALSE(Mouse().leftHeld);
}

// 0x41bc0b..0x41bcca with the quest available: the 198 and the zen the condition requires with its kind.
TEST_P(QuestWindowTest, TheAvailableQuestShowsItsZen)
{
    OpenTheDialog(Client::Quests::QuestAvailable);
    Quest().zen = 1234567;
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_TRUE(m_seen.zenShown);
    EXPECT_FALSE(m_seen.finishShown);
    EXPECT_EQ(m_seen.zenLabel, "Zen");
    EXPECT_EQ(m_seen.zenAmount, "1,234,567");
    EXPECT_EQ(m_seen.zenKind, Client::Ui::ZenKind::Million);
    EXPECT_EQ(m_world->Hud().textColors.background, PackedColor{});
    // The answers, at 0xfa.
    ASSERT_FALSE(m_seen.answers.empty());
    EXPECT_EQ(m_seen.answers[0].text, "1) Acepto");
    EXPECT_EQ(m_seen.answers[0].top, AnswersTopOtherwise);
}

// 0x41b72e..0x41b7ac: the answer under the mouse goes red, the one that the click takes.
TEST_P(QuestWindowTest, TheAnswerUnderTheMouseIsRed)
{
    constexpr std::int32_t WindowWidth = 190;
    for (const std::int32_t corner : {Alone, Beside})
    {
        SCOPED_TRACE(corner);
        OpenTheDialog(Client::Quests::QuestInProgress);
        Quest().x = corner;
        const auto redOnes = [this](std::int32_t x, std::int32_t y)
        {
            EXPECT_TRUE(Draw(x, y).HasValue());
            std::vector<bool> red;
            for (const Client::Quests::QuestRow& answer : m_seen.answers)
                red.push_back(answer.hovered);
            return red;
        };
        const std::vector<bool> none{false, false, false};
        EXPECT_EQ(redOnes(corner, AnswersTopInProgress), (std::vector<bool>{true, false, false}));
        EXPECT_EQ(redOnes(corner + WindowWidth - 1, AnswersTopInProgress + 18),
                  (std::vector<bool>{false, true, false}));
        EXPECT_EQ(redOnes(corner, AnswersTopInProgress - 1), none);
        EXPECT_EQ(redOnes(corner, AnswersTopInProgress + 3 * 18), none);
        EXPECT_EQ(redOnes(corner - 1, AnswersTopInProgress), none);
        EXPECT_EQ(redOnes(corner + WindowWidth, AnswersTopInProgress), none);
    }
}

// 0x41bde0..0x41be9e: the title is the name of the quest's NPC in the table at 0x7681eb8; with a class 3 or 4 hero and
// 0x6eeda8, that of quest 2, and without the quest's name.
TEST_P(QuestWindowTest, TheTitleIsTheNameOfTheNpc)
{
    OpenTheDialog(Client::Quests::QuestAvailable);
    States().tables.npcNames[7].type = NpcType;
    PutText(States().tables.npcNames[7].name, "Guardia inventado");
    States().tables.npcNames[9].type = 0xe5;
    PutText(States().tables.npcNames[9].name, "Elfa inventada");
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_TRUE(m_seen.titleShown);
    EXPECT_EQ(m_seen.title, "Guardia inventado");
    EXPECT_TRUE(m_seen.questNameShown);
    EXPECT_EQ(m_seen.questName, "La primera");

    Hero().characterClass = 4;
    States().quest.byte6eeda8 = 1;
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_EQ(m_seen.title, "Elfa inventada");
    EXPECT_FALSE(m_seen.questNameShown);
    EXPECT_TRUE(m_seen.questName.empty());

    // The whole class of +0x1d4: a 4 with evolution is not class 4.
    Hero().characterClass = 4 + 8;
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_EQ(m_seen.title, "Guardia inventado");
}

// 0x41c600 and 0x41c2a0: the list with its three tabs, the title "Quest", the highest's name, the text without answers
// and the state.
TEST_P(QuestWindowTest, TheListDrawsItsTabsAndTheState)
{
    Window() = Client::Quests::QuestListWindow;
    Quest().reached = 1;
    Quest().currentState = Client::Quests::QuestInProgress;
    ASSERT_TRUE(
        Client::Ui::ShowTheQuestDialog(m_world->DialogBox(), m_world->Dialogs(), &States().tables.dialogs, &m_texts, 10)
            .HasValue());
    ASSERT_TRUE(Draw(Alone + 25, 395).HasValue());
    EXPECT_EQ(m_seen.window, Client::Quests::QuestListWindow);
    EXPECT_EQ(m_seen.tab, 0);
    EXPECT_EQ(m_seen.tabNames, (std::array<std::string, 3>{"Misiones", "Pestana dos", "Pestana tres"}));
    EXPECT_EQ(m_seen.title, "Quest");
    EXPECT_EQ(m_seen.questName, "La segunda");
    EXPECT_EQ(m_seen.lines, std::vector<std::string>{"Un texto inventado"});
    EXPECT_TRUE(m_seen.linesBold);
    EXPECT_TRUE(m_seen.answers.empty());
    EXPECT_EQ(m_seen.state, "En curso");
    // The close button's help: text 927 with "T".
    EXPECT_TRUE(m_seen.closeHelp.shown);
    EXPECT_EQ(m_seen.closeHelp.text, "Cerrar (T)");
}

// 0x41ca66..0x41cb44: with the character open, the quest button, closed with the window closed and open with it, and
// its help "Misiones(T)" with the mouse over it.
TEST_P(QuestWindowTest, TheCharacterWindowHasTheQuestButton)
{
    ASSERT_TRUE(Draw(0x1f9, 0x18b).HasValue());
    EXPECT_FALSE(m_seen.buttonShown) << "sin el personaje";

    m_world->Panels().character = 1;
    ASSERT_TRUE(Draw(0x1f8, 0x18b).HasValue());
    EXPECT_TRUE(m_seen.buttonShown);
    EXPECT_FALSE(m_seen.buttonOpen);
    EXPECT_FALSE(m_seen.buttonHelp.shown);

    Window() = Client::Quests::QuestListWindow;
    Quest().x = Beside;
    ASSERT_TRUE(Draw(0x210, 0x1a2).HasValue());
    EXPECT_TRUE(m_seen.buttonOpen);
    EXPECT_TRUE(m_seen.buttonHelp.shown);
    EXPECT_EQ(m_seen.buttonHelp.text, "Misiones(T)");
    EXPECT_EQ(m_world->Hud().textColors, (TextColors{.text = PackedColor{0xffffffffu}, .background = PackedColor{}}));
}

// 0x41b9e0: with the dialog and the quest in progress, each requested item with 0x5e1480 at (480, 235), with its
// rand(); with the list (without +0x21380) or closed, nothing.
TEST_P(QuestWindowTest, TheUi3DPassDrawsTheAskedItems)
{
    Window() = Client::Quests::QuestListWindow;
    Quest().currentState = Client::Quests::QuestInProgress;
    {
        GameHudContext context = HudContext(0, 0, m_random);
        ASSERT_TRUE(Client::Quests::DrawTheQuestItems(context, Quest(), m_world->States().tables).HasValue());
    }
    EXPECT_EQ(m_random.State(), Seed);

    Window() = Client::Quests::QuestDialogWindow;
    {
        GameHudContext context = HudContext(0, 0, m_random);
        ASSERT_TRUE(Client::Quests::DrawTheQuestItems(context, Quest(), m_world->States().tables).HasValue());
    }
    CrtRandom expected{Seed};
    {
        GameHudContext context = HudContext(0, 0, expected);
        const Client::Items::UiItemBox box{.x = 480.0f, .y = 235.0f, .width = 20.0f, .height = 20.0f};
        ASSERT_TRUE(Client::Items::DrawUiItem(context, box, ScrollType, 0, 0, 0, false).HasValue());
    }
    EXPECT_EQ(m_random.State(), expected.State());
}

INSTANTIATE_TEST_SUITE_P(Maps, QuestWindowTest, ::testing::Values(Lorencia, Devias));

// The cases of 0x5b1c70 that do not write the buffer, which 0x41b810 reads uninitialized (Q-C874): the unnamed levels
// of the types with one name per level. The 0x180b, boxes +1..+5 of the 0x1c0b, the level 2 0x1c0c and the other types
// write with any level.
TEST(QuestItemNamesTest, OnlyTheLevelsWithoutANameAreNotWritten)
{
    struct Case
    {
        std::uint16_t type;
        std::int32_t level;
        bool written;
    };
    for (const Case& probe :
         {Case{0x1c17, 0, true},  Case{0x1c17, 1, true},  Case{0x1c17, 2, false}, Case{0x1c17, -1, false},
          Case{0x1c18, 5, false}, Case{0x1c19, 9, true},  Case{0x1c09, 1, true},  Case{0x1c09, 2, false},
          Case{0x1c15, 3, true},  Case{0x1c15, 4, false}, Case{0x1a0f, 4, true},  Case{0x1a0f, 5, false},
          Case{0x1c0b, 3, true},  Case{0x1c0b, 4, false}, Case{0x1c0b, 9, true},  Case{0x1c0b, 16, false},
          Case{0x1c0c, 2, true},  Case{0x1c0c, 3, false}, Case{0x180b, 7, true},  Case{0x0001, 13, true}})
    {
        SCOPED_TRACE(std::format("{:#x} {}", probe.type, probe.level));
        EXPECT_EQ(Client::Items::ItemNameIsWritten(Client::Tables::ItemCode{probe.type}, probe.level, nullptr),
                  probe.written);
    }
}
} // namespace

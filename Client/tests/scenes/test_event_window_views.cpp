#include "Events/EventWindowFill.h"
#include "Monsters/NpcNames.h"
#include "Core/PixelSize.h"
#include "Render/ReferenceScreen.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "support/RecordingTextDrawer.h"
#include "Ui/GameText.h"

#include "Chat/GameChat.h"
#include "Core/Windows1252BestFit.h"
#include "Events/EventChipWindow.h"
#include "Crt/CrtRandom.h"
#include "Events/EventNpcWindows.h"
#include "Events/EventWindowView.h"
#include "Events/EventsState.h"
#include "Input/InputState.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
#include "Protocol/Outgoing.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"
#include "Session/RuntimeStates.h"
#include "Tables/TextTable.h"
#include "Ui/ChatInput.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Ui/OldControls.h"
#include "Ui/PanelRegistry.h"
#include "support/EventMaps.h"
#include "support/EventScenes.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/InventoryScenes.h"
#include "support/RecordingSink.h"
#include "support/SceneDataFiles.h"
#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The event NPC windows and the chips' window as views (events Task 3): what their fills read and write of the game,
// against what was recorded of the ported windows (data/events/after.txt, events Task 2).
namespace
{
using Client::Events::EventChipView;
using Client::Events::EventNpcView;
using Client::Events::EventWindowLayer;
using Client::Events::EventWindowPorts;
using Client::Events::EventWindowViews;
using Client::Render::Text::FontKind;
using Client::Tests::EventScene;
using Client::Tests::EventState;
namespace Packets = Client::Tests::Packets;

constexpr std::uint32_t Seed = 0x5eed0b8fu;
constexpr std::uint8_t TalkDevilSquare = 4;
constexpr std::uint8_t TalkBloodCastle = 6;
constexpr std::uint8_t DarkKnight = 1;
constexpr std::uint16_t Invitation = 0x1c13;
constexpr std::uint16_t Rena = 0x1c15;
// What the recorded serial entry states hold typed (the first 12 of what was typed).
constexpr std::string_view TypedSerial = "ABC123DEF456";

// What one fill runs on: its rand() and its 2D, which it must leave empty.
struct FillFrame
{
    explicit FillFrame(Client::Kernel::WorldState& world)
        : context(Client::Tests::HudContextOf(world, random, sound, sprites, drawer))
    {
        sprites.Begin({1024, 768});
        context.tables = &world.States().tables;
    }

    Client::Crt::CrtRandom random{Seed};
    std::optional<Client::Audio::SoundId> sound;
    Client::Render::SpriteBatch sprites;
    Client::Tests::FakeGlyphRasterizer letters;
    Client::Tests::FakeTextureStore store;
    Client::Render::Text::TextCache cache{letters, store};
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Render::Frame::TextCacheDrawer drawer{cache, sprites, log};
    Client::Ui::GameHudContext context;
};

// The bytes of a view's text as after.txt holds them.
std::string HexOf(const std::string& utf8)
{
    std::string hex;
    for (const char letter : Client::Core::EncodeWindows1252Xp(utf8).value_or(std::string("?")))
        hex += std::format("{:02x}", static_cast<std::uint8_t>(letter));
    return hex;
}

void Keep(std::vector<std::string>& texts, const std::string& utf8)
{
    if (!utf8.empty())
        texts.push_back(HexOf(utf8));
}

// The texts of a view in the order the ported window draws them.
std::vector<std::string> TextsOf(const EventNpcView& view)
{
    std::vector<std::string> texts;
    for (const Client::Events::EventRowView& row : view.rows)
        Keep(texts, row.text.text);
    Keep(texts, view.title);
    for (const std::string& line : view.story)
        Keep(texts, line);
    return texts;
}

std::vector<std::string> TextsOf(const EventChipView& view)
{
    std::vector<std::string> texts;
    Keep(texts, view.title);
    if (view.field)
    {
        for (const std::string& line : view.serialTexts)
            Keep(texts, line);
        Keep(texts, view.confirmText);
    }
    else
        Keep(texts, view.buttonText);
    if (view.closeHelp.shown)
        Keep(texts, view.closeHelp.text);
    const std::size_t story = view.texts.size() < 4 ? view.texts.size() : 4;
    for (std::size_t line = 0; line < story; ++line)
        Keep(texts, view.texts[line]);
    Keep(texts, view.result);
    Keep(texts, view.result);
    for (std::size_t count = 0; count < view.counts.size(); ++count)
    {
        if (view.texts.size() > 4 + count)
            Keep(texts, view.texts[4 + count]);
        Keep(texts, view.counts[count]);
    }
    return texts;
}

// after.txt's texts of each state at 1024 x 768.
std::map<std::string, std::vector<std::string>> RecordedTexts()
{
    std::map<std::string, std::vector<std::string>> recorded;
    std::ifstream file(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "events" / "after.txt");
    EXPECT_TRUE(file) << "after.txt";
    std::string line;
    while (std::getline(file, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const std::size_t size = line.find(" 1024x768 ");
        const std::size_t at = line.find(" texts=");
        if (size == std::string::npos || at == std::string::npos)
            continue;
        std::vector<std::string>& texts = recorded[line.substr(0, size)];
        for (std::size_t from = at + 7; from < line.size();)
        {
            const std::size_t comma = line.find(',', from);
            if (comma == std::string::npos)
                break;
            const std::string text = line.substr(from, comma - from);
            if (text != "-")
                texts.push_back(text);
            from = comma + 1;
        }
    }
    return recorded;
}

class EventWindowViewTest : public EventScene
{
protected:
    void SetUp() override
    {
        EventScene::SetUp();
        TheWorld();
    }

    // The open window's view, filled.
    std::vector<std::string> FilledTexts(FillFrame& frame)
    {
        Client::Events::EventsState& events = MutableWorld().States().events;
        frame.context.texts = &*m_data->text;
        frame.context.worldClock = inputs.worldClock;
        frame.context.mouse = inputs.mouse;
        frame.context.arrowHeld = inputs.arrowHeld;
        if (MutableWorld().Panels().field78abb00 != 0)
        {
            EventChipView view;
            const auto filled = Client::Events::FillTheChips(frame.context, events, view);
            EXPECT_TRUE(filled.HasValue()) << filled.Error();
            return TextsOf(view);
        }
        EventNpcView view;
        const auto filled =
            MutableWorld().Panels().eventNpcKind == 0
                ? Client::Events::FillTheDevilSquare(frame.context, events, view)
                : Client::Events::FillTheBloodCastle(frame.context, MutableWorld().States().events, view);
        EXPECT_TRUE(filled.HasValue()) << filled.Error();
        return TextsOf(view);
    }

    // What a frame gives the fills: the texts, the clock, the mouse and the arrows.
    void Set(FillFrame& frame)
    {
        frame.context.texts = &*m_data->text;
        frame.context.worldClock = inputs.worldClock;
        frame.context.mouse = inputs.mouse;
        frame.context.arrowHeld = inputs.arrowHeld;
    }

    // The open window's turn of stage 18, with `ports`.
    Client::Core::Expected<void, std::string> Draw(FillFrame& frame, const EventWindowPorts* ports)
    {
        Client::Events::EventsState& events = MutableWorld().States().events;
        events.windowPorts = ports;
        Set(frame);
        Client::Ui::PanelRegistry panels(MutableWorld(), frame.random);
        auto drawn = MutableWorld().Panels().field78abb00 != 0
                         ? Client::Events::DrawTheEventChipWindow(frame.context, events, MutableWorld().States().tables)
                         : Client::Events::DrawTheEventNpcWindow(frame.context, events, panels);
        events.windowPorts = nullptr;
        return drawn;
    }

    void OpenTheChips(std::uint8_t window, int items)
    {
        TheWorld();
        Clear();
        for (int item = 0; item < items; ++item)
            Client::Tests::PutInventoryItem(MutableWorld(), static_cast<std::size_t>(item), Rena);
        Packet(Packets::ChipWindow(static_cast<std::uint8_t>(window - 1), 0, {0xffff, 0xffff, 0xffff}));
    }

    EventChipView ChipsView(std::uint8_t window, int items, Client::Ui::Point mouse, bool pressed)
    {
        OpenTheChips(window, items);
        MutableWorld().Mouse().pendingClick = pressed;
        FillFrame frame(MutableWorld());
        frame.context.texts = &*m_data->text;
        frame.context.mouse = mouse;
        EventChipView view;
        const auto filled = Client::Events::FillTheChips(frame.context, MutableWorld().States().events, view);
        EXPECT_TRUE(filled.HasValue()) << filled.Error();
        return view;
    }

    // The chips' window drawn: each text of `expected` in its font and every other one in the normal one.
    void ExpectTheFonts(const std::map<std::string, FontKind>& expected)
    {
        FillFrame frame(MutableWorld());
        Client::Tests::RecordingTextDrawer drawn{frame.sprites};
        Client::Ui::GameHudContext context =
            Client::Tests::HudContextOf(MutableWorld(), frame.random, frame.sound, frame.sprites, drawn);
        context.texts = &*m_data->text;
        const auto done = Client::Events::DrawTheEventChipWindow(context, MutableWorld().States().events,
                                                                 MutableWorld().States().tables);
        ASSERT_TRUE(done.HasValue()) << done.Error();
        std::size_t found = 0;
        for (const Client::Tests::RecordedText& text : drawn.texts)
        {
            const auto other = expected.find(text.text);
            const FontKind font = other == expected.end() ? FontKind::Normal : other->second;
            found += other == expected.end() ? 0u : 1u;
            EXPECT_EQ(text.style.font, font) << text.text;
        }
        EXPECT_GE(found, expected.size());
    }

    void ExpectTheMeasure(FontKind font, const std::string& bytes, std::uint32_t box)
    {
        FillFrame frame(MutableWorld());
        Set(frame);
        const auto done = Draw(frame, nullptr);
        ASSERT_TRUE(done.HasValue()) << done.Error();
        const Client::Render::Text::TextExtent extent = frame.drawer.Measure(font, bytes);
        const Client::Core::PixelSize screen = frame.sprites.Screen();
        const std::int32_t limit =
            box == 0 ? extent.width : static_cast<std::int32_t>(Client::Render::PixelsFromReferenceX(box, screen));
        EXPECT_EQ(MutableWorld().Hud().arrowsTextWidth,
                  Client::Render::Text::DesignX(std::min(extent.width, limit), screen))
            << bytes;
        EXPECT_EQ(MutableWorld().Hud().arrowsTextHeight, Client::Render::Text::DesignY(extent.height, screen)) << bytes;
    }

    Client::Core::Expected<void, std::string> Step(std::int32_t x, std::int32_t y)
    {
        Client::Kernel::WorldState& world = MutableWorld();
        const Client::Chat::GameChatContext chat{.world = world,
                                                 .chat = world.States().chat,
                                                 .random = m_stepRandom,
                                                 .send = [this](Client::Protocol::Outgoing packet)
                                                 { m_sent.push_back(std::move(packet)); }};
        const Client::Ui::GameUiContext context{.world = world,
                                                .random = m_stepRandom,
                                                .input = m_input,
                                                .mouseX = x,
                                                .mouseY = y,
                                                .chat = &chat,
                                                .texts = &*m_data->text};
        Client::Ui::PanelRegistry panels(world, m_stepRandom);
        return Client::Events::StepTheEventNpcWindow(context, world.States().events, panels);
    }

    Client::Crt::CrtRandom m_stepRandom{Seed};
    Client::Input::InputState m_input;
    std::vector<Client::Protocol::Outgoing> m_sent;
};

const EventState& StateNamed(std::string_view name)
{
    for (const EventState& state : Client::Tests::EventStates())
    {
        if (state.name == name)
            return state;
    }
    ADD_FAILURE() << "no state " << name;
    return Client::Tests::EventStates().front();
}

// Every recorded state's view holds the recorded texts, in their order.
TEST_F(EventWindowViewTest, TheViewsAreTheRecordedTexts)
{
    const std::map<std::string, std::vector<std::string>> recorded = RecordedTexts();
    for (const EventState& state : Client::Tests::EventStates())
    {
        TheWorld();
        state.open(*this);
        ASSERT_FALSE(HasFailure()) << state.name;
        FillFrame frame(MutableWorld());
        const std::vector<std::string> texts = FilledTexts(frame);
        const auto found = recorded.find(state.name);
        ASSERT_NE(found, recorded.end()) << state.name;
        std::vector<std::string> drawn = found->second;
        // The serial entry's EDIT draws what is typed in it, in pieces, between the view's texts.
        if (MutableWorld().Panels().field78abb00 == Client::Events::SerialNumberWindow)
            std::erase(drawn, HexOf(std::string(TypedSerial)));
        EXPECT_EQ(texts, drawn) << state.name;
        EXPECT_TRUE(frame.sprites.Vertices().empty()) << state.name;
    }
}

// The step reads the levels the last fill left: before the first one, those of whoever opened the window before.
TEST_F(EventWindowViewTest, TheStepSendsByTheLevelsTheFillLeft)
{
    Clear();
    TheHero(DarkKnight, 120);
    Client::Tests::PutInventoryItem(MutableWorld(), 0, Invitation);
    Client::Events::EventsState& events = MutableWorld().States().events;
    // The Magic Gladiator's first square, 15 to 110.
    events.devilSquareLevels[0] = {15, 110};
    Packet(Packets::NpcTalk(TalkDevilSquare));
    MutableWorld().Mouse().pendingClick = true;
    ASSERT_TRUE(Step(355, 204).HasValue());
    ASSERT_EQ(m_sent.size(), 0u);
    EXPECT_EQ(OpenPanels() & Client::Ui::EventNpcPanel, 0u);

    Clear();
    TheHero(DarkKnight, 120);
    Client::Tests::PutInventoryItem(MutableWorld(), 0, Invitation);
    Packet(Packets::NpcTalk(TalkDevilSquare));
    FillFrame frame(MutableWorld());
    static_cast<void>(FilledTexts(frame));
    EXPECT_EQ(events.devilSquareLevels[0], (std::array<std::int32_t, 2>{15, 130}));
    MutableWorld().Mouse().pendingClick = true;
    ASSERT_TRUE(Step(355, 204).HasValue());
    ASSERT_EQ(m_sent.size(), 1u);
}

TEST_F(EventWindowViewTest, EachRowSpendsTheOwnRecordsRandoms)
{
    for (const auto& [talk, rows] : {std::pair{TalkDevilSquare, 6u}, std::pair{TalkBloodCastle, 7u}})
    {
        Clear();
        TheHero(DarkKnight, 100);
        Packet(Packets::NpcTalk(talk));
        FillFrame frame(MutableWorld());
        static_cast<void>(FilledTexts(frame));
        Client::Crt::CrtRandom expected{Seed};
        expected.Discard(rows * Client::Models::OwnRecordCloseRandoms);
        EXPECT_EQ(frame.random.State(), expected.State()) << rows;
    }
}

TEST_F(EventWindowViewTest, TheRowsSayHowTheyLook)
{
    Clear();
    TheHero(DarkKnight, 15);
    Packet(Packets::NpcTalk(TalkBloodCastle));
    FillFrame frame(MutableWorld());
    frame.context.texts = &*m_data->text;
    frame.context.mouse = {355, 185};
    EventNpcView view;
    ASSERT_TRUE(Client::Events::FillTheBloodCastle(frame.context, MutableWorld().States().events, view).HasValue());
    ASSERT_EQ(view.rows.size(), 7u);
    EXPECT_EQ(view.rows[0].kind, "encima");
    EXPECT_EQ(view.rows[1].kind, "cerrada");
    EXPECT_TRUE(view.rows[0].text.boxed);
    frame.context.mouse = {0, 0};
    ASSERT_TRUE(Client::Events::FillTheBloodCastle(frame.context, MutableWorld().States().events, view).HasValue());
    ASSERT_EQ(view.rows.size(), 7u);
    EXPECT_EQ(view.rows[0].kind, "normal");
}

TEST_F(EventWindowViewTest, ThePressedButtonSpendsTheClickInTheFill)
{
    Clear();
    Client::Tests::PutInventoryItem(MutableWorld(), 0, Rena);
    Packet(Packets::ChipWindow(0, 0, {0xffff, 0xffff, 0xffff}));
    Client::Kernel::MouseState& mouse = MutableWorld().Mouse();
    mouse.pendingClick = true;
    mouse.leftHeld = true;
    mouse.releasedClick = true;
    inputs.mouse = {545, 242};
    FillFrame frame(MutableWorld());
    frame.context.texts = &*m_data->text;
    frame.context.mouse = inputs.mouse;
    EventChipView view;
    ASSERT_TRUE(Client::Events::FillTheChips(frame.context, MutableWorld().States().events, view).HasValue());
    EXPECT_EQ(view.button, "apretado");
    EXPECT_EQ(view.type, "rena");
    EXPECT_EQ(view.counts[0], "x1");
    EXPECT_FALSE(mouse.pendingClick);
    EXPECT_FALSE(mouse.leftHeld);
}

TEST_F(EventWindowViewTest, TheFieldIsSetUpEveryFrame)
{
    Clear();
    Packet(Packets::ChipWindow(2, 0, {0xffff, 0xffff, 0xffff}));
    Client::Ui::ChatInputState& input = MutableWorld().ChatInput();
    for (int frames = 0; frames < 2; ++frames)
    {
        input.dialogEdit.filter = 0;
        input.focus = Client::Ui::ChatFocus::Game;
        input.dialogEdit.text.SetLimit(100);
        MutableWorld().GameUi().focusedList = 0;
        FillFrame frame(MutableWorld());
        frame.context.texts = &*m_data->text;
        EventChipView view;
        ASSERT_TRUE(Client::Events::FillTheChips(frame.context, MutableWorld().States().events, view).HasValue());
        EXPECT_TRUE(view.field.has_value());
        EXPECT_EQ(view.type, "serie");
        EXPECT_EQ(input.dialogEdit.filter, Client::Ui::UppercaseLettersAndDigitsEdit);
        input.dialogEdit.text.Clear();
        input.dialogEdit.text.Insert("ABCDEFGHIJKLM");
        EXPECT_EQ(input.dialogEdit.text.Size(), 0u);
        input.dialogEdit.text.Insert("ABCDEFGHIJKL");
        EXPECT_EQ(input.dialogEdit.text.Size(), 12u);
        input.dialogEdit.text.Clear();
        EXPECT_EQ(input.focus, Client::Ui::ChatFocus::Dialog);
        EXPECT_EQ(MutableWorld().GameUi().focusedList, input.dialogEdit.base.id);
    }
}

TEST_F(EventWindowViewTest, TextsComeInUtf8)
{
    std::map<std::size_t, std::string> bytes;
    for (std::size_t index = 0; index < 1100; ++index)
        bytes[index] = "\xf1";
    bytes[645] = "\xf1 %d %d %d";
    const Client::Tables::TextTable table = Client::Tests::MakeTextTable(bytes);
    Clear();
    TheHero(DarkKnight, 100);
    Packet(Packets::NpcTalk(TalkDevilSquare));
    FillFrame frame(MutableWorld());
    frame.context.texts = &table;
    EventNpcView view;
    ASSERT_TRUE(Client::Events::FillTheDevilSquare(frame.context, MutableWorld().States().events, view).HasValue());
    EXPECT_EQ(view.title, "\xc3\xb1");
    ASSERT_EQ(view.rows.size(), 6u);
    EXPECT_EQ(view.rows[0].text.text, "\xc3\xb1 1 15 130");
    ASSERT_EQ(view.story.size(), 6u);
    EXPECT_EQ(view.story[0], "\xc3\xb1");
}

TEST_F(EventWindowViewTest, AFailedFillDrawsNothing)
{
    Clear();
    Packet(Packets::NpcTalk(TalkDevilSquare));
    FillFrame frame(MutableWorld());
    // No Text.bmd: the first row's text fails.
    frame.context.texts = nullptr;
    Client::Ui::PanelRegistry panels(MutableWorld(), frame.random);
    const auto drawn = Client::Events::DrawTheEventNpcWindow(frame.context, MutableWorld().States().events, panels);
    EXPECT_FALSE(drawn.HasValue());
    EXPECT_TRUE(frame.sprites.Vertices().empty());
}

// With ports, each window's views go to them, under its layer, and nothing else is drawn when they take them.
TEST_F(EventWindowViewTest, ThePortsTakeTheViews)
{
    std::vector<std::pair<EventWindowLayer, bool>> shown;
    const EventWindowPorts ports{.show = [&shown](EventWindowLayer layer, const EventWindowViews& views)
                                 {
                                     const bool npc = views.npc != nullptr && views.chips == nullptr;
                                     shown.emplace_back(layer, npc);
                                     return true;
                                 }};
    const std::array<std::pair<std::vector<std::byte>, EventWindowLayer>, 3> windows{
        {{Packets::NpcTalk(TalkDevilSquare), EventWindowLayer::DevilSquare},
         {Packets::NpcTalk(TalkBloodCastle), EventWindowLayer::BloodCastle},
         {Packets::ChipWindow(0, 0, {0xffff, 0xffff, 0xffff}), EventWindowLayer::Chips}}};
    for (const auto& [packet, layer] : windows)
    {
        shown.clear();
        Clear();
        Packet(packet);
        FillFrame frame(MutableWorld());
        ASSERT_TRUE(Draw(frame, &ports).HasValue());
        EXPECT_EQ(shown, (std::vector<std::pair<EventWindowLayer, bool>>{{layer, layer != EventWindowLayer::Chips}}));
        EXPECT_TRUE(frame.sprites.Vertices().empty());
    }
}

// Ports with nothing to take a view, or that have no document for it, leave the chips' window to its drawing.
TEST_F(EventWindowViewTest, PortsThatTakeNothingLeaveTheChipsToTheirDrawing)
{
    const std::array<EventWindowPorts, 2> ports{
        {{}, {.show = [](EventWindowLayer, const EventWindowViews&) { return false; }}}};
    for (const EventWindowPorts& none : ports)
    {
        Clear();
        Packet(Packets::ChipWindow(0, 0, {0xffff, 0xffff, 0xffff}));
        FillFrame frame(MutableWorld());
        ASSERT_TRUE(Draw(frame, &none).HasValue());
        EXPECT_FALSE(frame.sprites.Vertices().empty());
    }
}

// ------------------------------------------------------------------------------------------------------------------
// What a document will bind (events Task 3's review, I1 and M1)

struct ChipLooks
{
    std::uint8_t window;
    int items;
    Client::Ui::Point mouse;
    bool pressed;
    std::string_view type;
    std::string_view button;
    std::string_view confirm;
};

TEST_F(EventWindowViewTest, EachWindowSaysItsTypeButtonAndConfirm)
{
    const Client::Ui::Point top{545, 242};
    const Client::Ui::Point muto{545, 232};
    const Client::Ui::Point confirm{545, 301};
    const std::array<ChipLooks, 10> looks{{{1, 1, {}, false, "rena", "normal", ""},
                                           {1, 0, {}, false, "rena", "sin-fichas", ""},
                                           {1, 1, top, true, "rena", "apretado", ""},
                                           {2, 0, {}, false, "piedra", "sin-fichas", ""},
                                           {3, 0, {}, false, "serie", "", "normal"},
                                           {3, 0, confirm, false, "serie", "", "encima"},
                                           {3, 0, confirm, true, "serie", "", "apretado"},
                                           {4, 0, {}, false, "muto", "normal", ""},
                                           {4, 0, muto, true, "muto", "apretado", ""},
                                           {5, 0, {}, false, "fondo", "sin-fichas", ""}}};
    for (const ChipLooks& look : looks)
    {
        SCOPED_TRACE(std::format("{} {} {}", look.type, look.button, look.confirm));
        const EventChipView view = ChipsView(look.window, look.items, look.mouse, look.pressed);
        EXPECT_EQ(view.type, look.type);
        EXPECT_EQ(view.button, look.button);
        EXPECT_EQ(view.confirm, look.confirm);
    }
}

TEST_F(EventWindowViewTest, TheFieldShowsWhatIsTypedInIt)
{
    for (const auto& [name, first, start, end] :
         {std::tuple{"serie-12-letras", 0, 12, 12}, std::tuple{"serie-cursor-movido", 0, 7, 7},
          std::tuple{"serie-seleccion", 0, 8, 12}})
    {
        SCOPED_TRACE(name);
        TheWorld();
        StateNamed(name).open(*this);
        FillFrame frame(MutableWorld());
        Set(frame);
        EventChipView view;
        ASSERT_TRUE(Client::Events::FillTheChips(frame.context, MutableWorld().States().events, view).HasValue());
        ASSERT_TRUE(view.field.has_value());
        EXPECT_EQ(view.field->text, TypedSerial);
        EXPECT_EQ(view.field->firstColumn, first);
        if (start == end)
        {
            EXPECT_EQ(view.field->selectionStart, view.field->selectionEnd);
        }
        else
        {
            EXPECT_EQ(view.field->selectionStart, start);
            EXPECT_EQ(view.field->selectionEnd, end);
        }
    }
}

struct WindowFonts
{
    std::uint8_t window;
    FontKind title;
    // By text, those not in the normal font.
    std::map<std::string, FontKind> others;
};

TEST_F(EventWindowViewTest, EachTextOfTheChipsWindowsHasItsFont)
{
    const auto text = [this](std::size_t index) { return std::string(m_data->text->Text(index).value_or("?")); };
    for (const FontKind entry : {FontKind::Normal, FontKind::Bold})
    {
        // The title, window 4's button and the serial entry's first three texts are in the font the DC held.
        const std::array<WindowFonts, 5> windows{
            {{1,
              entry,
              {{text(243), FontKind::Bold},
               {text(245), FontKind::Bold},
               {text(246), FontKind::Bold},
               {"x1", FontKind::BigBold},
               {"x0", FontKind::BigBold}}},
             {2,
              entry,
              {{text(818), FontKind::Normal},
               {text(819), FontKind::Bold},
               {text(820), FontKind::Bold},
               {"x0", FontKind::BigBold}}},
             {3, entry, {{text(893), entry}, {text(916), entry}, {text(917), entry}, {text(894), FontKind::Bold}}},
             {4, entry, {{text(903), entry}, {"x0", FontKind::BigBold}}},
             {5, entry, {{"x0", FontKind::BigBold}}}}};
        for (const WindowFonts& window : windows)
        {
            SCOPED_TRACE(std::format("window {} entered in {}", window.window, static_cast<int>(entry)));
            OpenTheChips(window.window, window.window == 1 ? 1 : 0);
            MutableWorld().Hud().dcFont = entry;
            std::map<std::string, FontKind> expected = window.others;
            const std::optional<std::string> title =
                Client::Monsters::NpcNameOf(MutableWorld().States().tables.npcNames, 0xec);
            ASSERT_TRUE(title.has_value());
            expected.emplace(*title, window.title);
            ExpectTheFonts(expected);
        }
    }
}

// The measure every text of the game leaves (0x77f31b8 and 0x77f31bc): each window's last one.
TEST_F(EventWindowViewTest, TheFillsLeaveTheLastTextsMeasure)
{
    const auto text = [this](std::size_t index) { return std::string(m_data->text->Text(index).value_or("?")); };
    Clear();
    Packet(Packets::NpcTalk(TalkDevilSquare));
    ExpectTheMeasure(FontKind::Normal, text(675), 130);
    Clear();
    TheHero(DarkKnight, 100);
    Packet(Packets::NpcTalk(TalkBloodCastle));
    const std::vector<std::string> story = Client::Ui::SplitIntoLines(text(832), 7, 0x1a);
    ASSERT_FALSE(story.empty());
    ExpectTheMeasure(FontKind::Normal, story.back(), 130);
    OpenTheChips(1, 0);
    ExpectTheMeasure(FontKind::BigBold, "x0", 0);
}

// A failed fill keeps the writes made before it: the corner, the levels and the rand() of the rows it reached, and a
// press it took.
TEST_F(EventWindowViewTest, AFailedFillKeepsTheWritesBeforeIt)
{
    Clear();
    TheHero(DarkKnight, 100);
    Packet(Packets::NpcTalk(TalkDevilSquare));
    FillFrame square(MutableWorld());
    EventNpcView npc;
    const auto failed = Client::Events::FillTheDevilSquare(square.context, MutableWorld().States().events, npc);
    ASSERT_FALSE(failed.HasValue());
    EXPECT_NE(failed.Error().find("0x5f5c8a"), std::string::npos) << failed.Error();
    EXPECT_EQ(MutableWorld().GameUi().npcWindowX, 0x104);
    EXPECT_EQ(MutableWorld().States().events.devilSquareLevels[0], (std::array<std::int32_t, 2>{15, 130}));
    Client::Crt::CrtRandom expected{Seed};
    expected.Discard(Client::Models::OwnRecordCloseRandoms);
    EXPECT_EQ(square.random.State(), expected.State());

    OpenTheChips(1, 1);
    Client::Kernel::MouseState& mouse = MutableWorld().Mouse();
    mouse.pendingClick = true;
    mouse.leftHeld = true;
    mouse.releasedClick = true;
    FillFrame chips(MutableWorld());
    chips.context.mouse = {545, 242};
    EventChipView view;
    const auto pressed = Client::Events::FillTheChips(chips.context, MutableWorld().States().events, view);
    ASSERT_FALSE(pressed.HasValue());
    EXPECT_NE(pressed.Error().find("0x5f6853"), std::string::npos) << pressed.Error();
    EXPECT_EQ(MutableWorld().Hud().inventoryX, 0x1c2);
    EXPECT_FALSE(mouse.pendingClick);
    EXPECT_FALSE(mouse.leftHeld);
}
} // namespace

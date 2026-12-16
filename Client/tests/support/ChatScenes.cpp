#include "Core/Expected.h"
#include "Ui/PanelRegistry.h"
#include "support/ChatScenes.h"

#include "Chat/ChatLogDraw.h"
#include "Chat/ChatRuntime.h"
#include "Chat/GameMessages.h"
#include "Core/PixelSize.h"
#include "Events/Crywolf/CrywolfInterfaceDrawing.h"
#include "Hud/BarView.h"
#include "Hud/GameHud.h"
#include "Hud/ModuleStates.h"
#include "Kernel/ActorState.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/HudState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Social/DuelView.h"
#include "Social/SocialState.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Ui/GameHudContext.h"
#include "Ui/MessageArea.h"
#include "Ui/UiCanvas.h"
#include "support/FakeTextureStore.h"
#include "support/Fnv1a.h"
#include "support/GameHudContexts.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/OriginalBarZones.h"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <format>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
ChatScene::ChatScene(const Tables::GameData& tables, Core::PixelSize size) : screen(size), data(tables)
{
    sprites.Begin(size);
}

Ui::GameHudContext ChatScene::Context()
{
    Ui::GameHudContext context = HudContextOf(world, random, sound, sprites, text);
    context.texts = &*data.text;
    context.items = &data.items->table;
    context.skills = &*data.skills;
    context.mouse = mouse;
    context.leftDown = leftDown;
    context.chosenServer = std::uint16_t{0};
    return context;
}

std::vector<std::byte> ChatPacket(std::uint8_t opcode, std::string_view name, std::string_view text)
{
    constexpr std::size_t TextAt = 0xd;
    std::vector<std::byte> bytes(TextAt + text.size() + 1, std::byte{0});
    bytes[0] = std::byte{0xc1};
    bytes[1] = static_cast<std::byte>(bytes.size());
    bytes[2] = static_cast<std::byte>(opcode);
    for (std::size_t at = 0; at < name.size() && at < 10; ++at)
        bytes[3 + at] = static_cast<std::byte>(name[at]);
    for (std::size_t at = 0; at < text.size(); ++at)
        bytes[TextAt + at] = static_cast<std::byte>(text[at]);
    return bytes;
}

std::vector<std::byte> NoticePacket(std::uint8_t type, std::string_view text)
{
    std::vector<std::byte> bytes = ChatPacket(0x0d, {}, text);
    bytes[3] = static_cast<std::byte>(type);
    return bytes;
}

std::string ChatTextureName(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot)
{
    return InventoryTextureName(store, slot);
}

namespace
{
using World = Kernel::WorldState;
using Ui::ChatEntry;

Ui::ChatLogState& LogOf(World& world)
{
    return world.States().chat.log;
}

// An entry as the log stores it, older than the ones before it (the deque holds the newest first).
void Put(World& world, std::string_view name, std::string_view text, std::int32_t type, std::uint32_t age = 0)
{
    LogOf(world).entries.push_back(
        ChatEntry{.name = std::string(name), .text = std::string(text), .type = type, .age = age});
}

// `count` entries, newest first, of the seven types in turn with short names and texts.
void Fill(World& world, int count)
{
    constexpr std::array<std::string_view, 7> Names{"Zorzal", "Hornero", "", "Tordo", "Calandria", "Benteveo", ""};
    for (int at = 0; at < count; ++at)
    {
        const auto type = static_cast<std::int32_t>(at % 7);
        Put(world, Names[static_cast<std::size_t>(at % 7)], std::format("linea {} del chat de prueba", at), type);
    }
}

void OutsideTheWindow(World& world, std::int32_t rows = 6)
{
    world.GameUi().chatModes.placement = 0;
    world.Hud().chatFrame.x = -10;
    world.Hud().chatFrame.y = 0x65;
    LogOf(world).rows = rows;
}

void InTheWindow(World& world, std::int32_t rows, std::int32_t x = 0xba)
{
    world.GameUi().chatModes.placement = 1;
    world.Hud().chatFrame.x = x;
    world.Hud().chatFrame.y = 0x1a4;
    LogOf(world).rows = rows;
}

// The bar of a draw before, which the next one reads (0x47a230 computes it after the arrows).
void ThePreviousBar(World& world)
{
    Ui::ChatLogFrame& frame = world.Hud().chatFrame;
    frame.barTop = 190.0f;
    frame.barBottom = 385.0f;
    frame.thumbY = 300.0f;
    frame.thumbWidth = 13.0f;
    frame.thumbHeight = 40.0f;
}

void Scrolled(World& world, std::int32_t scroll)
{
    LogOf(world).scroll = scroll;
}

// Enter's opening (0x469450(0): the two EDITs in view and the focus on the message one) with the chat field open.
void OpenTheInput(World& world)
{
    world.GameUi().chatOpen = true;
    Ui::ShowTheChatFields(world.ChatInput(), 0);
}

// Types into the focused EDIT as the platform's text event gives it: UTF-8.
void TypeIn(World& world, std::string_view utf8)
{
    Ui::TypeInTheChat(world.ChatInput(), utf8);
}

// Notices as 0x554610 stores them (with their clocks), the first `highlighted` of them steady.
void Notices(World& world, int count, int highlighted)
{
    Ui::MessageAreaState& area = world.States().chat.area;
    for (int at = 0; at < count; ++at)
    {
        area.notices[static_cast<std::size_t>(at)] =
            Ui::NoticeRow{.text = std::format("Aviso numero {} del servidor", at + 1),
                          .highlighted = static_cast<std::uint8_t>(at < highlighted ? 1 : 0)};
    }
    area.noticeCount = count;
}

// The six rows 0x5554e0 draws.
void AreaRows(World& world, std::span<const std::int32_t> types)
{
    Ui::MessageAreaState& area = world.States().chat.area;
    constexpr std::array<std::string_view, 7> Names{"Zorzal",   "Hornero",  "Tordo",     "Calandria",
                                                    "Benteveo", "Chingolo", "Carpintero"};
    for (std::size_t at = 0; at < types.size() && at < 6; ++at)
    {
        area.rows[static_cast<std::size_t>(area.firstShown) + at] = Ui::MessageAreaRow{
            .name = std::string(Names[at]), .text = std::format("mensaje {} del area", at), .type = types[at]};
    }
    area.count = 120;
}

constexpr std::array<std::int32_t, 6> AllTypes{0, 1, 2, 3, 4, 5};

// The chat open in a safe zone, with the mouse over the row `row` (the caller sets it) and the blink in a half.
void AHoverOnAnotherRow(World& world, std::int32_t blink)
{
    AreaRows(world, AllTypes);
    world.GameUi().chatOpen = true;
    world.Hero().safeZone = 1;
    world.Hud().messageFrame.areaBlink = blink;
}

// ---- the log's states -----------------------------------------------------------------------------------------

void OutEmpty(World& world)
{
    OutsideTheWindow(world);
}

void InEmpty(World& world)
{
    InTheWindow(world, 6);
}

void OutAged(World& world)
{
    OutsideTheWindow(world);
    Put(world, "Zorzal", "el mas nuevo", 3, 0);
    Put(world, "Hornero", "uno con edad uno", 3, 1);
    Put(world, "", "un aviso con edad uno", 1, 1);
    Put(world, "Tordo", "uno con edad dos", 3, 2);
    Put(world, "Calandria", "uno sin edad", 0, 0);
    Put(world, "Benteveo", "otro sin edad", 4, 0);
    Put(world, "Chingolo", "el ultimo", 5, 0);
}

void OutAgeEnds(World& world)
{
    OutsideTheWindow(world);
    Put(world, "Zorzal", "con tanta edad que corta", 3, 5);
    Put(world, "Hornero", "este no se dibuja", 3, 0);
    Put(world, "Tordo", "este tampoco", 3, 0);
}

void OutScrolled(World& world)
{
    OutsideTheWindow(world);
    Fill(world, 14);
    Scrolled(world, 3);
}

void OutTypesA(World& world)
{
    OutsideTheWindow(world);
    Put(world, "Zorzal", "susurro del tipo cero", 0);
    Put(world, "", "sistema del tipo uno", 1);
    Put(world, "", "error del tipo dos", 2);
    Put(world, "Tordo", "charla del tipo tres", 3);
    Put(world, "Calandria", "grupo del tipo cuatro", 4);
    Put(world, "Benteveo", "gremio del tipo cinco", 5);
}

// A type 6 with no name after a type 3 (the colors it inherits), and one with a name.
void OutTypesB(World& world)
{
    OutsideTheWindow(world);
    Put(world, "", "aviso del gremio sin nombre", 6);
    Put(world, "Tordo", "charla del tipo tres", 3);
    Put(world, "Chingolo", "aviso del gremio con nombre", 6);
    Put(world, "Benteveo", "gremio del tipo cinco", 5);
    Put(world, "", "el que sigue", 6);
    Put(world, "Zorzal", "susurro", 0);
}

void OutName11(World& world)
{
    OutsideTheWindow(world);
    Put(world, "ABCDEFGHIJK", "el nombre de once bytes corre hacia el texto", 3);
    Put(world, "Zorzal", "uno corto", 3);
}

void OutSelectedFirstHalf(World& world)
{
    OutsideTheWindow(world);
    Fill(world, 8);
    LogOf(world).selection = 2;
    world.Hud().chatFrame.blink = 0;
}

void OutSelectedSecondHalf(World& world)
{
    OutSelectedFirstHalf(world);
    world.Hud().chatFrame.blink = 3;
}

void OutFilter(World& world)
{
    OutsideTheWindow(world);
    Fill(world, 6);
    Ui::ChatLogState& log = LogOf(world);
    constexpr std::array<std::string_view, 5> Words{"hola", "adios", "mu", "dev", "xx"};
    for (std::size_t at = 0; at < Words.size(); ++at)
        log.filter[at] = std::string(Words[at]);
}

void OutF2Off(World& world)
{
    OutsideTheWindow(world);
    Fill(world, 9);
    world.GameUi().chatModes.showChat = false;
}

void InRows(World& world, std::int32_t rows)
{
    InTheWindow(world, rows);
    Fill(world, 40);
}

void InRows3(World& world)
{
    InRows(world, 3);
}
void InRows6(World& world)
{
    InRows(world, 6);
}
void InRows30(World& world)
{
    InRows(world, 30);
}

void InAlpha02(World& world)
{
    InRows(world, 6);
    LogOf(world).alpha = 0.2f;
}
void InAlpha08(World& world)
{
    InRows(world, 6);
    LogOf(world).alpha = 0.8f;
}

void InNotScrolling(World& world)
{
    InTheWindow(world, 6);
    Fill(world, 3);
}

// Fewer lines than rows: the thumb fills the track, and a press on it shows (the veil goes dark with the button down).
void InNotScrollingBar(World& world)
{
    InNotScrolling(world);
    ThePreviousBar(world);
}

void InScrolled(World& world)
{
    InRows(world, 6);
    ThePreviousBar(world);
    Scrolled(world, 10);
}

void InThumbDragged(World& world)
{
    InScrolled(world);
    LogOf(world).state = 2;
}

void InTopEdgeGrabbed(World& world)
{
    InRows(world, 6);
    LogOf(world).state = 1;
}

void InFilter(World& world)
{
    InRows(world, 6);
    OutFilter(world);
    InTheWindow(world, 6);
}

void InUnder(World& world)
{
    InRows(world, 6);
    ThePreviousBar(world);
}

void Buttons(World& world, float alpha)
{
    InRows(world, 6);
    LogOf(world).buttonsShown = 1;
    world.Hud().chatFrame.buttonsAlpha = alpha;
}
void ButtonsAlpha02(World& world)
{
    Buttons(world, -0.0f);
}
void ButtonsAlpha06(World& world)
{
    Buttons(world, 0.4f);
}
void ButtonsAlpha10(World& world)
{
    Buttons(world, 1.0f);
}
void ButtonsF2Off(World& world)
{
    Buttons(world, 1.0f);
    world.GameUi().chatModes.showChat = false;
}
void ButtonsChatOpen(World& world)
{
    Buttons(world, 1.0f);
    OpenTheInput(world);
}

void CrywolfOutside3(World& world)
{
    InRows(world, 6);
    world.Crywolf().stage = 3;
}
void CrywolfBa4(World& world)
{
    InRows(world, 6);
    world.Crywolf().stage = 4;
}
void CrywolfBa3(World& world)
{
    InTheWindow(world, 6, 0xba);
    Fill(world, 8);
    world.Crywolf().stage = 3;
}
void CrywolfZero4(World& world)
{
    InTheWindow(world, 6, 0);
    Fill(world, 8);
    world.Crywolf().stage = 4;
}

void OutAccents(World& world)
{
    OutsideTheWindow(world);
    Put(world, ChatNandu, ChatQuestion, 3);
    Put(world, ChatMana,
        "hola \xF1"
        "and\xFA",
        0);
    Put(world, "Zorzal", "una linea comun", 3);
}
void InAccents(World& world)
{
    OutAccents(world);
    InTheWindow(world, 6);
}

// ---- the input's states ---------------------------------------------------------------------------------------

void InputClosed(World& world)
{
    OutsideTheWindow(world);
    Fill(world, 3);
}

void InputOpenEmpty(World& world)
{
    InputClosed(world);
    OpenTheInput(world);
}

// "hola Ñandú" typed, the caret inside the text (the Windows EDIT draws it only where it falls short of the text's
// width: at the end of the text it is cut), and the draws' counter in one half of the blink (0x4684bc: +0x80 % 0x18 <
// 0xc is on).
void InputTyped(World& world, std::int32_t draws)
{
    InputOpenEmpty(world);
    TypeIn(world, "hola \xC3\x91"
                  "and\xC3\xBA");
    world.ChatInput().message.text.SetCursor(4);
    world.ChatInput().message.draws = draws;
}
void InputTypedCaretOn(World& world)
{
    InputTyped(world, 0);
}
void InputTypedCaretOff(World& world)
{
    InputTyped(world, 12);
}

void InputSelection(World& world)
{
    InputTyped(world, 0);
    world.ChatInput().message.text.Select(2, 5);
}

void InputScrolledToTheEnd(World& world)
{
    InputOpenEmpty(world);
    TypeIn(world, "esta es una linea larga que pasa de lo que cabe en el campo");
}

void InputWhisperField(World& world)
{
    InputOpenEmpty(world);
    Ui::ChatInputState& input = world.ChatInput();
    input.field = Ui::WhisperField;
    input.focus = Ui::ChatFocus::Whisper;
    constexpr std::array<std::string_view, 5> Names{"", "", "Zorzal", "", "Tordo"};
    for (std::size_t slot = 0; slot < Names.size(); ++slot)
        Ui::CopyIntoTheBuffer(input.whisperNames[slot], Names[slot]);
    input.whisperNameAt = 3;
    Ui::TypeInTheChat(input, "Hornero");
}

// The names at slots 0 to 4 with the last one visited empty (the chosen slot, 1, is skipped): 0x5aa9a0 measures the
// empty ones too, so 0x77f31b8 and 0x77f31bc end with the empty name's measure.
void InputWhisperLastEmpty(World& world)
{
    InputOpenEmpty(world);
    Ui::ChatInputState& input = world.ChatInput();
    input.field = Ui::WhisperField;
    input.focus = Ui::ChatFocus::Whisper;
    constexpr std::array<std::string_view, 5> Names{"Zorzal", "Hornero", "", "Tordo", ""};
    for (std::size_t slot = 0; slot < Names.size(); ++slot)
        Ui::CopyIntoTheBuffer(input.whisperNames[slot], Names[slot]);
    input.whisperNameAt = 1;
}

void InputWhisperNames(World& world)
{
    InputWhisperField(world);
    Ui::CopyIntoTheBuffer(world.ChatInput().whisperNames[0], ChatNandu);
    Ui::CopyIntoTheBuffer(world.ChatInput().whisperNames[1], ChatMana);
}

void InputWhisperModeOn(World& world)
{
    InputOpenEmpty(world);
    world.ChatInput().whisperMode = true;
}
void InputWhisperModeOff(World& world)
{
    InputOpenEmpty(world);
    world.ChatInput().whisperMode = false;
}

void InputOtherInput(World& world)
{
    InputClosed(world);
    world.ChatInput().otherInput = true;
}

void InputOtherInputShown(World& world)
{
    InputOtherInput(world);
    Ui::ShowTheChatFields(world.ChatInput(), 0);
}

// ---- the messages' states -------------------------------------------------------------------------------------

void MessagesEmpty(World& world)
{
    world.GameUi().chatModes.placement = 1;
}

void MessagesTypes(World& world)
{
    world.GameUi().chatModes.placement = 1;
    AreaRows(world, AllTypes);
}

void MessagesTypes6(World& world)
{
    world.GameUi().chatModes.placement = 1;
    constexpr std::array<std::int32_t, 6> Types{6, 3, 6, 5, 0, 3};
    AreaRows(world, Types);
}

void MessagesHoverFirstHalf(World& world)
{
    world.GameUi().chatModes.placement = 1;
    AHoverOnAnotherRow(world, 0);
}
void MessagesHoverSecondHalf(World& world)
{
    world.GameUi().chatModes.placement = 1;
    AHoverOnAnotherRow(world, 3);
}
void MessagesHoverOwnRow(World& world)
{
    world.GameUi().chatModes.placement = 1;
    AHoverOnAnotherRow(world, 0);
    Kernel::ActorState& hero = world.Hero();
    constexpr std::string_view Name = "Calandria";
    for (std::size_t at = 0; at < Name.size(); ++at)
        hero.name[at] = static_cast<std::byte>(Name[at]);
}
void MessagesHoverWithoutTheSafeZone(World& world)
{
    world.GameUi().chatModes.placement = 1;
    AHoverOnAnotherRow(world, 0);
    world.Hero().safeZone = 0;
}
void MessagesCrywolf3(World& world)
{
    MessagesTypes(world);
    world.Crywolf().stage = 3;
}
void MessagesCrywolf4(World& world)
{
    MessagesTypes(world);
    world.Crywolf().stage = 4;
}
void MessagesF2Off(World& world)
{
    MessagesTypes(world);
    world.GameUi().chatModes.showChat = false;
}
void MessagesAccents(World& world)
{
    world.GameUi().chatModes.placement = 1;
    Ui::MessageAreaState& area = world.States().chat.area;
    const auto first = static_cast<std::size_t>(area.firstShown);
    area.rows[first] = Ui::MessageAreaRow{.name = std::string(ChatNandu), .text = std::string(ChatQuestion), .type = 3};
    area.rows[first + 1] = Ui::MessageAreaRow{.name = std::string(ChatMana),
                                              .text = "hola \xF1"
                                                      "and\xFA",
                                              .type = 0};
    area.count = 120;
}

void NoticesSteady(World& world)
{
    world.GameUi().chatModes.placement = 0;
    Notices(world, 6, 6);
}
void NoticesBlinkFirstHalf(World& world)
{
    world.GameUi().chatModes.placement = 0;
    Notices(world, 6, 0);
    world.Hud().messageFrame.noticeBlink = 0;
}
void NoticesBlinkSecondHalf(World& world)
{
    NoticesBlinkFirstHalf(world);
    world.Hud().messageFrame.noticeBlink = 5;
}
void NoticesMixed(World& world)
{
    world.GameUi().chatModes.placement = 0;
    Notices(world, 6, 3);
    world.Hud().messageFrame.noticeBlink = 5;
}
void NoticesInTheWindow(World& world)
{
    NoticesMixed(world);
    world.GameUi().chatModes.placement = 1;
}
void NoticeOf256(World& world)
{
    world.GameUi().chatModes.placement = 0;
    Ui::MessageAreaState& area = world.States().chat.area;
    std::string text;
    for (std::size_t at = 0; at < 256; ++at)
        text.push_back(static_cast<char>('a' + at % 26));
    area.notices[0] = Ui::NoticeRow{.text = text, .highlighted = 1};
    area.noticeCount = 1;
}
void NoticesAccents(World& world)
{
    world.GameUi().chatModes.placement = 0;
    Ui::MessageAreaState& area = world.States().chat.area;
    area.notices[0] = Ui::NoticeRow{.text = std::string(ChatQuestion), .highlighted = 1};
    area.notices[1] = Ui::NoticeRow{.text = std::string(ChatNandu) + " " + std::string(ChatMana), .highlighted = 0};
    area.noticeCount = 2;
}

// ---- the lists --------------------------------------------------------------------------------------------------

constexpr Ui::Point Away{-100, -100};

// The arrows of the log in its window at 6 rows (frame 186, 420, 268 x 90: 0x45c460 sets the height before HoverOf), 13
// x 13 from x + width - 0x15, the up one at y - height + 8 and the down one at y - 0x15: the point 6 in from each
// one's corner.
constexpr Ui::Point ArrowUp{186 - 0x15 + 268 + 6, 420 - 90 + 8 + 6};
constexpr Ui::Point ArrowDown{186 - 0x15 + 268 + 6, 420 - 0x15 + 6};
// In the buttons' area (0xa0, 0x1b4, 0x140 x 0x32) under the three buttons: none is under the mouse.
constexpr Ui::Point BelowTheButtons{300, 460};

std::vector<ChatState> BuildChatStates()
{
    using enum ChatPiece;
    std::vector<ChatState> states{
        {.name = "log-out-empty", .piece = Log, .setUp = OutEmpty},
        {.name = "log-in-empty", .piece = Log, .setUp = InEmpty},
        {.name = "log-out-aged", .piece = Log, .setUp = OutAged},
        {.name = "log-out-age-ends", .piece = Log, .setUp = OutAgeEnds},
        {.name = "log-out-scrolled", .piece = Log, .setUp = OutScrolled},
        {.name = "log-out-types-a", .piece = Log, .setUp = OutTypesA},
        {.name = "log-out-types-b", .piece = Log, .setUp = OutTypesB},
        {.name = "log-out-name-11", .piece = Log, .setUp = OutName11},
        {.name = "log-out-selected-first-half", .piece = Log, .setUp = OutSelectedFirstHalf},
        {.name = "log-out-selected-second-half", .piece = Log, .setUp = OutSelectedSecondHalf},
        {.name = "log-out-filter", .piece = Log, .setUp = OutFilter},
        {.name = "log-out-f2-off", .piece = Log, .setUp = OutF2Off},
        {.name = "log-out-accents", .piece = Log, .setUp = OutAccents},
        {.name = "log-in-rows-3", .piece = Log, .setUp = InRows3},
        {.name = "log-in-rows-6", .piece = Log, .setUp = InRows6},
        {.name = "log-in-rows-30", .piece = Log, .setUp = InRows30},
        {.name = "log-in-alpha-02", .piece = Log, .setUp = InAlpha02},
        {.name = "log-in-alpha-08", .piece = Log, .setUp = InAlpha08},
        {.name = "log-in-not-scrolling", .piece = Log, .setUp = InNotScrolling},
        {.name = "log-in-scrolled", .piece = Log, .setUp = InScrolled},
        {.name = "log-in-thumb-hover", .piece = Log, .setUp = InScrolled, .mouse = {440, 310}},
        {.name = "log-in-thumb-dragged", .piece = Log, .setUp = InThumbDragged, .mouse = {440, 310}},
        {.name = "log-in-thumb-not-scrolling-hover", .piece = Log, .setUp = InNotScrollingBar, .mouse = {440, 310}},
        {.name = "log-in-thumb-not-scrolling-pressed",
         .piece = Log,
         .setUp = InNotScrollingBar,
         .mouse = {440, 310},
         .leftDown = true},
        {.name = "log-in-arrow-up-hover", .piece = Log, .setUp = InUnder, .mouse = ArrowUp},
        {.name = "log-in-arrow-up-pressed", .piece = Log, .setUp = InUnder, .mouse = ArrowUp, .leftDown = true},
        {.name = "log-in-arrow-down-hover", .piece = Log, .setUp = InUnder, .mouse = ArrowDown},
        {.name = "log-in-arrow-down-pressed", .piece = Log, .setUp = InUnder, .mouse = ArrowDown, .leftDown = true},
        {.name = "log-in-top-edge-grabbed", .piece = Log, .setUp = InTopEdgeGrabbed},
        {.name = "log-in-filter", .piece = Log, .setUp = InFilter},
        {.name = "log-in-accents", .piece = Log, .setUp = InAccents},
        {.name = "buttons-alpha-02", .piece = Log, .setUp = ButtonsAlpha02, .mouse = BelowTheButtons},
        {.name = "buttons-alpha-06", .piece = Log, .setUp = ButtonsAlpha06, .mouse = BelowTheButtons},
        {.name = "buttons-alpha-10", .piece = Log, .setUp = ButtonsAlpha10, .mouse = BelowTheButtons},
        {.name = "buttons-hover-1", .piece = Log, .setUp = ButtonsAlpha10, .mouse = {300, 425}},
        {.name = "buttons-hover-2", .piece = Log, .setUp = ButtonsAlpha10, .mouse = {318, 425}},
        {.name = "buttons-hover-3", .piece = Log, .setUp = ButtonsAlpha10, .mouse = {336, 425}},
        {.name = "buttons-pressed-1", .piece = Log, .setUp = ButtonsAlpha10, .mouse = {300, 425}, .leftDown = true},
        {.name = "buttons-pressed-2", .piece = Log, .setUp = ButtonsAlpha10, .mouse = {318, 425}, .leftDown = true},
        {.name = "buttons-pressed-3", .piece = Log, .setUp = ButtonsAlpha10, .mouse = {336, 425}, .leftDown = true},
        {.name = "buttons-f2-off", .piece = Log, .setUp = ButtonsF2Off, .mouse = BelowTheButtons},
        {.name = "buttons-f2-off-hover-1", .piece = Log, .setUp = ButtonsF2Off, .mouse = {300, 425}},
        {.name = "buttons-chat-open",
         .piece = Log,
         .setUp = ButtonsChatOpen,
         .mouse = {320, 425},
         .sameAs = "log-in-rows-6"},
        {.name = "crywolf-3-out", .piece = Log, .setUp = CrywolfOutside3},
        {.name = "crywolf-4-in", .piece = Log, .setUp = CrywolfBa4, .sameAs = "crywolf-3-out"},
        {.name = "crywolf-3-x-ba", .piece = Log, .setUp = CrywolfBa3},
        {.name = "crywolf-4-x-0", .piece = Log, .setUp = CrywolfZero4},
        {.name = "input-closed", .piece = Input, .setUp = InputClosed},
        {.name = "input-open-empty", .piece = Input, .setUp = InputOpenEmpty},
        {.name = "input-typed-caret-on", .piece = Input, .setUp = InputTypedCaretOn},
        {.name = "input-typed-caret-off", .piece = Input, .setUp = InputTypedCaretOff},
        {.name = "input-selection-2-5", .piece = Input, .setUp = InputSelection},
        {.name = "input-scrolled-to-the-end", .piece = Input, .setUp = InputScrolledToTheEnd},
        {.name = "input-whisper-field", .piece = Input, .setUp = InputWhisperField},
        {.name = "input-whisper-names", .piece = Input, .setUp = InputWhisperNames},
        {.name = "input-whisper-last-empty", .piece = Input, .setUp = InputWhisperLastEmpty},
        {.name = "input-whisper-mode-on", .piece = Input, .setUp = InputWhisperModeOn, .sameAs = "input-open-empty"},
        {.name = "input-whisper-mode-off", .piece = Input, .setUp = InputWhisperModeOff},
        {.name = "input-other-input", .piece = Input, .setUp = InputOtherInput},
        {.name = "input-other-input-shown",
         .piece = Input,
         .setUp = InputOtherInputShown,
         .sameAs = "input-open-empty"},
    };
    return states;
}

std::vector<ChatState> BuildMessageStates(std::deque<std::string>& names)
{
    struct Kind
    {
        std::string_view name;
        void (*setUp)(World&);
        Ui::Point mouse;
        bool game;
        // The kind it must draw as (the swap does not happen: the name says so).
        std::string_view sameAs = {};
    };
    const std::array<Kind, 18> kinds{{
        {"empty", MessagesEmpty, Away, true},
        {"area-types", MessagesTypes, Away, true},
        {"area-types-6", MessagesTypes6, Away, true},
        {"area-hover-first-half", MessagesHoverFirstHalf, {5, 30}, true},
        {"area-hover-second-half-no-swap", MessagesHoverSecondHalf, {5, 30}, true, "area-types"},
        {"area-hover-own-row-no-swap", MessagesHoverOwnRow, {5, 45}, true, "area-types"},
        {"area-hover-no-safe-zone-no-swap", MessagesHoverWithoutTheSafeZone, {5, 30}, true, "area-types"},
        {"area-crywolf-3", MessagesCrywolf3, Away, true},
        {"area-crywolf-4", MessagesCrywolf4, Away, true, "area-crywolf-3"},
        {"area-f2-off", MessagesF2Off, Away, true},
        {"area-accents", MessagesAccents, Away, true},
        {"notices-steady", NoticesSteady, Away, true},
        {"notices-blink-first-half", NoticesBlinkFirstHalf, Away, true},
        {"notices-blink-second-half", NoticesBlinkSecondHalf, Away, true},
        {"notices-mixed", NoticesMixed, Away, true},
        {"notices-in-the-window", NoticesInTheWindow, Away, true},
        {"notice-256-bytes", NoticeOf256, Away, true},
        {"notices-accents", NoticesAccents, Away, true},
    }};
    std::vector<ChatState> states;
    constexpr std::array<std::pair<ChatWhere, std::string_view>, 3> Wheres{
        {{ChatWhere::Game, "game"}, {ChatWhere::Login, "login"}, {ChatWhere::Selection, "selection"}}};
    for (const auto& [where, prefix] : Wheres)
    {
        for (const Kind& kind : kinds)
        {
            names.push_back(std::format("{}-{}", prefix, kind.name));
            const std::string_view name = names.back();
            std::string_view same;
            if (!kind.sameAs.empty())
            {
                names.push_back(std::format("{}-{}", prefix, kind.sameAs));
                same = names.back();
            }
            states.push_back(ChatState{.name = name,
                                       .piece = ChatPiece::Messages,
                                       .where = where,
                                       .setUp = kind.setUp,
                                       .mouse = kind.mouse,
                                       .sameAs = same});
        }
    }
    return states;
}
} // namespace

void AsTheGameEnters(Kernel::WorldState& world)
{
    world.GameUi().chatModes.placement = 0;
    world.Hud().chatFrame.x = -10;
    world.Hud().chatFrame.y = 0x65;
}

std::span<const ChatState> ChatStates()
{
    static const std::vector<ChatState> states = BuildChatStates();
    return states;
}

std::span<const ChatState> MessageStates()
{
    static std::deque<std::string> names;
    static const std::vector<ChatState> states = BuildMessageStates(names);
    return states;
}

namespace
{
void PrepareTheWorld(ChatScene& scene)
{
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.ClearEquipmentForEntry();
    own.life = 100;
    own.maxLife = 100;
    own.mana = 100;
    own.maxMana = 100;
    for (auto& keys : own.skillKeys)
        keys.fill(0xff);
}

std::string HexOf(std::string_view bytes)
{
    std::string hex;
    for (const char letter : bytes)
        hex += std::format("{:02x}", static_cast<unsigned>(static_cast<unsigned char>(letter)));
    return hex;
}

// What the draw wrote, as `AfterOf` of the scene's state now, and the bytes of the texts drawn from `from` to `to`.
std::string AfterOf(ChatScene& scene, std::size_t from, std::size_t to)
{
    const Kernel::HudState& hud = scene.world.Hud();
    const Ui::ChatLogFrame& frame = hud.chatFrame;
    const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };
    std::string widths;
    for (const std::int32_t width : hud.messageFrame.widths)
        widths += std::format("{},", width);
    std::string texts;
    const std::vector<std::string>& drawn = scene.text.Drawn();
    for (std::size_t at = from; at < to && at < drawn.size(); ++at)
        texts += (texts.empty() ? "" : ",") + (drawn[at].empty() ? std::string("-") : HexOf(drawn[at]));
    return std::format(
        "rand={:08x} font={} text={:08x} background={:08x} measure={}x{} log[{},{} {}x{} bar={:08x},{:08x},"
        "{:08x},{:08x},{:08x} blink={} buttons={:08x}] msg[area={} notice={} widths={:016x}] texts[{}]",
        scene.random.State(), static_cast<int>(hud.dcFont), Render::BitsOf(hud.textColors.text),
        Render::BitsOf(hud.textColors.background), hud.arrowsTextWidth, hud.arrowsTextHeight, frame.x, frame.y,
        frame.width, frame.height, bits(frame.barTop), bits(frame.barBottom), bits(frame.thumbY),
        bits(frame.thumbWidth), bits(frame.thumbHeight), frame.blink, bits(frame.buttonsAlpha),
        hud.messageFrame.areaBlink, hud.messageFrame.noticeBlink, Fnv1a64(std::as_bytes(std::span(widths))), texts);
}

// The HUD's frame, with the bar's documents as ports that only note the batch where the frame asks them, the duel's
// and the first window's stand-ins, and the seams of the top of ChatScenes.h read where the frame reaches them.
HudSeams TheHudFrame(ChatScene& scene)
{
    HudSeams seams;
    const auto note = [&scene](HudSeam& seam, bool keep = false)
    {
        if (seam.seen)
            return;
        seam = HudSeam{.seen = true,
                       .moment = std::nullopt,
                       .vertices = scene.sprites.Vertices().size(),
                       .texts = scene.text.Drawn().size(),
                       .handOff = HandOffOf(scene.sprites),
                       .after = AfterOf(scene, 0, 0)};
        if (keep)
            seam.moment = Moment{.batch = scene.sprites,
                                 .colors = scene.world.Hud().textColors,
                                 .font = scene.world.Hud().dcFont,
                                 .rand = scene.random.State()};
    };
    const DuelSeam duel(scene.world, [&] { note(seams.logIn, true); });
    const WindowsSeam windows(scene.world, [&](Ui::GameHudContext&) { note(seams.logOut); });
    OriginalBarPorts original(scene.mouse);
    Hud::BarPorts ports = *original.Ports();
    const auto zone = ports.inZone;
    const auto shown = ports.show;
    ports.inZone = [&](std::string_view name, int index)
    {
        if (name == Hud::BarZone::Experience && seams.barBackground.seen)
            note(seams.inputOut);
        return zone(name, index);
    };
    ports.show = [&](Hud::BarLayer layer, const Hud::BarView& view)
    {
        if (layer == Hud::BarLayer::Fondo)
            note(seams.barBackground, true);
        if (shown)
            shown(layer, view);
    };
    Ui::GameHudContext context = scene.Context();
    Hud::ModuleStates states = Session::HudModuleStatesOf(context.world);
    states.bar = &ports;
    const auto drawn = Hud::DrawTheHud(context, states);
    EXPECT_TRUE(drawn.HasValue()) << (drawn.HasValue() ? "" : drawn.Error());
    return seams;
}

void DrawTheMessagesOf(ChatScene& scene, ChatWhere where)
{
    Kernel::HudState& hud = scene.world.Hud();
    Chat::ChatRuntime& chat = scene.world.States().chat;
    if (where == ChatWhere::Game)
    {
        Ui::GameHudContext context = scene.Context();
        const Ui::HudCanvasScope canvas(context, Render::Canvas::LeftTop);
        Chat::DrawTheMessages(scene.world, chat, hud, scene.sprites, scene.text, context.mouse, true);
        return;
    }
    const Render::CanvasScope left(scene.sprites, Render::Canvas::Left);
    Chat::DrawTheMessages(scene.world, chat, hud, scene.sprites, scene.text, scene.mouse, false);
}

std::vector<DrawnVertex> Slice(const std::vector<DrawnVertex>& all, std::size_t from, std::size_t to)
{
    return {all.begin() + static_cast<std::ptrdiff_t>(from), all.begin() + static_cast<std::ptrdiff_t>(to)};
}

// The texts drawn between two seams, in the seam's after line.
std::string AfterBetween(ChatScene& scene, const HudSeam& from, const HudSeam& to)
{
    std::string after = to.after;
    const std::size_t texts = after.rfind(" texts[");
    after.resize(texts);
    std::string drawn;
    const std::vector<std::string>& all = scene.text.Drawn();
    for (std::size_t at = from.texts; at < to.texts && at < all.size(); ++at)
        drawn += (drawn.empty() ? "" : ",") + (all[at].empty() ? std::string("-") : HexOf(all[at]));
    return after + " texts[" + drawn + "]";
}

// A scene of `state` as the HUD's frame had it at `moment`: the world as the state sets it, the batch, the rand(), the
// DC's font and the text colours the frame had there.
void StandAt(ChatScene& scene, const ChatState& state, const Moment& moment)
{
    PrepareTheWorld(scene);
    AsTheGameEnters(scene.world);
    state.setUp(scene.world);
    scene.mouse = state.mouse;
    scene.leftDown = state.leftDown;
    scene.sprites = moment.batch;
    scene.random = Crt::CrtRandom(moment.rand);
    scene.world.Hud().textColors = moment.colors;
    scene.world.Hud().dcFont = moment.font;
}

// What the log leaves (stage 17), drawn alone from the frame's state at the duel score's port.
struct LogAlone
{
    std::vector<DrawnVertex> vertices;
    BatchHandOff out;
    std::string after;
};

LogAlone TheLogAlone(const ChatState& state, Core::PixelSize screen, const Tables::GameData& data, const Moment& in)
{
    ChatScene scene(data, screen);
    StandAt(scene, state, in);
    Ui::GameHudContext context = scene.Context();
    Kernel::WorldState& world = scene.world;
    Kernel::HudState& hud = world.Hud();
    {
        const Ui::HudCanvasScope canvas(context, world.GameUi().chatModes.placement == 1 ? Render::Canvas::Left
                                                                                         : Render::Canvas::LeftTop);
        Chat::DrawTheChatLog(world.States().chat.log, hud.chatFrame, world.GameUi().chatModes,
                             Chat::ChatLogDrawContext{.sprites = context.sprites,
                                                      .text = context.text,
                                                      .dcFont = hud.dcFont,
                                                      .textColors = hud.textColors,
                                                      .time = &world.Time()},
                             Chat::ChatLogDrawView{.mouseX = context.mouse.x,
                                                   .mouseY = context.mouse.y,
                                                   .leftDown = context.leftDown,
                                                   .chatOpen = world.GameUi().chatOpen,
                                                   .crywolfStage = world.Crywolf().stage,
                                                   .texts = context.texts});
    }
    const auto name = [&scene](std::optional<Render::TextureSlot> slot) { return ChatTextureName(scene.store, slot); };
    return LogAlone{.vertices = VerticesOf(scene.sprites, name),
                    .out = HandOffOf(scene.sprites),
                    .after = AfterOf(scene, 0, scene.text.Drawn().size())};
}

// What stage 21 draws and leaves.
struct CrywolfInterface
{
    BatchHandOff leaves;
    std::size_t vertices = 0;
    std::size_t texts = 0;
};

CrywolfInterface TheCrywolfInterfaceOf(const ChatState& state, Core::PixelSize screen, const Tables::GameData& data,
                                       const Render::SpriteBatch& before)
{
    ChatScene scene(data, screen);
    PrepareTheWorld(scene);
    AsTheGameEnters(scene.world);
    state.setUp(scene.world);
    scene.sprites = before;
    Ui::GameHudContext context = scene.Context();
    const auto drawn = Events::Crywolf::DrawTheCrywolfInterface(context);
    EXPECT_TRUE(drawn.HasValue()) << (drawn.HasValue() ? "" : drawn.Error());
    return CrywolfInterface{.leaves = HandOffOf(scene.sprites),
                            .vertices = scene.sprites.Vertices().size() - before.Vertices().size(),
                            .texts = scene.text.Drawn().size()};
}

// `after` without the text colour, which stage 18 writes before the frame's seam there.
std::string WithoutTheTextColor(std::string after)
{
    const std::size_t at = after.find(" text=");
    EXPECT_NE(at, std::string::npos);
    if (at != std::string::npos)
        after.replace(at + 6, 8, "--------");
    return after;
}
} // namespace

std::string HandOffText(const BatchHandOff& handOff)
{
    return std::format(
        "{:08x},{:08x},{:08x},{:08x} blend={} alphaTest={} texture={}", std::bit_cast<std::uint32_t>(handOff.color.red),
        std::bit_cast<std::uint32_t>(handOff.color.green), std::bit_cast<std::uint32_t>(handOff.color.blue),
        std::bit_cast<std::uint32_t>(handOff.color.alpha), static_cast<int>(handOff.blend), handOff.alphaTest ? 1 : 0,
        handOff.texture ? 1 : 0);
}

BatchHandOff TheCrywolfInterfaceLeaves(const ChatState& state, Core::PixelSize screen, const Tables::GameData& data,
                                       const Render::SpriteBatch& before)
{
    return TheCrywolfInterfaceOf(state, screen, data, before).leaves;
}

WindowsSeam::WindowsSeam(Kernel::WorldState& world, std::function<void(Ui::GameHudContext&)> seen)
    : m_world(world), m_inner(world.PanelTable().WindowOf(Ui::PartyPanel)), m_seen(std::move(seen))
{
    m_world.PanelTable().RegisterTheWindows(Ui::PartyPanel, *this);
}

WindowsSeam::~WindowsSeam()
{
    Ui::PanelTable& table = m_world.PanelTable();
    table.Unregister(*this);
    if (m_inner != nullptr)
        table.RegisterTheWindows(Ui::PartyPanel, *m_inner);
}

Core::Expected<void, std::string> WindowsSeam::Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                    Ui::PanelRegistry& panels)
{
    m_seen(context);
    if (m_inner == nullptr)
        return Core::Unexpected(std::string("the first window has no panel to give the turn to"));
    return m_inner->Draw(window, context, panels);
}

DuelSeam::DuelSeam(Kernel::WorldState& world, std::function<void()> seen)
    : m_world(world), m_inner(world.States().social.duelPorts.show)
{
    world.States().social.duelPorts.show =
        [this, seen = std::move(seen)](Social::DuelLayer layer, const Social::DuelView& view)
    {
        if (layer == Social::DuelLayer::Score)
            seen();
        if (m_inner)
            m_inner(layer, view);
    };
}

DuelSeam::~DuelSeam()
{
    m_world.States().social.duelPorts.show = m_inner;
}

DrawnChat DrawnChatState(const ChatState& state, Core::PixelSize screen, const Tables::GameData& data,
                         const std::function<void(ChatScene&)>& prepare)
{
    ChatScene scene(data, screen);
    PrepareTheWorld(scene);
    AsTheGameEnters(scene.world);
    state.setUp(scene.world);
    scene.mouse = state.mouse;
    scene.leftDown = state.leftDown;
    if (prepare)
        prepare(scene);
    const auto name = [&scene](std::optional<Render::TextureSlot> slot) { return ChatTextureName(scene.store, slot); };
    RecordedCase drawn{.name = std::string(state.name), .screen = screen};
    if (state.piece == ChatPiece::Messages)
    {
        DrawTheMessagesOf(scene, state.where);
        drawn.vertices = VerticesOf(scene.sprites, name);
        drawn.handOff = HandOffOf(scene.sprites);
        return DrawnChat{
            .drawn = std::move(drawn), .in = std::nullopt, .after = AfterOf(scene, 0, scene.text.Drawn().size())};
    }
    const HudSeams seams = TheHudFrame(scene);
    const bool log = state.piece == ChatPiece::Log;
    if (!seams.logIn.seen || !seams.logOut.seen || !seams.barBackground.seen || !seams.inputOut.seen)
    {
        ADD_FAILURE() << state.name << ": the HUD frame did not reach every seam";
        return DrawnChat{.drawn = std::move(drawn), .in = std::nullopt, .after = {}};
    }
    const std::vector<DrawnVertex> all = VerticesOf(scene.sprites, name);
    if (log)
    {
        // The log as it leaves: drawn alone from the batch, the font, the colours and the rand() of the duel score's
        // port, and checked against what the frame drew up to the first window's turn.
        LogAlone alone = TheLogAlone(state, screen, data, *seams.logIn.moment);
        ExpectTheSameVertices(Slice(all, 0, seams.logOut.vertices), alone.vertices);
        EXPECT_EQ(WithoutTheTextColor(AfterBetween(scene, HudSeam{}, seams.logOut)), WithoutTheTextColor(alone.after))
            << state.name;
        drawn.vertices = std::move(alone.vertices);
        drawn.handOff = alone.out;
        return DrawnChat{.drawn = std::move(drawn), .in = seams.logIn.handOff, .after = std::move(alone.after)};
    }
    // The input starts where stage 21 ends: no seam sits between them, so stage 21 runs on the bar background's batch.
    const CrywolfInterface crywolf = TheCrywolfInterfaceOf(state, screen, data, seams.barBackground.moment->batch);
    HudSeam start = seams.barBackground;
    start.vertices += crywolf.vertices;
    start.texts += crywolf.texts;
    drawn.vertices = Slice(all, start.vertices, seams.inputOut.vertices);
    drawn.handOff = seams.inputOut.handOff;
    return DrawnChat{
        .drawn = std::move(drawn), .in = crywolf.leaves, .after = AfterBetween(scene, start, seams.inputOut)};
}

std::vector<std::string> MessagesScript(ChatWhere where, Core::PixelSize screen, const Tables::GameData& data,
                                        std::vector<std::string>& handOffs)
{
    ChatScene scene(data, screen);
    PrepareTheWorld(scene);
    AsTheGameEnters(scene.world);
    if (where == ChatWhere::Game)
        scene.world.GameUi().chatModes.placement = 1;
    Kernel::WorldState& world = scene.world;
    Chat::ChatRuntime& chat = world.States().chat;
    const SixColumnMeasure measure;
    const auto name = [&scene](std::optional<Render::TextureSlot> slot) { return ChatTextureName(scene.store, slot); };
    std::vector<std::string> lines;
    const auto frame = [&](std::string_view note)
    {
        scene.sprites.Begin(screen);
        const std::size_t textsBefore = scene.text.Drawn().size();
        DrawTheMessagesOf(scene, where);
        const std::vector<DrawnVertex> drawn = VerticesOf(scene.sprites, name);
        std::string written;
        for (const DrawnVertex& vertex : drawn)
        {
            written += std::format("{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{}{};", vertex.bits[0],
                                   vertex.bits[1], vertex.bits[2], vertex.bits[3], vertex.color[0], vertex.color[1],
                                   vertex.color[2], vertex.color[3], vertex.texture, static_cast<int>(vertex.blend));
        }
        lines.push_back(std::format("{} vertices={} hash={:016x} area[count={} notices={} clock={} nclock={}] {}", note,
                                    drawn.size(), Fnv1a64(std::as_bytes(std::span(written))), chat.area.count,
                                    chat.area.noticeCount, chat.area.clock, chat.area.noticeClock,
                                    AfterOf(scene, textsBefore, scene.text.Drawn().size())));
        const BatchHandOff handOff = HandOffOf(scene.sprites);
        handOffs.push_back(std::format("{} {}", note, HandOffText(handOff)));
    };
    const auto step = [&](int times)
    {
        for (int at = 0; at < times; ++at)
        {
            const auto stepped = Chat::StepTheMessageClocks(world, chat, measure, screen);
            EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
        }
    };
    const auto add = [&](std::string_view who, std::string_view text, std::int32_t type)
    {
        const auto added = Chat::AddGameMessage(world, chat, measure, screen, who, text, type);
        EXPECT_TRUE(added.HasValue()) << (added.HasValue() ? "" : added.Error());
    };
    frame("first");
    add({}, "Primer texto del sistema", Ui::SystemMessage);
    frame("system");
    frame("system-idle");
    add(ChatNandu, ChatQuestion, 3);
    frame("chat");
    add({}, "Segundo texto, mas largo que el primero y que se parte en dos renglones por el medio", Ui::ErrorMessage);
    frame("error");
    Ui::AddNotice(chat.area, measure, world.Hud().dcFont, "Aviso del centro", 0);
    frame("notice");
    Ui::AddNotice(chat.area, measure, world.Hud().dcFont, "Aviso resaltado", 1);
    frame("notice-highlighted");
    for (int at = 0; at < 6; ++at)
    {
        step(1);
        frame("notice-blink");
    }
    world.GameUi().chatOpen = true;
    world.Hero().safeZone = 1;
    for (int at = 0; at < 6; ++at)
    {
        scene.mouse = {5 + at, 30};
        frame("hover-swap");
    }
    world.GameUi().chatOpen = false;
    scene.mouse = {-100, -100};
    step(146);
    for (int at = 0; at < 6; ++at)
    {
        step(1);
        frame("area-clock");
    }
    step(150);
    for (int at = 0; at < 6; ++at)
    {
        step(1);
        frame("notice-clock");
    }
    frame("end");
    return lines;
}
} // namespace Client::Tests

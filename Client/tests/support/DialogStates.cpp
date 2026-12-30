#include "Ui/Widget.h"
#include "support/DialogScenes.h"

#include "ChaosMix/ChaosMixState.h"
#include "ChaosMix/JewelBundleList.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Events/EventMapObject.h"
#include "Events/In/EventPackets.h"
#include "Events/EventsState.h"
#include "Guild/GuildDrawing.h"
#include "Guild/GuildState.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/ModuleStates.h"
#include "PersonalShop/PersonalShopWindow.h"
#include "Render/ScreenLayout.h"
#include "Tables/DialogTable.h"
#include "Tables/TextTable.h"
#include "Ui/ZenText.h"
#include "Items/ItemsState.h"
#include "Kernel/ActorState.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Protocol/Events/Events.h"
#include "support/SceneDataFiles.h"
#include "Render/Text/FontSet.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Social/SocialState.h"
#include "Tables/MoveRequirements.h"
#include "Tables/TablesState.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"

#include <cstdint>
#include <functional>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <string_view>
#include <string>
#include <optional>
#include <tuple>
#include <span>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::uint32_t PanelOpenedAt = 1000;

using Ui::Point;

// A name as the game keeps it: bytes, with the rest zero.
template <std::size_t Size> void NameOf(std::array<std::byte, Size>& name, std::string_view text)
{
    name = {};
    for (std::size_t at = 0; at < text.size() && at < Size; ++at)
        name[at] = static_cast<std::byte>(text[at]);
}

// The box's lines, one per 0x26 bytes of 0x7d36a98, and their count.
void SetRows(Ui::DialogBoxState& box, std::initializer_list<std::string_view> rows)
{
    box.rows.Clear();
    std::size_t row = 0;
    for (const std::string_view text : rows)
        box.rows.Put(row++ * Ui::DialogRowLetters, text);
    box.lineCount = static_cast<std::int32_t>(rows.size());
}

// The state a warning's two buttons are left in by 0x62845c's step (StepTheWarningButtons): 1 and 3, each one more with
// the mouse over it. The openers write (1, 3); the step is the only thing that moves them.
enum class Over : std::uint8_t
{
    Nothing,
    Yes,
    No,
};

void StepTheWarningButtons(Ui::DialogBoxState& box, Over over)
{
    box.buttons[0].state = over == Over::Yes ? 2 : 1;
    box.buttons[1].state = over == Over::No ? 4 : 3;
}

// The warning's step with the mouse inside the button it is over, by the step's own edges (OverTheWarningButton): the
// button's x + 0xd5 and y + 0x64 (0xd2 in 0xa3) from its corner, so that a real frame's step leaves the state this one
// writes.
void StepTheWarning(DialogSetup& setup, Over over)
{
    constexpr std::int32_t ButtonsX = 0xd5;
    constexpr std::int32_t ButtonsY = 0x64;
    constexpr std::int32_t ServerTimeButtonsY = 0xd2;
    constexpr std::int32_t Inside = 5;
    Ui::DialogBoxState& box = setup.world.DialogBox();
    StepTheWarningButtons(box, over);
    if (over == Over::Nothing)
        return;
    const Ui::DialogButton& button = box.buttons[over == Over::Yes ? 0 : 1];
    const std::int32_t top = setup.world.Dialogs().current == Ui::ServerTimeDialog ? ServerTimeButtonsY : ButtonsY;
    setup.mouse = Point{button.x + ButtonsX + Inside, button.y + top + Inside};
}

void Opened(const Core::Expected<void, std::string>& opened)
{
    EXPECT_TRUE(opened.HasValue()) << (opened.HasValue() ? std::string() : opened.Error());
}

void Add(std::vector<DialogState>& states, std::string name, DialogPiece piece, std::function<void(DialogSetup&)> open,
         std::optional<Core::PixelSize> screen = std::nullopt, std::string twin = {})
{
    states.push_back(DialogState{
        .name = std::move(name), .piece = piece, .open = std::move(open), .screen = screen, .twin = std::move(twin)});
}

// `twin` is the plain state this one is the hovered, pressed or lit version of.
void AddDialog(std::vector<DialogState>& states, std::string name, std::function<void(DialogSetup&)> open,
               std::string twin = {})
{
    Add(states, std::move(name), DialogPiece::Dialogs, std::move(open), std::nullopt, std::move(twin));
}

// The fields of the openers that are not exported (0x5ea127 and 0x5ece4c for the money box, 0x64fdb0 for the number
// box): the text buffers emptied, the chat closed and the field count.
void ClearTheFields(Kernel::WorldState& world, std::int32_t fieldCount)
{
    Ui::ResetTheTextBuffers(world.ChatInput(), false);
    world.GameUi().chatOpen = false;
    world.ChatInput().fieldCount = fieldCount;
}

// ---------------------------------------------------------------------------------------------------------------
// The Esc menu and the notices.

void AddTheEscapeMenu(std::vector<DialogState>& states)
{
    AddDialog(states, "menu-closed", [](DialogSetup&) {});
    AddDialog(states, "menu-open",
              [](DialogSetup& setup) { Ui::PushDialog(setup.world.Dialogs(), Ui::EscapeMenuDialog); });
    for (int row = 0; row < 5; ++row)
    {
        AddDialog(
            states, std::format("menu-row-{}-hovered", row),
            [row](DialogSetup& setup)
            {
                Ui::PushDialog(setup.world.Dialogs(), Ui::EscapeMenuDialog);
                setup.mouse = Point{0x110, 60 + 30 * row + 10};
            },
            "menu-open");
    }
}

// The 17 generic OKs (0x630818): with the mouse off the OK and over it.
void AddTheGenericOks(std::vector<DialogState>& states)
{
    constexpr std::array<std::int32_t, 17> Ids{0x70, 0x6f, 0x1a, 0x1c, 0x87, 0x88, 0x8f, 0x72, 0x79,
                                               0x7a, 0x7e, 0x74, 0x75, 0x85, 0x86, 0x89, 0x90};
    for (const std::int32_t id : Ids)
    {
        AddDialog(states, std::format("ok-{:02x}", id),
                  [id](DialogSetup& s) { Ui::PushDialog(s.world.Dialogs(), id); });
        AddDialog(
            states, std::format("ok-{:02x}-hovered", id),
            [id](DialogSetup& setup)
            {
                Ui::PushDialog(setup.world.Dialogs(), id);
                setup.mouse = Point{0x130, 0x70};
            },
            std::format("ok-{:02x}", id));
    }
}

void ThePartyInvitation(DialogSetup& setup, std::optional<Point> mouse)
{
    Kernel::WorldState& world = setup.world;
    Ui::PushDialog(world.Dialogs(), 0x77);
    Kernel::ActorState& dead = world.Actors()[3];
    dead.key = 0x8456;
    NameOf(dead.name, "Zorzal");
    Kernel::ActorState& inviter = world.Actors()[7];
    inviter.alive = true;
    inviter.key = 0x8456;
    NameOf(inviter.name, "\xD1"
                         "and\xFA");
    world.Party().requestKey = static_cast<std::int16_t>(0x8456);
    setup.mouse = mouse.value_or(Point{});
}

void TheTradeRequest(DialogSetup& setup, std::optional<Point> mouse)
{
    Ui::PushDialog(setup.world.Dialogs(), 0x78);
    NameOf(setup.world.Trade().otherName, "ABCDEFGHIJ");
    setup.mouse = mouse.value_or(Point{});
}

void TheWarRequest(DialogSetup& setup, std::uint8_t warType, std::optional<Point> mouse)
{
    Ui::PushDialog(setup.world.Dialogs(), 0x7f);
    setup.world.States().guild.rival = {'T', 'e', 'r', 'o', 's', '\0', 'x', 'x', '\0'};
    setup.world.States().guild.warType = warType;
    setup.mouse = mouse.value_or(Point{});
}

void AddTheRequests(std::vector<DialogState>& states)
{
    static constexpr Point YesHover{0x12f, 0x76};
    static constexpr Point NoHover{0x150, 0x70};
    AddDialog(states, "party-invitation", [](DialogSetup& s) { ThePartyInvitation(s, std::nullopt); });
    AddDialog(
        states, "party-invitation-yes-hovered", [](DialogSetup& s) { ThePartyInvitation(s, YesHover); },
        "party-invitation");
    AddDialog(
        states, "party-invitation-no-hovered", [](DialogSetup& s) { ThePartyInvitation(s, NoHover); },
        "party-invitation");
    AddDialog(states, "trade-request", [](DialogSetup& s) { TheTradeRequest(s, std::nullopt); });
    AddDialog(
        states, "trade-request-yes-hovered", [](DialogSetup& s) { TheTradeRequest(s, YesHover); }, "trade-request");
    AddDialog(states, "trade-request-no-hovered", [](DialogSetup& s) { TheTradeRequest(s, NoHover); }, "trade-request");
    for (const std::uint8_t warType : {std::uint8_t{0}, std::uint8_t{1}})
    {
        const std::string plain = std::format("war-request-type-{}", warType);
        AddDialog(states, plain, [warType](DialogSetup& s) { TheWarRequest(s, warType, std::nullopt); });
        AddDialog(
            states, plain + "-yes-hovered", [warType](DialogSetup& s) { TheWarRequest(s, warType, Point{0xf0, 0x70}); },
            plain);
        AddDialog(
            states, plain + "-no-hovered", [warType](DialogSetup& s) { TheWarRequest(s, warType, NoHover); }, plain);
    }
}

// The number boxes (0x7d and 0x95): the EDIT of [0x5763508] typed, its cursor inside the text (so that a caret is drawn
// where the blink shows it), with the draw counter in the caret's on or off half (`draws` mod 24 below 12 is on), or
// lit by a held arrow.
void TheNumberBox(DialogSetup& setup, std::int32_t id, std::string_view typed, std::int32_t draws, bool held)
{
    Ui::PushDialog(setup.world.Dialogs(), id);
    ClearTheFields(setup.world, 1);
    setup.world.GameUi().focusedList = -3;
    Ui::OldEdit& edit = setup.world.ChatInput().numberField;
    Ui::TypeInTheEdit(edit, typed);
    edit.text.SetCursor(3);
    edit.draws = draws;
    setup.arrowHeld = held;
}

void AddTheNumberBoxes(std::vector<DialogState>& states)
{
    for (const std::int32_t id : {0x7d, 0x95})
    {
        const std::string prefix = std::format("number-{:02x}", id);
        AddDialog(states, prefix + "-empty", [id](DialogSetup& s) { TheNumberBox(s, id, "", 0, false); });
        AddDialog(
            states, prefix + "-typed-caret-on", [id](DialogSetup& s) { TheNumberBox(s, id, "1234567", 0, false); },
            prefix + "-typed-caret-off");
        AddDialog(states, prefix + "-typed-caret-off",
                  [id](DialogSetup& s) { TheNumberBox(s, id, "1234567", 12, false); });
        AddDialog(
            states, prefix + "-held-arrow", [id](DialogSetup& s) { TheNumberBox(s, id, "1234567", 12, true); },
            prefix + "-typed-caret-off");
    }
}

// The money box (0x73): the text by 0x78abacc, with the amount typed in the EDIT of [0x5763504] (0x5ea127's fields).
void TheMoneyBox(DialogSetup& setup, std::int32_t mark, std::string_view typed, std::int32_t draws, bool cursorInside)
{
    Ui::PushDialog(setup.world.Dialogs(), 0x73);
    ClearTheFields(setup.world, 1);
    setup.world.ChatInput().typedMoney = 0;
    setup.world.Trade().field78abacc = mark;
    setup.world.ChatInput().dialogFieldLimit = 8;
    setup.world.ChatInput().moneyField = 1;
    Ui::OldEdit& edit = setup.world.ChatInput().dialogEdit;
    Ui::TypeInTheEdit(edit, typed);
    if (cursorInside)
        edit.text.SetCursor(3);
    edit.draws = draws;
}

void AddTheMoneyBoxes(std::vector<DialogState>& states)
{
    AddDialog(states, "money-empty", [](DialogSetup& s) { TheMoneyBox(s, 0, "", 0, false); });
    for (const std::int32_t mark : {0, 1, 2})
    {
        AddDialog(states, std::format("money-mark-{}-typed", mark),
                  [mark](DialogSetup& s) { TheMoneyBox(s, mark, "500000", 0, false); });
    }
    AddDialog(
        states, "money-typed-caret-on", [](DialogSetup& s) { TheMoneyBox(s, 0, "500000", 0, true); },
        "money-typed-caret-off");
    AddDialog(states, "money-typed-caret-off", [](DialogSetup& s) { TheMoneyBox(s, 0, "500000", 12, true); });
}

// ---------------------------------------------------------------------------------------------------------------
// The boxes with their rows (0x8a, 0x8c, 0x8d and the event boxes).

// "Aviso numero N del servidor MU" fits a row of its own.
std::string MessageOf(int rows)
{
    std::string text;
    for (int row = 1; row <= rows; ++row)
        text += std::format("{}Aviso numero {} del servidor MU", row == 1 ? "" : " ", row);
    return text;
}

// 0x8a through 0x632e30; hovered, the mouse over the OK and the dialogs' step (0x62d756) lighting it.
void TheMessageBox(DialogSetup& setup, int rows, bool hovered)
{
    Ui::OpenMessageBox(setup.world.DialogBox(), setup.world.Dialogs(), MessageOf(rows));
    if (hovered)
    {
        setup.mouse = Point{0x47 + 0xd5 + 5, 0x8c + 0x3c + 5};
        bool click = false;
        bool held = false;
        static_cast<void>(Ui::StepTheDialogButtons(setup.world.DialogBox(), setup.mouse, click, held));
    }
}

// A row of 0x26 bytes with no '\0' in it: the draw reads on into the next one (0x633300's strcpy). The rows are written
// by hand over the opener's: no opener of 0x8a leaves one (0x632c90 cuts the text at 0x26).
void TheSpillingMessageBox(DialogSetup& setup)
{
    Ui::OpenMessageBox(setup.world.DialogBox(), setup.world.Dialogs(), "x");
    Ui::DialogBoxState& box = setup.world.DialogBox();
    box.rows.Clear();
    constexpr std::string_view Long = "Una linea tan larga que se sale de su renglon";
    box.rows.Put(0, Long);
    box.lineCount = 2;
}

void AddTheMessageBoxes(std::vector<DialogState>& states)
{
    for (int rows = 1; rows <= 7; ++rows)
        AddDialog(states, std::format("message-{}-rows", rows),
                  [rows](DialogSetup& s) { TheMessageBox(s, rows, false); });
    AddDialog(states, "message-2-rows-ok-hovered", [](DialogSetup& s) { TheMessageBox(s, 2, true); }, "message-2-rows");
    AddDialog(states, "message-spills-into-the-next", TheSpillingMessageBox);
}

enum class PagedAt : std::uint8_t
{
    First,
    Middle,
    Last,
};

// 0x8c on a page: its text of two rows, the page and the last one. No opener of the game writes them out of a packet
// (the dialog is opened by its id and the step reads the page's text), so they are written by hand.
void ThePagedBox(DialogSetup& setup, PagedAt at, Point mouse, bool click)
{
    Kernel::WorldState& world = setup.world;
    Ui::PushDialog(world.Dialogs(), Ui::PagedDialog);
    SetRows(world.DialogBox(), {"Pagina de ayuda del servidor", "con el texto de esta pagina"});
    world.DialogBox().pageText = 2000;
    world.DialogBox().lastPage = 3;
    world.DialogBox().page = at == PagedAt::First ? 0 : at == PagedAt::Middle ? 1 : 3;
    setup.mouse = mouse;
    setup.click = click;
}

// The arrows: the left one goes dark on the first page and the right one on the last (their limits), and hovered,
// pressed one change the colour on a page where they work. At a limit an arrow stays dark, but the press still
// reaches the draw (and the frame's click, which after.txt keeps).
void AddThePagedBoxes(std::vector<DialogState>& states)
{
    static constexpr Point Left{0x100, 0xd0};
    static constexpr Point Right{0x180, 0xd0};
    static constexpr Point Away{0x140, 0x40};
    AddDialog(states, "paged-first", [](DialogSetup& s) { ThePagedBox(s, PagedAt::First, Away, false); });
    AddDialog(states, "paged-middle", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Away, false); });
    AddDialog(states, "paged-last", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Last, Away, false); });
    AddDialog(
        states, "paged-middle-left-hovered", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Left, false); },
        "paged-middle");
    AddDialog(
        states, "paged-middle-right-hovered", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Right, false); },
        "paged-middle");
    AddDialog(
        states, "paged-middle-left-pressed", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Left, true); },
        "paged-middle-left-hovered");
    AddDialog(
        states, "paged-middle-right-pressed", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Right, true); },
        "paged-middle-right-hovered");
    AddDialog(
        states, "paged-first-right-hovered", [](DialogSetup& s) { ThePagedBox(s, PagedAt::First, Right, false); },
        "paged-first");
    AddDialog(
        states, "paged-first-right-pressed", [](DialogSetup& s) { ThePagedBox(s, PagedAt::First, Right, true); },
        "paged-first-right-hovered");
    AddDialog(states, "paged-first-left-at-the-limit",
              [](DialogSetup& s) { ThePagedBox(s, PagedAt::First, Left, false); });
    AddDialog(states, "paged-first-left-pressed-at-the-limit",
              [](DialogSetup& s) { ThePagedBox(s, PagedAt::First, Left, true); });
    AddDialog(
        states, "paged-last-left-hovered", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Last, Left, false); },
        "paged-last");
    AddDialog(
        states, "paged-last-left-pressed", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Last, Left, true); },
        "paged-last-left-hovered");
    AddDialog(states, "paged-last-right-at-the-limit",
              [](DialogSetup& s) { ThePagedBox(s, PagedAt::Last, Right, false); });
    AddDialog(states, "paged-last-right-pressed-at-the-limit",
              [](DialogSetup& s) { ThePagedBox(s, PagedAt::Last, Right, true); });
}

// 0x8d through 0x632f70 over a Dialog.bmd record made for the state: `lines` rows (of "Aviso numero N del servidor MU",
// one per row) and `answers` answers (0 gives the "1) " and text 609 the opener writes). The mouse over the `hovered`th
// one, or none (-1). `empty` empties the first answer's row after the opener (no record leaves one: the opener
// writes "1) " first).
void TheAnswersBox(DialogSetup& setup, int lines, int answers, int hovered, bool empty)
{
    Kernel::WorldState& world = setup.world;
    Tables::DialogTable table(Tables::DialogCount);
    Tables::DialogRecord& record = table.front();
    const std::string text = MessageOf(lines);
    std::ranges::copy(text, record.text.begin());
    record.answerCount = answers;
    for (int answer = 0; answer < answers; ++answer)
    {
        const std::string line = std::format("Respuesta numero {}", answer + 1);
        std::ranges::copy(line, record.answers[static_cast<std::size_t>(answer)].begin());
    }
    Opened(Ui::OpenTheAnswersDialog(world.DialogBox(), world.Dialogs(), &table, &*setup.data.text, 0));
    Ui::DialogBoxState& box = world.DialogBox();
    if (empty && answers > 0)
        box.answers.Put(0, "");
    if (hovered >= 0)
    {
        // 0x632472..0x6324a6: ((7 - answers - rows) * 0x12) / 2 + 0x4c, no less than 0x46 in the 0x8d.
        const std::int32_t first = std::max(((7 - box.answerCount - box.lineCount) * Ui::DialogLineStep) / 2 + 0x4c,
                                            Ui::AnswersDialogTopMinimum);
        const std::int32_t top = first + (box.lineCount + hovered) * Ui::DialogLineStep;
        setup.mouse = Point{Ui::AnswersCenterX, top + 6};
    }
}

void AddTheAnswersBoxes(std::vector<DialogState>& states)
{
    for (const int answers : {0, 3, 10})
    {
        AddDialog(states, std::format("answers-{}", answers),
                  [answers](DialogSetup& s) { TheAnswersBox(s, 2, answers, -1, false); });
    }
    AddDialog(
        states, "answers-3-second-hovered", [](DialogSetup& s) { TheAnswersBox(s, 2, 3, 1, false); }, "answers-3");
    AddDialog(states, "answers-3-first-empty", [](DialogSetup& s) { TheAnswersBox(s, 2, 3, -1, true); });
    // The frame's rows grow with (lines + answers) · 0x12: 4 (the least) to 8 (7 lines and 10 answers).
    for (const auto& [name, lines, answers] : {std::tuple<std::string_view, int, int>{"frame-4-rows", 3, 3},
                                               {"frame-5-rows", 4, 5},
                                               {"frame-6-rows", 5, 6},
                                               {"frame-7-rows", 6, 7},
                                               {"frame-8-rows", 7, 10}})
    {
        AddDialog(states, std::format("answers-{}", name),
                  [lines, answers](DialogSetup& s) { TheAnswersBox(s, lines, answers, -1, false); });
    }
}

// One record of the 0x93 packet's scores: the 10-byte name (Windows-1252 bytes), then, from byte 12, the three numbers
// the boxes show (the points, the experience and the zen).
struct EventScore
{
    std::string_view name;
    std::uint32_t points = 0;
    std::uint32_t experience = 0;
    std::uint32_t zen = 0;
};

std::vector<std::byte> ScoresOf(std::initializer_list<EventScore> records)
{
    std::vector<std::byte> bytes(records.size() * 24);
    std::size_t at = 0;
    for (const EventScore& record : records)
    {
        for (std::size_t letter = 0; letter < record.name.size() && letter < 10; ++letter)
            bytes[at + letter] = static_cast<std::byte>(record.name[letter]);
        const std::array<std::uint32_t, 3> numbers{record.points, record.experience, record.zen};
        for (std::size_t number = 0; number < numbers.size(); ++number)
        {
            for (std::size_t byte = 0; byte < 4; ++byte)
                bytes[at + 12 + number * 4 + byte] = static_cast<std::byte>((numbers[number] >> (8 * byte)) & 0xffu);
        }
        at += 24;
    }
    return bytes;
}

// The event boxes (0x8b, 0x97 and 0x9b) opened as the session opens them: the 0x93 EventResult packet applied to the
// map's event object (0x4e4959 -> 0x40bd20, 0x40c0c0 or 0x404da0), which writes the OK button (SetTheResultButtons),
// the record count (+0x24), the rank (+0x28) and the records (+0x2c) and pushes the dialog. Devil Square (maps 9 and
// 32) with a count below 200 opens 0x8b; Blood Castle (maps 11 to 17) with 0xff opens 0x97 and Chaos Castle (18 to 23)
// with 0xfe opens 0x9b. No other opener reaches them, so there is no event box without its object.
struct EventResultPacket
{
    Events::EventMapKind kind = Events::EventMapKind::DevilSquare;
    std::int32_t map = 9;
    std::uint8_t rank = 0;
    std::uint8_t count = 0;
    std::vector<std::byte> scores;
};

void TheEventBox(DialogSetup& setup, const EventResultPacket& result, bool okHovered)
{
    Kernel::WorldState& world = setup.world;
    world.CurrentMap() = Maps::MapId{result.map};
    world.States().events.eventObject = Events::EventMapObject{.kind = result.kind};
    Crt::CrtRandom own{1};
    const Events::In::EventPacketContext context{.world = world,
                                                 .events = world.States().events,
                                                 .chat = world.States().chat,
                                                 .chaosMix = world.States().chaosMix,
                                                 .tables = world.States().tables,
                                                 .random = setup.random != nullptr ? *setup.random : own,
                                                 .texts = &*setup.data.text,
                                                 .items = &setup.data.items->table,
                                                 .measure = &setup.measure,
                                                 .screen = setup.screen};
    const auto applied = Events::In::ApplyEventPacket(
        Protocol::Events::EventResult{.rank = result.rank, .count = result.count, .scores = result.scores}, context);
    EXPECT_TRUE(applied.HasValue()) << (applied.HasValue() ? std::string() : applied.Error());
    EXPECT_TRUE(applied.HasValue() && !applied.Value().discarded.has_value());
    EXPECT_NE(world.Dialogs().current, 0);
    if (!okHovered)
        return;
    // The OK the packet wrote, [x + 0xd5, y + 0x3c] on the 0xfc frame, and the dialogs' step (0x62d756) lighting it.
    const Ui::DialogButton& ok = world.DialogBox().buttons[0];
    setup.mouse = Point{ok.x + 0xd5 + 5, ok.y + 0x3c + 5};
    bool click = false;
    bool held = false;
    static_cast<void>(Ui::StepTheDialogButtons(world.DialogBox(), setup.mouse, click, held));
}

void AddTheEventBoxes(std::vector<DialogState>& states)
{
    using Events::EventMapKind;
    const auto devil = [](std::uint8_t rank, std::initializer_list<EventScore> records)
    {
        return EventResultPacket{.kind = EventMapKind::DevilSquare,
                                 .map = 9,
                                 .rank = rank,
                                 .count = static_cast<std::uint8_t>(records.size()),
                                 .scores = ScoresOf(records)};
    };
    const auto castle = [](EventMapKind kind, std::int32_t map, std::uint8_t count, std::uint8_t rank)
    {
        return EventResultPacket{.kind = kind,
                                 .map = map,
                                 .rank = rank,
                                 .count = count,
                                 .scores = ScoresOf({{"Heroe", 12000, 450000, 90000}})};
    };
    // The records: the own one first (record 0 goes in the last row), then the ranking.
    const std::initializer_list<EventScore> ranking{{"Heroe", 800, 120000, 30000},
                                                    {"\xD1"
                                                     "and\xFA",
                                                     1500, 300000, 60000},
                                                    {"Zorzal", 900, 150000, 40000}};
    const EventResultPacket threeRows = devil(2, ranking);
    AddDialog(states, "event-8b-devil-square", [threeRows](DialogSetup& s) { TheEventBox(s, threeRows, false); });
    AddDialog(
        states, "event-8b-devil-square-ok-hovered", [threeRows](DialogSetup& s) { TheEventBox(s, threeRows, true); },
        "event-8b-devil-square");
    const EventResultPacket oneRow = devil(1, {{"Heroe", 800, 120000, 30000}});
    AddDialog(states, "event-8b-devil-square-1-record", [oneRow](DialogSetup& s) { TheEventBox(s, oneRow, false); });
    for (const std::uint8_t rank : {std::uint8_t{5}, std::uint8_t{0}})
    {
        const std::string result = rank != 0 ? "won" : "lost";
        const EventResultPacket blood = castle(EventMapKind::BloodCastle, 11, 0xff, rank);
        const EventResultPacket chaos = castle(EventMapKind::ChaosCastle, 18, 0xfe, rank);
        AddDialog(states, "event-97-blood-castle-" + result, [blood](DialogSetup& s) { TheEventBox(s, blood, false); });
        AddDialog(states, "event-9b-chaos-castle-" + result, [chaos](DialogSetup& s) { TheEventBox(s, chaos, false); });
        if (rank != 0)
        {
            AddDialog(
                states, "event-97-blood-castle-won-ok-hovered",
                [blood](DialogSetup& s) { TheEventBox(s, blood, true); }, "event-97-blood-castle-won");
            AddDialog(
                states, "event-9b-chaos-castle-won-ok-hovered",
                [chaos](DialogSetup& s) { TheEventBox(s, chaos, true); }, "event-9b-chaos-castle-won");
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The yes/no questions, the shop's box and the confirm box.

// Text.bmd of the data has 1865 and 2020 empty, so that 0xa9's and 0xaa's rows would be no rows: the table the two
// dialogs open over has both records filled (as 0x8d's Dialog.bmd record is made). Each fits a row of 0x26 bytes.
const Tables::TextTable& NoticeTexts()
{
    static const Tables::TextTable Texts =
        MakeTextTable({{1865, "Quieres bendecir el objeto?"}, {2020, "Aviso del castillo"}});
    return Texts;
}

// The yes/no dialog `id` through the opener its callers use, with the texts of Text.bmd they pass (the lines and the
// first text), and then what the callers write after it: the warning's kind (0x78abb14) and, in the buttons, what the
// step leaves. The dialogs' item (0x78a59c8) is the fruit the 0x96 and 0xa8 name.
//   0x94: the purchase (1 line, text 1100) or the changed trade (4 lines, 0x173); 0x96: the fruit (1, 0x178); 0x98: the
//   sale (3, 0x218) or the mix (1, 0x21b); 0x99: the price warning (2 lines, 1132, with the zen); 0xa3: the jewel mix
//   question; 0xa8: the luck (1, 0x76e); 0xa9: the bless (1, 0x749); 0xaa: the castle notice (1, 2020).
void OpenTheWarning(DialogSetup& setup, std::int32_t id, std::int32_t kind, Over over)
{
    Kernel::WorldState& world = setup.world;
    Ui::DialogBoxState& box = world.DialogBox();
    Ui::DialogState& dialogs = world.Dialogs();
    const Tables::TextTable* texts = &*setup.data.text;
    Kernel::ItemState& dialogItem = world.States().items.dialogItem;
    if (id == Ui::ItemNameDialog || id == Ui::ItemNameWithLuckDialog)
    {
        dialogItem.id = 0x1a0f;
        dialogItem.scalar1Low = 0;
    }
    switch (id)
    {
    case 0x94:
        Opened(kind == 5 ? Ui::OpenTextDialog(box, dialogs, texts, 1, 1100, id)
                         : Ui::OpenTextDialog(box, dialogs, texts, 4, 0x173, id));
        break;
    case Ui::ItemNameDialog:
        Opened(Ui::OpenTextDialog(box, dialogs, texts, 1, 0x178, id, &dialogItem));
        break;
    case 0x98:
        Opened(kind == 2 ? Ui::OpenTextDialog(box, dialogs, texts, 1, 0x21b, id)
                         : Ui::OpenTextDialog(box, dialogs, texts, 3, 0x218, id));
        break;
    case Ui::MoneyTextDialog:
        Opened(Ui::OpenTheMoneyTextDialog(box, dialogs, texts, 2, 1132, Ui::FormatZen(1000)));
        break;
    case Ui::ServerTimeDialog:
    {
        const Ui::DialogTextArguments arguments{
            .jewelMode = 0, .jewelKind = 1, .jewelCount = 10, .jewelLevel = 0, .jewelPrice = 500000};
        Opened(Ui::OpenTextDialog(box, dialogs, texts, 0, 0, id, nullptr, &arguments));
        break;
    }
    case Ui::ItemNameWithLuckDialog:
        Opened(Ui::OpenTextDialog(box, dialogs, texts, 1, 0x76e, id, &dialogItem));
        break;
    case 0xa9:
        Opened(Ui::OpenTextDialog(box, dialogs, &NoticeTexts(), 1, 0x749, id));
        break;
    default:
        Opened(Ui::OpenTextDialog(box, dialogs, &NoticeTexts(), 1, 0x7e4, id));
        break;
    }
    world.Trade().warningKind = kind;
    StepTheWarning(setup, over);
}

void AddTheWarnings(std::vector<DialogState>& states)
{
    for (const std::int32_t id : {0x94, 0x96, 0x98, 0x99})
    {
        for (std::int32_t kind = 0; kind <= 6; ++kind)
        {
            AddDialog(states, std::format("warning-{:02x}-kind-{}", id, kind),
                      [id, kind](DialogSetup& s) { OpenTheWarning(s, id, kind, Over::Nothing); });
        }
        AddDialog(
            states, std::format("warning-{:02x}-kind-0-yes-hovered", id),
            [id](DialogSetup& s) { OpenTheWarning(s, id, 0, Over::Yes); }, std::format("warning-{:02x}-kind-0", id));
        AddDialog(
            states, std::format("warning-{:02x}-kind-0-no-hovered", id),
            [id](DialogSetup& s) { OpenTheWarning(s, id, 0, Over::No); }, std::format("warning-{:02x}-kind-0", id));
    }
}

// The mix title that 0x7d2dc98 (and the cape's 0x7d2dc9d) choose, before the rows of a warning of kind 2.
void TheMixTitle(DialogSetup& setup, std::int32_t id, std::int32_t kind, std::int32_t cape)
{
    OpenTheWarning(setup, id, 2, Over::Nothing);
    setup.world.States().chaosMix.mixKind = kind;
    setup.world.States().chaosMix.mixCapeKind = cape;
}

void AddTheMixTitles(std::vector<DialogState>& states)
{
    // The cape of another layer with the kind 0x1c stops in the original's draw (0x6327eb), and no other state does.
    constexpr std::array<std::pair<std::int32_t, std::int32_t>, 19> Kinds{{{-3, 0},
                                                                           {4, 0},
                                                                           {0xb, 0},
                                                                           {0xc, 0},
                                                                           {0x16, 0},
                                                                           {0x17, 0},
                                                                           {0xf, 0},
                                                                           {0x10, 0},
                                                                           {0x11, 0},
                                                                           {0x19, 0},
                                                                           {0x1a, 0},
                                                                           {0x1b, 0},
                                                                           {0x1c, 3},
                                                                           {0x1c, 4},
                                                                           {0x18, 0},
                                                                           {5, 0},
                                                                           {0x1c, 2},
                                                                           {0x1c, 5},
                                                                           {6, 0}}};
    for (const auto& [kind, cape] : Kinds)
    {
        AddDialog(states, std::format("mix-title-0x98-kind-{}-cape-{}", kind, cape),
                  [kind, cape](DialogSetup& s) { TheMixTitle(s, 0x98, kind, cape); });
    }
    for (const std::int32_t kind : {-3, 0x18})
    {
        AddDialog(states, std::format("mix-title-0xa3-kind-{}", kind),
                  [kind](DialogSetup& s) { TheMixTitle(s, 0xa3, kind, 0); });
    }
}

// 0x9a through 0x6333e9's opener with the packet's two texts (the buttons at y 0x78 are the opener's), the item
// 0x78a59c8 holds (0xff: none) and the kind.
void TheChaosCastleQuestion(DialogSetup& setup, std::uint32_t item, std::int32_t kind, Over over)
{
    Kernel::WorldState& world = setup.world;
    world.States().items.dialogItem.scalar1Low = item;
    const std::array<std::string_view, 2> texts{"entrar", "al castillo del caos"};
    Opened(Ui::OpenTheChaosCastleDialog(world.DialogBox(), world.Dialogs(), texts));
    world.Trade().warningKind = kind;
    StepTheWarning(setup, over);
}

// 0x9a, 0xa3, 0xa9 and 0xaa, each with its buttons as the opener leaves them and with the mouse over each.
void AddTheOtherQuestions(std::vector<DialogState>& states)
{
    for (const std::uint32_t item : {0xffu, 0x28u})
    {
        for (const std::int32_t kind : {0, 3})
        {
            const std::string plain = std::format("question-9a-item-{:02x}-kind-{}", item, kind);
            AddDialog(states, plain,
                      [item, kind](DialogSetup& s) { TheChaosCastleQuestion(s, item, kind, Over::Nothing); });
            AddDialog(
                states, plain + "-yes-hovered",
                [item, kind](DialogSetup& s) { TheChaosCastleQuestion(s, item, kind, Over::Yes); }, plain);
            AddDialog(
                states, plain + "-no-hovered",
                [item, kind](DialogSetup& s) { TheChaosCastleQuestion(s, item, kind, Over::No); }, plain);
        }
    }
    for (const std::int32_t kind : {0, 3, 4})
    {
        AddDialog(states, std::format("question-a3-kind-{}", kind),
                  [kind](DialogSetup& s) { OpenTheWarning(s, Ui::ServerTimeDialog, kind, Over::Nothing); });
    }
    AddDialog(
        states, "question-a3-kind-0-yes-hovered",
        [](DialogSetup& s) { OpenTheWarning(s, Ui::ServerTimeDialog, 0, Over::Yes); }, "question-a3-kind-0");
    for (const std::int32_t kind : {0, 6})
    {
        AddDialog(states, std::format("question-a9-kind-{}", kind),
                  [kind](DialogSetup& s) { OpenTheWarning(s, 0xa9, kind, Over::Nothing); });
    }
    AddDialog(
        states, "question-a9-kind-0-no-hovered", [](DialogSetup& s) { OpenTheWarning(s, 0xa9, 0, Over::No); },
        "question-a9-kind-0");
    AddDialog(states, "question-aa", [](DialogSetup& s) { OpenTheWarning(s, 0xaa, 0, Over::Nothing); });
    AddDialog(
        states, "question-aa-yes-hovered", [](DialogSetup& s) { OpenTheWarning(s, 0xaa, 0, Over::Yes); },
        "question-aa");
    AddDialog(
        states, "question-aa-no-hovered", [](DialogSetup& s) { OpenTheWarning(s, 0xaa, 0, Over::No); }, "question-aa");
}

// 0xa8: the luck question, its three buttons as the opener leaves them: the first and the second in the states 1 and
// 3 (the step's), the third in 5. Its buttons are drawn from their boxes whatever their state, so the mouse over them
// does not change a quad: there is one state.
void AddTheLuckQuestions(std::vector<DialogState>& states)
{
    AddDialog(states, "question-a8",
              [](DialogSetup& s) { OpenTheWarning(s, Ui::ItemNameWithLuckDialog, 0, Over::Nothing); });
}

// 0x91, the personal shop's title or price box, opened by 0x5eba70's opener (OpenTheShopDialog), which builds the EDIT.
void TheShopBox(DialogSetup& setup, std::int32_t mode, std::string_view typed, Point mouse)
{
    PersonalShop::OpenTheShopDialog(setup.world, mode);
    Ui::TypeInTheEdit(setup.world.ChatInput().dialogEdit, typed);
    setup.mouse = mouse;
}

void AddTheShopBoxes(std::vector<DialogState>& states)
{
    static constexpr Point Away{0x140, 0x40};
    AddDialog(states, "shop-title-empty", [](DialogSetup& s) { TheShopBox(s, PersonalShop::ShopTitleMode, "", Away); });
    AddDialog(states, "shop-title-typed",
              [](DialogSetup& s)
              {
                  TheShopBox(s, PersonalShop::ShopTitleMode,
                             "Puesto de \xC3\x91"
                             "and\xC3\xBA",
                             Away);
              });
    AddDialog(states, "shop-title-short",
              [](DialogSetup& s) { TheShopBox(s, PersonalShop::ShopTitleMode, "Puesto", Away); });
    AddDialog(states, "shop-price-empty", [](DialogSetup& s) { TheShopBox(s, PersonalShop::ShopPriceMode, "", Away); });
    AddDialog(states, "shop-price-typed",
              [](DialogSetup& s) { TheShopBox(s, PersonalShop::ShopPriceMode, "250000", Away); });
    AddDialog(
        states, "shop-title-ok-hovered", [](DialogSetup& s)
        { TheShopBox(s, PersonalShop::ShopTitleMode, "Puesto", Point{0xff, 0xa0}); }, "shop-title-short");
    AddDialog(
        states, "shop-title-cancel-hovered", [](DialogSetup& s)
        { TheShopBox(s, PersonalShop::ShopTitleMode, "Puesto", Point{0x14a, 0xa0}); }, "shop-title-short");
    AddDialog(
        states, "shop-price-ok-hovered", [](DialogSetup& s)
        { TheShopBox(s, PersonalShop::ShopPriceMode, "250000", Point{0xff, 0xa0}); }, "shop-price-typed");
}

// 0x9c: 0x471ae0's confirm box, opened by 0x4716e0's opener (OpenTheConfirmBox) with a text that wraps to `rows` lines
// of its 25 bytes and `buttons` buttons (0, 1 or 2). The mouse over a button is at its row, which is `rows` lines of
// the screen's font step plus 2 below the box's top (the draw's own arithmetic), at this state's screen.
std::string ConfirmText(int rows)
{
    std::string text;
    for (int row = 1; row <= rows; ++row)
        text += std::format("Linea {} de la confirmacion", row).substr(0, 25);
    return text;
}

int ConfirmButtonRowY(Core::PixelSize screen, int rows)
{
    const int step = Render::Text::FontStepFor(Render::ScreenLayout::For(screen)) + 2;
    return step * rows + 140 + 6;
}

// Inside the yes [0xff, 0x133], the no [0x14a, 0x17e] and the lone OK [0x127, 0x15b].
constexpr int YesX = 0x110;
constexpr int NoX = 0x160;
constexpr int OkX = 0x140;

void TheConfirmBox(DialogSetup& setup, std::int32_t buttons, int rows, std::optional<int> mouseX)
{
    // The opener answers whether it opened: it does for one or two buttons and not for none.
    EXPECT_EQ(PersonalShop::OpenTheConfirmBox(setup.world.States().social.confirmBox, setup.world.Dialogs(), 1000,
                                              ConfirmText(rows), buttons),
              buttons > 0);
    if (mouseX.has_value())
        setup.mouse = Point{*mouseX, ConfirmButtonRowY(setup.screen, rows)};
}

void AddTheConfirmBoxes(std::vector<DialogState>& states)
{
    AddDialog(states, "confirm-two-buttons-1-row", [](DialogSetup& s) { TheConfirmBox(s, 2, 1, std::nullopt); });
    AddDialog(states, "confirm-two-buttons-2-rows", [](DialogSetup& s) { TheConfirmBox(s, 2, 2, std::nullopt); });
    AddDialog(states, "confirm-two-buttons-5-rows", [](DialogSetup& s) { TheConfirmBox(s, 2, 5, std::nullopt); });
    AddDialog(
        states, "confirm-two-buttons-yes-hovered", [](DialogSetup& s) { TheConfirmBox(s, 2, 2, YesX); },
        "confirm-two-buttons-2-rows");
    AddDialog(
        states, "confirm-two-buttons-no-hovered", [](DialogSetup& s) { TheConfirmBox(s, 2, 2, NoX); },
        "confirm-two-buttons-2-rows");
    AddDialog(
        states, "confirm-two-buttons-5-rows-yes-hovered", [](DialogSetup& s) { TheConfirmBox(s, 2, 5, YesX); },
        "confirm-two-buttons-5-rows");
    AddDialog(states, "confirm-one-button", [](DialogSetup& s) { TheConfirmBox(s, 1, 1, std::nullopt); });
    AddDialog(
        states, "confirm-one-button-hovered", [](DialogSetup& s) { TheConfirmBox(s, 1, 1, OkX); },
        "confirm-one-button");
    AddDialog(states, "confirm-no-buttons", [](DialogSetup& s) { TheConfirmBox(s, 0, 0, std::nullopt); });
}

// The dialog's 3D item: the cursor's, or the dialog's (0x633222 and 0x633249), with the dialog opened as its callers
// do.
void TheDialogItem(DialogSetup& setup, std::int32_t id, std::int32_t kind)
{
    Kernel::ItemState& cursor = setup.world.Cursor().item;
    cursor.id = 0x0003;
    cursor.scalar1Low = 0x18;
    Kernel::ItemState& dialogItem = setup.world.States().items.dialogItem;
    dialogItem.id = 0x1a0f;
    dialogItem.scalar1Low = 0;
    OpenTheWarning(setup, id, kind, Over::Nothing);
}

void AddTheDialogItems(std::vector<DialogState>& states)
{
    for (const std::int32_t id : {0x94, 0x96, 0x98, 0x99, 0xa8})
    {
        for (const std::int32_t kind : {1, 5})
        {
            Add(states, std::format("item-{:02x}-kind-{}", id, kind), DialogPiece::Item,
                [id, kind](DialogSetup& s) { TheDialogItem(s, id, kind); });
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The chaos box mode and the jewel mix.

// The chaos box mode (0x8e) and the jewel dialogs: opened by id (0x6236f0, through PushDialog), with the jewel mix's
// state (0x6c62e0 and the bundle list) as the mix's steps leave it.
void TheChaosMode(DialogSetup& setup, Point mouse)
{
    Ui::PushDialog(setup.world.Dialogs(), 0x8e);
    setup.mouse = mouse;
}

void AddTheChaosModes(std::vector<DialogState>& states)
{
    AddDialog(states, "chaos-mode", [](DialogSetup& s) { TheChaosMode(s, Point{0, 0}); });
    AddDialog(
        states, "chaos-mode-first-hovered", [](DialogSetup& s) { TheChaosMode(s, Point{300, 200}); }, "chaos-mode");
    AddDialog(
        states, "chaos-mode-second-hovered", [](DialogSetup& s) { TheChaosMode(s, Point{300, 290}); }, "chaos-mode");
    AddDialog(states, "chaos-mode-second-edge", [](DialogSetup& s) { TheChaosMode(s, Point{395, 310}); }, "chaos-mode");
}

void TheJewelDialog(DialogSetup& setup, std::int32_t id, Point mouse)
{
    Ui::PushDialog(setup.world.Dialogs(), id);
    setup.mouse = mouse;
}

void AddTheJewelMenus(std::vector<DialogState>& states)
{
    AddDialog(states, "jewel-menu", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{0, 0}); });
    AddDialog(
        states, "jewel-menu-mix-hovered", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{300, 200}); },
        "jewel-menu");
    AddDialog(
        states, "jewel-menu-unmix-hovered", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{300, 265}); },
        "jewel-menu");
    AddDialog(
        states, "jewel-menu-unmix-edge", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{395, 290}); },
        "jewel-menu");
    AddDialog(
        states, "jewel-menu-cancel-hovered", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{300, 330}); },
        "jewel-menu");
}

// 0xa2 with `kind` chosen (0 bless, 1 soul, 0xff none).
void TheJewelChoice(DialogSetup& setup, std::uint8_t kind, Point mouse)
{
    TheJewelDialog(setup, 0xa2, mouse);
    setup.world.States().chaosMix.jewels.kind = kind;
}

void AddTheJewelChoices(std::vector<DialogState>& states)
{
    // The kinds are 80 wide from x 235 and 325 at y 185 to 210 (the draw's own boxes, edges included).
    AddDialog(states, "jewel-choice-none", [](DialogSetup& s) { TheJewelChoice(s, 0xff, Point{0, 0}); });
    AddDialog(
        states, "jewel-choice-none-kind-hovered", [](DialogSetup& s) { TheJewelChoice(s, 0xff, Point{275, 195}); },
        "jewel-choice-none");
    AddDialog(states, "jewel-choice-bless", [](DialogSetup& s) { TheJewelChoice(s, 0, Point{0, 0}); });
    AddDialog(states, "jewel-choice-soul", [](DialogSetup& s) { TheJewelChoice(s, 1, Point{0, 0}); });
    AddDialog(
        states, "jewel-choice-bless-soul-hovered", [](DialogSetup& s) { TheJewelChoice(s, 0, Point{365, 195}); },
        "jewel-choice-bless");
    for (int bundle = 0; bundle < 3; ++bundle)
    {
        AddDialog(
            states, std::format("jewel-choice-soul-bundle-{}-hovered", bundle),
            [bundle](DialogSetup& s) { TheJewelChoice(s, 1, Point{300, 235 + 45 * bundle}); }, "jewel-choice-soul");
    }
    AddDialog(
        states, "jewel-choice-soul-cancel-hovered", [](DialogSetup& s) { TheJewelChoice(s, 1, Point{300, 380}); },
        "jewel-choice-soul");
}

// 0xa4 with `kind` chosen, `bundles` bundles (from the cell 3 on) scrolled to `scroll` and the `chosen`th one (from 1).
void TheJewelUnmix(DialogSetup& setup, std::uint8_t kind, int bundles, int scroll, int chosen, Point mouse)
{
    Kernel::WorldState& world = setup.world;
    TheJewelDialog(setup, 0xa4, mouse);
    world.States().chaosMix.jewels.kind = kind;
    for (const std::size_t cell : {3u, 9u, 63u})
        world.Inventory().cells[cell].id = 0xffff;
    ChaosMix::JewelBundleList& list = world.States().chaosMix.jewels.bundles;
    for (int bundle = 0; bundle < bundles; ++bundle)
        ChaosMix::AddTheBundle(list, 8 + bundle * 2, static_cast<std::uint8_t>(bundle % 3));
    list.scroll = scroll;
    list.selection = chosen;
}

void AddTheJewelUnmixes(std::vector<DialogState>& states)
{
    AddDialog(states, "jewel-unmix-none", [](DialogSetup& s) { TheJewelUnmix(s, 0xff, 0, 0, 0, Point{0, 0}); });
    // The cancel alone is 80 wide from x 279.5: 279 is outside and 280 inside.
    AddDialog(states, "jewel-unmix-none-cancel-just-outside",
              [](DialogSetup& s) { TheJewelUnmix(s, 0xff, 0, 0, 0, Point{279, 200}); });
    AddDialog(
        states, "jewel-unmix-none-cancel-hovered",
        [](DialogSetup& s) { TheJewelUnmix(s, 0xff, 0, 0, 0, Point{280, 200}); }, "jewel-unmix-none");
    AddDialog(states, "jewel-unmix-bless-no-bundles",
              [](DialogSetup& s) { TheJewelUnmix(s, 0, 0, 0, 0, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-soul-no-bundles", [](DialogSetup& s) { TheJewelUnmix(s, 1, 0, 0, 0, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-soul-3-bundles-unchosen",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 3, 0, 0, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-soul-3-bundles-chosen",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 3, 0, 2, Point{0, 0}); });
    // The OK has no hover look (only its chosen or grey colour): the mouse over it draws what the chosen state draws.
    AddDialog(states, "jewel-unmix-soul-3-bundles-ok-under-the-mouse",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 3, 0, 2, Point{260, 370}); });
    AddDialog(
        states, "jewel-unmix-soul-3-bundles-cancel-hovered",
        [](DialogSetup& s) { TheJewelUnmix(s, 1, 3, 0, 2, Point{330, 380}); }, "jewel-unmix-soul-3-bundles-chosen");
    AddDialog(states, "jewel-unmix-soul-12-bundles-scrolled",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 12, 2, 5, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-soul-12-bundles-at-the-end",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 12, 4, 12, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-bless-3-bundles-chosen",
              [](DialogSetup& s) { TheJewelUnmix(s, 0, 3, 0, 1, Point{0, 0}); });
}

// 0xa5 and 0xa6 (the OK is [287, 352] × [170, 195], edges included).
void AddTheJewelEnds(std::vector<DialogState>& states)
{
    AddDialog(states, "jewel-wait", [](DialogSetup& s) { TheJewelDialog(s, 0xa5, Point{0, 0}); });
    for (const std::int32_t mode : {0, 1})
    {
        const std::string plain = std::format("jewel-result-mode-{}", mode);
        const auto result = [mode](Point mouse)
        {
            return [mode, mouse](DialogSetup& s)
            {
                TheJewelDialog(s, 0xa6, mouse);
                s.world.States().chaosMix.jewels.mode = mode;
            };
        };
        AddDialog(states, plain, result(Point{0, 0}));
        AddDialog(states, plain + "-hovered", result(Point{300, 185}), plain);
        AddDialog(states, plain + "-just-outside", result(Point{353, 195}));
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The panels' dialog.

// The dialog opened as 0x6600d0 does (the panels' E5), `lines` and `flags`; the mouse over `hovered` button (-1: none)
// and `pressed` one held down.
void ThePanelDialog(DialogSetup& setup, std::uint32_t flags, std::vector<std::string> lines, std::int32_t placed,
                    int hovered, int pressed)
{
    Ui::PanelDialogState& dialog = setup.world.Panels().delegated.panelDialog;
    const Ui::PanelDialogRequest request{
        .lines = lines, .flags = flags, .owner = Ui::PanelDialogOwner::Relationship, .placed = placed};
    const Ui::PanelDialogOpening opened =
        Ui::OpenThePanelDialog(dialog, request, setup.measure, Render::Text::FontKind::Normal, PanelOpenedAt);
    EXPECT_EQ(opened, Ui::PanelDialogOpening::Opened);
    setup.tick = PanelOpenedAt;
    Ui::PlaceThePanelDialog(dialog);
    if (hovered >= 0)
    {
        const Ui::OldWindowBase& base = dialog.buttons[static_cast<std::size_t>(hovered)].base;
        setup.mouse = Point{base.x + base.width / 2, base.y + base.height / 2};
    }
    if (pressed >= 0)
        dialog.buttons[static_cast<std::size_t>(pressed)].pressed = 1;
}

std::vector<std::string> PanelLines(int count)
{
    std::vector<std::string> lines;
    for (int line = 1; line <= count; ++line)
        lines.push_back(std::format("Linea {} de la pregunta de los paneles", line));
    return lines;
}

void AddThePanelDialogs(std::vector<DialogState>& states)
{
    using namespace Ui;
    const auto add = [&states](std::string name, std::uint32_t flags, int lines, std::int32_t placed, int hovered,
                               int pressed, std::string twin)
    {
        Add(
            states, std::move(name), DialogPiece::PanelDialog, [flags, lines, placed, hovered, pressed](DialogSetup& s)
            { ThePanelDialog(s, flags, PanelLines(lines), placed, hovered, pressed); }, std::nullopt, std::move(twin));
    };
    const int ok = static_cast<int>(PanelOkButton);
    const int no = static_cast<int>(PanelNoButton);
    const int confirm = static_cast<int>(PanelConfirmButton);
    const int cancel = static_cast<int>(PanelCancelButton);
    add("panels-ok", PanelDialogOk, 3, 0, -1, -1, {});
    add("panels-ok-hovered", PanelDialogOk, 3, 0, ok, -1, "panels-ok");
    add("panels-ok-pressed", PanelDialogOk, 3, 0, ok, ok, "panels-ok-hovered");
    add("panels-yes-no", PanelDialogYesNo, 3, 0, -1, -1, {});
    add("panels-yes-no-yes-hovered", PanelDialogYesNo, 3, 0, ok, -1, "panels-yes-no");
    add("panels-yes-no-yes-pressed", PanelDialogYesNo, 3, 0, ok, ok, "panels-yes-no-yes-hovered");
    add("panels-yes-no-no-hovered", PanelDialogYesNo, 3, 0, no, -1, "panels-yes-no");
    add("panels-yes-no-no-pressed", PanelDialogYesNo, 3, 0, no, no, "panels-yes-no-no-hovered");
    add("panels-confirm-cancel", PanelDialogConfirm, 3, 0, -1, -1, {});
    add("panels-confirm-hovered", PanelDialogConfirm, 3, 0, confirm, -1, "panels-confirm-cancel");
    add("panels-confirm-pressed", PanelDialogConfirm, 3, 0, confirm, confirm, "panels-confirm-hovered");
    add("panels-cancel-hovered", PanelDialogConfirm, 3, 0, cancel, -1, "panels-confirm-cancel");
    add("panels-cancel-pressed", PanelDialogConfirm, 3, 0, cancel, cancel, "panels-cancel-hovered");
    add("panels-ten-lines", PanelDialogYesNo, 10, 0, -1, -1, {});
    add("panels-one-line", PanelDialogOk, 1, 0, -1, -1, {});
    add("panels-placed-at-the-top", PanelDialogYesNo, 3, 1, -1, -1, {});
}

void ThePanelField(DialogSetup& setup, std::string_view typed)
{
    ThePanelDialog(setup, Ui::PanelDialogOk | Ui::PanelDialogTextField, PanelLines(2), 0, -1, -1);
    Ui::PanelDialogState& dialog = setup.world.Panels().delegated.panelDialog;
    dialog.inputWidth = 120;
    dialog.inputMaxChars = 12;
    Ui::TypeInTheEdit(setup.world.ChatInput().dialogEdit, typed);
}

void AddThePanelFieldsAndTimers(std::vector<DialogState>& states)
{
    Add(states, "panels-field-empty", DialogPiece::PanelDialog, [](DialogSetup& s) { ThePanelField(s, ""); });
    Add(states, "panels-field-typed", DialogPiece::PanelDialog,
        [](DialogSetup& s) { ThePanelField(s, "Man\xC3\xA1"); });
    for (const std::uint32_t elapsed : {0u, 2500u, 5000u})
    {
        Add(states, std::format("panels-timer-{}ms", elapsed), DialogPiece::PanelDialog,
            [elapsed](DialogSetup& s)
            {
                ThePanelDialog(s, Ui::PanelDialogOk | Ui::PanelDialogTimed, PanelLines(2), 0, -1, -1);
                s.tick = PanelOpenedAt + elapsed;
            });
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The /move window.

Tables::MoveRequirement Destination(std::int32_t index, std::string name, std::int32_t level, std::uint32_t zen)
{
    return Tables::MoveRequirement{.index = index,
                                   .name = name,
                                   .nameRecord = std::move(name),
                                   .searchName = {},
                                   .level = level,
                                   .zen = zen,
                                   .gate = 0};
}

// The overlay mode 4, six destinations (the first passes, the second wants level, the third zen) and a hero of level 40
// with 500 zen.
void TheMoveWindow(DialogSetup& setup, Point mouse)
{
    Kernel::WorldState& world = setup.world;
    world.Panels().overlayMode = Ui::MoveOverlayMode;
    world.States().tables.moves = {Destination(1, "Campo", 10, 100),    Destination(2, "Bosque", 50, 100),
                                   Destination(3, "Lago", 10, 1000),    Destination(4, "Cueva", 20, 200),
                                   Destination(5, "Atlantis", 30, 300), Destination(6, "Ciudad", 40, 400)};
    world.OwnCharacter().level = 40;
    world.OwnCharacter().zen = 500;
    setup.mouse = mouse;
}

void AddTheMoveWindows(std::vector<DialogState>& states)
{
    const auto add = [&states](std::string name, Point mouse, std::optional<Core::PixelSize> screen,
                               void (*extra)(Kernel::WorldState&), std::string twin)
    {
        Add(
            states, std::move(name), DialogPiece::Move,
            [mouse, extra](DialogSetup& s)
            {
                TheMoveWindow(s, mouse);
                if (extra != nullptr)
                    extra(s.world);
            },
            screen, std::move(twin));
    };
    // The design widths: 640, 800 and 1280 have their own screens; 1024 is every state's.
    add("move-640", Point{0, 0}, Core::PixelSize{640, 480}, nullptr, {});
    add("move-800", Point{0, 0}, Core::PixelSize{800, 600}, nullptr, {});
    add("move-1280", Point{0, 0}, Core::PixelSize{1280, 1024}, nullptr, {});
    add("move", Point{0, 0}, std::nullopt, nullptr, {});
    add("move-allowed-hovered", Point{50, 45}, std::nullopt, nullptr, "move");
    // A denied row and the close row have no hover look: the mouse over them draws what the plain window draws.
    add("move-denied-row-under-the-mouse", Point{50, 59}, std::nullopt, nullptr, {});
    add("move-close-row-under-the-mouse", Point{50, 125}, std::nullopt, nullptr, {});
    add("move-640-allowed-hovered", Point{50, 45}, Core::PixelSize{640, 480}, nullptr, "move-640");
    add("move-640-denied-row-under-the-mouse", Point{50, 59}, Core::PixelSize{640, 480}, nullptr, {});
    add("move-640-close-row-under-the-mouse", Point{50, 125}, Core::PixelSize{640, 480}, nullptr, {});
    add("move-magic-gladiator", Point{50, 59}, std::nullopt,
        [](Kernel::WorldState& world) { world.OwnCharacter().characterClass = 0x23; }, {});
    add("move-zen-short", Point{50, 45}, std::nullopt, [](Kernel::WorldState& world) { world.OwnCharacter().zen = 50; },
        {});
    add("move-pk-6", Point{50, 45}, std::nullopt, [](Kernel::WorldState& world) { world.Hero().pk = 6; }, {});
}
} // namespace

namespace
{
// The states that draw, start from, hand over and leave what an earlier state does (lesson 13): the kind of a warning
// that no row, button or text reads, the mix title's kinds that share a text, the typed zen under another mark. The
// test lists what is repeated and asserts each pair here is, the dialog item's lines (items.txt) included: kinds 1 and
// 5 of 0x94 and 0x98 draw the item differently, so they are not here.
struct SameState
{
    std::string_view name;
    std::string_view as;
};
constexpr std::array<SameState, 34> SameStates{{
    {"item-96-kind-5", "item-96-kind-1"},
    {"item-99-kind-5", "item-99-kind-1"},
    {"item-a8-kind-5", "item-a8-kind-1"},
    {"move-640-denied-row-under-the-mouse", "move-640"},
    {"move-640-close-row-under-the-mouse", "move-640"},
    {"move-denied-row-under-the-mouse", "move"},
    {"move-close-row-under-the-mouse", "move"},
    {"jewel-unmix-soul-3-bundles-ok-under-the-mouse", "jewel-unmix-soul-3-bundles-chosen"},
    {"jewel-menu-unmix-edge", "jewel-menu-unmix-hovered"},
    {"chaos-mode-second-edge", "chaos-mode-second-hovered"},
    {"jewel-unmix-none-cancel-just-outside", "jewel-unmix-none"},
    {"jewel-result-mode-0-just-outside", "jewel-result-mode-0"},
    {"jewel-result-mode-1-just-outside", "jewel-result-mode-1"},
    {"question-9a-item-ff-kind-3", "question-9a-item-ff-kind-0"},
    {"question-9a-item-ff-kind-3-no-hovered", "question-9a-item-ff-kind-0-no-hovered"},
    {"question-9a-item-ff-kind-3-yes-hovered", "question-9a-item-ff-kind-0-yes-hovered"},
    {"question-9a-item-28-kind-3", "question-9a-item-28-kind-0"},
    {"question-9a-item-28-kind-3-no-hovered", "question-9a-item-28-kind-0-no-hovered"},
    {"question-9a-item-28-kind-3-yes-hovered", "question-9a-item-28-kind-0-yes-hovered"},
    {"question-a9-kind-6", "question-a9-kind-0"},
    {"mix-title-0x98-kind--3-cape-0", "warning-98-kind-2"},
    {"mix-title-0x98-kind-26-cape-0", "mix-title-0x98-kind-25-cape-0"},
    {"mix-title-0x98-kind-27-cape-0", "mix-title-0x98-kind-25-cape-0"},
    {"warning-99-kind-5", "warning-99-kind-0"},
    {"mix-title-0x98-kind-28-cape-4", "mix-title-0x98-kind-28-cape-3"},
    {"warning-98-kind-5", "warning-98-kind-0"},
    {"warning-96-kind-3", "warning-96-kind-0"},
    {"warning-96-kind-4", "warning-96-kind-0"},
    {"warning-96-kind-5", "warning-96-kind-0"},
    {"number-7d-held-arrow", "number-7d-typed-caret-on"},
    {"number-95-held-arrow", "number-95-typed-caret-on"},
    {"money-mark-2-typed", "money-mark-0-typed"},
    {"paged-first-left-at-the-limit", "paged-first"},
    {"paged-last-right-at-the-limit", "paged-last"},
}};
} // namespace

std::span<const DialogState> DialogStates()
{
    static const std::vector<DialogState> States = []
    {
        std::vector<DialogState> states;
        AddTheEscapeMenu(states);
        AddTheGenericOks(states);
        AddTheRequests(states);
        AddTheNumberBoxes(states);
        AddTheMoneyBoxes(states);
        AddTheMessageBoxes(states);
        AddThePagedBoxes(states);
        AddTheAnswersBoxes(states);
        AddTheEventBoxes(states);
        AddTheWarnings(states);
        AddTheMixTitles(states);
        AddTheOtherQuestions(states);
        AddTheLuckQuestions(states);
        AddTheShopBoxes(states);
        AddTheConfirmBoxes(states);
        AddTheDialogItems(states);
        AddTheChaosModes(states);
        AddTheJewelMenus(states);
        AddTheJewelChoices(states);
        AddTheJewelUnmixes(states);
        AddTheJewelEnds(states);
        AddThePanelDialogs(states);
        AddThePanelFieldsAndTimers(states);
        AddTheMoveWindows(states);
        for (const auto& [name, as] : SameStates)
        {
            const auto found = std::ranges::find(states, name, &DialogState::name);
            EXPECT_NE(found, states.end()) << name;
            if (found != states.end())
                found->sameAs = std::string(as);
        }
        return states;
    }();
    return States;
}

std::vector<Core::PixelSize> DialogScreensOf(const DialogState& state)
{
    if (state.screen.has_value())
        return {*state.screen};
    return {Core::PixelSize{1024, 768}, Core::PixelSize{1920, 1080}};
}
} // namespace Client::Tests

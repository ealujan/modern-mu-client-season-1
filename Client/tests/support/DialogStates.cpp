#include "Ui/Widget.h"
#include "support/DialogScenes.h"

#include "ChaosMix/ChaosMixState.h"
#include "ChaosMix/JewelBundleList.h"
#include "Core/PixelSize.h"
#include "Events/EventMapObject.h"
#include "Events/EventsState.h"
#include "Guild/GuildDrawing.h"
#include "Guild/GuildState.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/ModuleStates.h"
#include "Items/ItemsState.h"
#include "Kernel/ActorState.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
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
    box.rows.fill('\0');
    std::size_t row = 0;
    for (const std::string_view text : rows)
        std::ranges::copy(text, box.rows.begin() + static_cast<std::ptrdiff_t>(row++ * Ui::DialogRowBytes));
    box.lineCount = static_cast<std::int32_t>(rows.size());
}

// A yes/no dialog as 0x633300 and its step (0x6282dc) leave it: the yes with the mouse over it (2) and the no outside
// (3).
void OpenYesNo(Kernel::WorldState& world, std::int32_t id, std::int32_t yes = 2, std::int32_t no = 3)
{
    world.Dialogs().current = id;
    world.DialogBox().buttons[0] = {.state = yes, .x = 0x15, .y = 0x5a, .width = 0x46, .height = 0x15};
    world.DialogBox().buttons[1] = {.state = no, .x = 0x78, .y = 0x5a, .width = 0x46, .height = 0x15};
}

void Add(std::vector<DialogState>& states, std::string name, DialogPiece piece, std::function<void(DialogSetup&)> open,
         std::optional<Core::PixelSize> screen = std::nullopt)
{
    states.push_back(DialogState{.name = std::move(name), .piece = piece, .open = std::move(open), .screen = screen});
}

void AddDialog(std::vector<DialogState>& states, std::string name, std::function<void(DialogSetup&)> open)
{
    Add(states, std::move(name), DialogPiece::Dialogs, std::move(open));
}

// ---------------------------------------------------------------------------------------------------------------
// The Esc menu and the notices.

void AddTheEscapeMenu(std::vector<DialogState>& states)
{
    AddDialog(states, "menu-closed", [](DialogSetup& setup) { setup.world.Dialogs().current = 0; });
    for (int row = 0; row < 5; ++row)
    {
        AddDialog(states, std::format("menu-row-{}-hovered", row),
                  [row](DialogSetup& setup)
                  {
                      setup.world.Dialogs().current = Ui::EscapeMenuDialog;
                      setup.mouse = Point{0x110, 60 + 30 * row + 10};
                  });
    }
}

// The 17 generic OKs (0x630818): with the mouse off the OK and over it.
void AddTheGenericOks(std::vector<DialogState>& states)
{
    constexpr std::array<std::int32_t, 17> Ids{0x70, 0x6f, 0x1a, 0x1c, 0x87, 0x88, 0x8f, 0x72, 0x79,
                                               0x7a, 0x7e, 0x74, 0x75, 0x85, 0x86, 0x89, 0x90};
    for (const std::int32_t id : Ids)
    {
        for (const bool hovered : {false, true})
        {
            AddDialog(states, std::format("ok-{:02x}{}", id, hovered ? "-hovered" : ""),
                      [id, hovered](DialogSetup& setup)
                      {
                          setup.world.Dialogs().current = id;
                          if (hovered)
                              setup.mouse = Point{0x130, 0x70};
                      });
        }
    }
}

void ThePartyInvitation(DialogSetup& setup, Point mouse)
{
    Kernel::WorldState& world = setup.world;
    world.Dialogs().current = 0x77;
    Kernel::ActorState& dead = world.Actors()[3];
    dead.key = 0x8456;
    NameOf(dead.name, "Zorzal");
    Kernel::ActorState& inviter = world.Actors()[7];
    inviter.alive = true;
    inviter.key = 0x8456;
    NameOf(inviter.name, "\xD1"
                         "and\xFA");
    world.Party().requestKey = static_cast<std::int16_t>(0x8456);
    setup.mouse = mouse;
}

void TheTradeRequest(DialogSetup& setup, Point mouse)
{
    setup.world.Dialogs().current = 0x78;
    NameOf(setup.world.Trade().otherName, "ABCDEFGHIJ");
    setup.mouse = mouse;
}

void TheWarRequest(DialogSetup& setup, std::uint8_t warType, Point mouse)
{
    setup.world.Dialogs().current = 0x7f;
    setup.world.States().guild.rival = {'T', 'e', 'r', 'o', 's', '\0', 'x', 'x', '\0'};
    setup.world.States().guild.warType = warType;
    setup.mouse = mouse;
}

void AddTheRequests(std::vector<DialogState>& states)
{
    static constexpr Point YesHover{0x12f, 0x76};
    static constexpr Point NoHover{0x150, 0x70};
    AddDialog(states, "party-invitation-yes-hovered", [](DialogSetup& s) { ThePartyInvitation(s, YesHover); });
    AddDialog(states, "party-invitation-no-hovered", [](DialogSetup& s) { ThePartyInvitation(s, NoHover); });
    AddDialog(states, "trade-request-yes-hovered", [](DialogSetup& s) { TheTradeRequest(s, YesHover); });
    AddDialog(states, "trade-request-no-hovered", [](DialogSetup& s) { TheTradeRequest(s, NoHover); });
    for (const std::uint8_t warType : {std::uint8_t{0}, std::uint8_t{1}})
    {
        AddDialog(states, std::format("war-request-type-{}-yes-hovered", warType),
                  [warType](DialogSetup& s) { TheWarRequest(s, warType, Point{0xf0, 0x70}); });
        AddDialog(states, std::format("war-request-type-{}-no-hovered", warType),
                  [warType](DialogSetup& s) { TheWarRequest(s, warType, NoHover); });
    }
}

// The number boxes (0x7d and 0x95): the EDIT of [0x5763508], typed, with the caret on or off or lit by a held arrow.
void TheNumberBox(DialogSetup& setup, std::int32_t id, std::string_view typed, std::int32_t draws, bool held)
{
    setup.world.Dialogs().current = id;
    setup.world.GameUi().focusedList = -3;
    Ui::OldEdit& edit = setup.world.ChatInput().numberField;
    Ui::TypeInTheEdit(edit, typed);
    edit.draws = draws;
    if (held)
    {
        edit.text.SetCursor(0);
        setup.arrowHeld = true;
    }
}

void AddTheNumberBoxes(std::vector<DialogState>& states)
{
    for (const std::int32_t id : {0x7d, 0x95})
    {
        const std::string prefix = std::format("number-{:02x}", id);
        AddDialog(states, prefix + "-empty", [id](DialogSetup& s) { TheNumberBox(s, id, "", 0, false); });
        AddDialog(states, prefix + "-typed-caret-on",
                  [id](DialogSetup& s) { TheNumberBox(s, id, "1234567", 0, false); });
        AddDialog(states, prefix + "-typed-caret-off",
                  [id](DialogSetup& s) { TheNumberBox(s, id, "1234567", 12, false); });
        AddDialog(states, prefix + "-held-arrow", [id](DialogSetup& s) { TheNumberBox(s, id, "12", 13, true); });
    }
}

// The money box (0x73): the text by 0x78abacc, with the amount typed in the EDIT of [0x5763504].
void TheMoneyBox(DialogSetup& setup, std::int32_t mark, std::string_view typed, std::int32_t draws)
{
    setup.world.Dialogs().current = 0x73;
    setup.world.Trade().field78abacc = mark;
    Ui::OldEdit& edit = setup.world.ChatInput().dialogEdit;
    Ui::TypeInTheEdit(edit, typed);
    edit.draws = draws;
}

void AddTheMoneyBoxes(std::vector<DialogState>& states)
{
    AddDialog(states, "money-empty", [](DialogSetup& s) { TheMoneyBox(s, 0, "", 0); });
    for (const std::int32_t mark : {0, 1, 2})
    {
        AddDialog(states, std::format("money-mark-{}-typed", mark),
                  [mark](DialogSetup& s) { TheMoneyBox(s, mark, "500000", 0); });
    }
    AddDialog(states, "money-typed-caret-off", [](DialogSetup& s) { TheMoneyBox(s, 0, "500000", 12); });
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

void TheMessageBox(DialogSetup& setup, int rows, bool hovered)
{
    Ui::OpenMessageBox(setup.world.DialogBox(), setup.world.Dialogs(), MessageOf(rows));
    if (hovered)
    {
        setup.world.DialogBox().buttons[0].state = 2;
        setup.mouse = Point{0x47 + 0xd5 + 5, 0x8c + 0x3c + 5};
    }
}

// A row of 0x26 bytes with no '\0' in it: the draw reads on into the next one (0x633300's strcpy).
void TheSpillingMessageBox(DialogSetup& setup)
{
    Ui::OpenMessageBox(setup.world.DialogBox(), setup.world.Dialogs(), "x");
    Ui::DialogBoxState& box = setup.world.DialogBox();
    box.rows.fill('\0');
    constexpr std::string_view Long = "Una linea tan larga que se sale de su renglon";
    std::ranges::copy(Long, box.rows.begin());
    box.lineCount = 2;
}

void AddTheMessageBoxes(std::vector<DialogState>& states)
{
    for (int rows = 1; rows <= 7; ++rows)
        AddDialog(states, std::format("message-{}-rows", rows),
                  [rows](DialogSetup& s) { TheMessageBox(s, rows, false); });
    AddDialog(states, "message-2-rows-ok-hovered", [](DialogSetup& s) { TheMessageBox(s, 2, true); });
    AddDialog(states, "message-spills-into-the-next", TheSpillingMessageBox);
}

enum class PagedAt : std::uint8_t
{
    First,
    Middle,
    Last,
};

// 0x8c on a page: its text of `lines` rows, the page and the last one.
void ThePagedBox(DialogSetup& setup, PagedAt at, Point mouse, bool click)
{
    Kernel::WorldState& world = setup.world;
    world.Dialogs().current = Ui::PagedDialog;
    SetRows(world.DialogBox(), {"Pagina de ayuda del servidor", "con el texto de esta pagina"});
    world.DialogBox().pageText = 2000;
    world.DialogBox().lastPage = 3;
    world.DialogBox().page = at == PagedAt::First ? 0 : at == PagedAt::Middle ? 1 : 3;
    setup.mouse = mouse;
    setup.click = click;
}

void AddThePagedBoxes(std::vector<DialogState>& states)
{
    static constexpr Point Left{0x100, 0xd0};
    static constexpr Point Right{0x180, 0xd0};
    static constexpr Point Away{0x140, 0x40};
    AddDialog(states, "paged-first", [](DialogSetup& s) { ThePagedBox(s, PagedAt::First, Away, false); });
    AddDialog(states, "paged-middle", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Away, false); });
    AddDialog(states, "paged-last", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Last, Away, false); });
    AddDialog(states, "paged-middle-left-hovered",
              [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Left, false); });
    AddDialog(states, "paged-middle-right-hovered",
              [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Right, false); });
    AddDialog(states, "paged-middle-left-pressed", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Left, true); });
    AddDialog(states, "paged-middle-right-pressed",
              [](DialogSetup& s) { ThePagedBox(s, PagedAt::Middle, Right, true); });
    AddDialog(states, "paged-first-left-hovered", [](DialogSetup& s) { ThePagedBox(s, PagedAt::First, Left, false); });
    AddDialog(states, "paged-first-left-pressed", [](DialogSetup& s) { ThePagedBox(s, PagedAt::First, Left, true); });
    AddDialog(states, "paged-last-right-hovered", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Last, Right, false); });
    AddDialog(states, "paged-last-right-pressed", [](DialogSetup& s) { ThePagedBox(s, PagedAt::Last, Right, true); });
}

// An answer of 0x7d3691c as 0x632f70 writes it.
void PutAnswer(Ui::DialogBoxState& box, std::size_t row, std::string_view text)
{
    std::ranges::copy(text, box.answers.begin() + static_cast<std::ptrdiff_t>(row * Ui::DialogRowBytes));
    box.answers[row * Ui::DialogRowBytes + text.size()] = '\0';
}

// 0x8d with `lines` rows and `answers` answers; the mouse over the `hovered`th one, or none (-1). `empty` empties the
// first answer.
void TheAnswersBox(DialogSetup& setup, int lines, int answers, int hovered, bool empty)
{
    Kernel::WorldState& world = setup.world;
    world.Dialogs().current = Ui::AnswersDialog;
    Ui::DialogBoxState& box = world.DialogBox();
    box.rows.fill('\0');
    for (int row = 0; row < lines; ++row)
    {
        const std::string text = std::format("Viajero, tengo la linea {}", row + 1);
        std::ranges::copy(text, box.rows.begin() +
                                    static_cast<std::ptrdiff_t>(static_cast<std::size_t>(row) * Ui::DialogRowBytes));
    }
    box.lineCount = lines;
    box.answerCount = answers;
    box.answers.fill('\0');
    for (int answer = 0; answer < answers; ++answer)
        PutAnswer(box, static_cast<std::size_t>(answer),
                  std::format("{}) Respuesta numero {}", answer + 1, answer + 1));
    if (empty && answers > 0)
        box.answers[0] = '\0';
    if (hovered >= 0)
    {
        // 0x632472..0x6324a6: ((7 - answers - rows) * 0x12) / 2 + 0x4c, no less than 0x46 in the 0x8d.
        const std::int32_t first =
            std::max(((7 - answers - lines) * Ui::DialogLineStep) / 2 + 0x4c, Ui::AnswersDialogTopMinimum);
        const std::int32_t top = first + (lines + hovered) * Ui::DialogLineStep;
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
    AddDialog(states, "answers-3-second-hovered", [](DialogSetup& s) { TheAnswersBox(s, 2, 3, 1, false); });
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

void TheEventBox(DialogSetup& setup, std::int32_t id, std::optional<Events::EventMapKind> kind)
{
    setup.world.Dialogs().current = id;
    if (kind.has_value())
        setup.world.States().events.eventObject = Events::EventMapObject{.kind = *kind};
}

void AddTheEventBoxes(std::vector<DialogState>& states)
{
    using Events::EventMapKind;
    for (const std::int32_t id : {0x8b, 0x97, 0x9b})
    {
        for (const auto& [name, kind] : {std::pair<std::string_view, std::optional<EventMapKind>>{"none", std::nullopt},
                                         {"devil-square", EventMapKind::DevilSquare},
                                         {"blood-castle", EventMapKind::BloodCastle},
                                         {"chaos-castle", EventMapKind::ChaosCastle}})
        {
            AddDialog(states, std::format("event-{:02x}-{}", id, name),
                      [id, kind](DialogSetup& s) { TheEventBox(s, id, kind); });
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The yes/no questions, the shop's box and the confirm box.

// The four lines of a question; the purchase's (the 5) has one.
void TheWarning(DialogSetup& setup, std::int32_t id, std::int32_t kind)
{
    OpenYesNo(setup.world, id);
    setup.world.Trade().warningKind = kind;
    if (id == 0x94 && kind == 5)
        SetRows(setup.world.DialogBox(), {"Comprar este objeto por 5000 zen?"});
    else
        SetRows(setup.world.DialogBox(), {"Objeto del otro jugador", "se cambia por tu objeto", "revisa el precio",
                                          "esta accion no se deshace"});
}

void AddTheWarnings(std::vector<DialogState>& states)
{
    for (const std::int32_t id : {0x94, 0x96, 0x98, 0x99})
    {
        for (std::int32_t kind = 0; kind <= 6; ++kind)
        {
            AddDialog(states, std::format("warning-{:02x}-kind-{}", id, kind),
                      [id, kind](DialogSetup& s) { TheWarning(s, id, kind); });
        }
    }
}

// The mix title that 0x7d2dc98 (and the cape's 0x7d2dc9d) choose, before the rows of a warning of kind 2.
void TheMixTitle(DialogSetup& setup, std::int32_t id, std::int32_t kind, std::int32_t cape)
{
    OpenYesNo(setup.world, id);
    setup.world.Trade().warningKind = 2;
    setup.world.States().chaosMix.mixKind = kind;
    setup.world.States().chaosMix.mixCapeKind = cape;
    SetRows(setup.world.DialogBox(), {"mezclar", "seguro"});
}

void AddTheMixTitles(std::vector<DialogState>& states)
{
    // The last three stop in the original's draw: a cape of another layer and a title of 100 bytes or more.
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

// 0x9a, 0xa3, 0xa9 and 0xaa.
void AddTheOtherQuestions(std::vector<DialogState>& states)
{
    for (const std::uint32_t item : {0xffu, 0x28u})
    {
        for (const std::int32_t kind : {0, 3})
        {
            AddDialog(states, std::format("question-9a-item-{:02x}-kind-{}", item, kind),
                      [item, kind](DialogSetup& s)
                      {
                          OpenYesNo(s.world, 0x9a);
                          s.world.States().items.dialogItem.scalar1Low = item;
                          s.world.Trade().warningKind = kind;
                          SetRows(s.world.DialogBox(), {"entrar", "al castillo del caos"});
                      });
        }
    }
    for (const std::int32_t kind : {0, 3, 4})
    {
        AddDialog(states, std::format("question-a3-kind-{}", kind),
                  [kind](DialogSetup& s)
                  {
                      OpenYesNo(s.world, 0xa3);
                      s.world.Trade().warningKind = kind;
                      SetRows(s.world.DialogBox(), {"Juntar 10 joyas", "por 500000 zen"});
                  });
    }
    for (const std::int32_t kind : {0, 6})
    {
        AddDialog(states, std::format("question-a9-kind-{}", kind),
                  [kind](DialogSetup& s)
                  {
                      OpenYesNo(s.world, 0xa9);
                      s.world.Trade().warningKind = kind;
                      SetRows(s.world.DialogBox(), {"bendecir", "este objeto"});
                  });
    }
    constexpr std::array<std::pair<std::int32_t, std::int32_t>, 4> Buttons{{{1, 2}, {2, 3}, {3, 4}, {4, 1}}};
    for (const auto& [yes, no] : Buttons)
    {
        AddDialog(states, std::format("question-aa-buttons-{}-{}", yes, no),
                  [yes, no](DialogSetup& s)
                  {
                      OpenYesNo(s.world, 0xaa, yes, no);
                      SetRows(s.world.DialogBox(), {"Una pregunta del servidor", "con dos renglones"});
                  });
    }
}

// 0xa8: the three buttons of the luck question, in the states `first`, `second` and `third`.
void AddTheLuckQuestions(std::vector<DialogState>& states)
{
    constexpr std::array<std::array<std::int32_t, 3>, 3> Variants{{{2, 3, 0}, {3, 2, 0}, {1, 1, 2}}};
    for (std::size_t variant = 0; variant < Variants.size(); ++variant)
    {
        AddDialog(
            states, std::format("question-a8-variant-{}", variant),
            [variant, Variants](DialogSetup& s)
            {
                Kernel::WorldState& world = s.world;
                world.Dialogs().current = 0xa8;
                Ui::DialogBoxState& box = world.DialogBox();
                box.buttons[0] = {.state = Variants[variant][0], .x = 0x16, .y = 0x5c, .width = 0x31, .height = 0x10};
                box.buttons[1] = {.state = Variants[variant][1], .x = 0x52, .y = 0x5c, .width = 0x31, .height = 0x10};
                box.thirdButton = {.state = Variants[variant][2], .x = 0x8e, .y = 0x5c, .width = 0x31, .height = 0x10};
                SetRows(box, {"( +3 Fruta de Vida )", "elige como seguir"});
            });
    }
}

// 0x91, the personal shop's title or price box: the EDIT that 0x5eba70 built.
void TheShopBox(DialogSetup& setup, std::int32_t mode, std::string_view typed, Point mouse)
{
    Kernel::WorldState& world = setup.world;
    world.Dialogs().current = 0x91;
    world.PersonalShop().dialogMode = mode;
    Ui::OldEdit& edit = world.ChatInput().dialogEdit;
    edit.base.state = Ui::ShownWindow;
    edit.filter = 0xc;
    edit.backgroundColor = Render::PackedColor{};
    edit.base.x = 0xfd;
    edit.base.y = 0x8a;
    edit.base.width = 0x85;
    edit.base.height = 0xa;
    Ui::TypeInTheEdit(edit, typed);
    setup.mouse = mouse;
}

void AddTheShopBoxes(std::vector<DialogState>& states)
{
    static constexpr Point Away{0x140, 0x40};
    AddDialog(states, "shop-title-empty", [](DialogSetup& s) { TheShopBox(s, 1, "", Away); });
    AddDialog(states, "shop-title-typed",
              [](DialogSetup& s)
              {
                  TheShopBox(s, 1,
                             "Puesto de \xC3\x91"
                             "and\xC3\xBA",
                             Away);
              });
    AddDialog(states, "shop-price-typed", [](DialogSetup& s) { TheShopBox(s, 2, "250000", Away); });
    AddDialog(states, "shop-no-mode", [](DialogSetup& s) { TheShopBox(s, 0, "Puesto", Away); });
    AddDialog(states, "shop-title-ok-hovered", [](DialogSetup& s) { TheShopBox(s, 1, "Puesto", Point{0xff, 0xa0}); });
    AddDialog(states, "shop-title-cancel-hovered",
              [](DialogSetup& s) { TheShopBox(s, 1, "Puesto", Point{0x14a, 0xa0}); });
}

// 0x9c: 0x471ae0's confirm box, of `buttons` buttons (0, 1 or 2) and `rows` lines.
void TheConfirmBox(DialogSetup& setup, std::int32_t buttons, int rows, Point mouse)
{
    setup.world.Dialogs().current = 0x9c;
    Social::ConfirmBoxState& box = setup.world.States().social.confirmBox;
    box = Social::ConfirmBoxState{.id = 1000, .type = buttons, .lines = {}};
    for (int row = 1; row <= rows && buttons > 0; ++row)
        box.lines.push_back(std::format("Linea {} de la confirmacion", row));
    setup.mouse = mouse;
}

void AddTheConfirmBoxes(std::vector<DialogState>& states)
{
    constexpr int Two = 2 * (12 + 2);
    constexpr int One = 12 + 2;
    constexpr int Five = 5 * (12 + 2);
    AddDialog(states, "confirm-two-buttons-1-row", [](DialogSetup& s) { TheConfirmBox(s, 2, 1, Point{0, 0}); });
    AddDialog(states, "confirm-two-buttons-5-rows", [](DialogSetup& s) { TheConfirmBox(s, 2, 5, Point{0, 0}); });
    AddDialog(states, "confirm-two-buttons-yes-hovered",
              [](DialogSetup& s) { TheConfirmBox(s, 2, 2, Point{0x133, Two + 150}); });
    AddDialog(states, "confirm-two-buttons-no-hovered",
              [](DialogSetup& s) { TheConfirmBox(s, 2, 2, Point{0x17e, Two + 150}); });
    AddDialog(states, "confirm-two-buttons-5-rows-yes-hovered",
              [](DialogSetup& s) { TheConfirmBox(s, 2, 5, Point{0x133, Five + 150}); });
    AddDialog(states, "confirm-one-button", [](DialogSetup& s) { TheConfirmBox(s, 1, 1, Point{0, 0}); });
    AddDialog(states, "confirm-one-button-hovered",
              [](DialogSetup& s) { TheConfirmBox(s, 1, 1, Point{0x127, One + 150}); });
    AddDialog(states, "confirm-no-buttons", [](DialogSetup& s) { TheConfirmBox(s, 0, 0, Point{0, 0}); });
}

// The dialog's 3D item: the cursor's, or the dialog's (0x633222 and 0x633249).
void TheDialogItem(DialogSetup& setup, std::int32_t id, std::int32_t kind)
{
    OpenYesNo(setup.world, id);
    setup.world.Trade().warningKind = kind;
    Kernel::ItemState& cursor = setup.world.Cursor().item;
    cursor.id = 0x0003;
    cursor.scalar1Low = 0x18;
    Kernel::ItemState& dialogItem = setup.world.States().items.dialogItem;
    dialogItem.id = 0x1a0f;
    dialogItem.scalar1Low = 0;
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

void TheChaosMode(DialogSetup& setup, Point mouse)
{
    setup.world.Dialogs().current = 0x8e;
    setup.mouse = mouse;
}

void AddTheChaosModes(std::vector<DialogState>& states)
{
    AddDialog(states, "chaos-mode", [](DialogSetup& s) { TheChaosMode(s, Point{0, 0}); });
    AddDialog(states, "chaos-mode-first-hovered", [](DialogSetup& s) { TheChaosMode(s, Point{300, 200}); });
    AddDialog(states, "chaos-mode-second-hovered", [](DialogSetup& s) { TheChaosMode(s, Point{300, 290}); });
    AddDialog(states, "chaos-mode-second-edge", [](DialogSetup& s) { TheChaosMode(s, Point{395, 310}); });
}

void TheJewelDialog(DialogSetup& setup, std::int32_t id, Point mouse)
{
    setup.world.Dialogs().current = id;
    setup.mouse = mouse;
}

void AddTheJewelMenus(std::vector<DialogState>& states)
{
    AddDialog(states, "jewel-menu", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{0, 0}); });
    AddDialog(states, "jewel-menu-mix-hovered", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{300, 200}); });
    AddDialog(states, "jewel-menu-unmix-hovered", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{300, 265}); });
    AddDialog(states, "jewel-menu-unmix-edge", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{395, 290}); });
    AddDialog(states, "jewel-menu-cancel-hovered", [](DialogSetup& s) { TheJewelDialog(s, 0xa1, Point{300, 330}); });
}

// 0xa2 with `kind` chosen (0 bless, 1 soul, 0xff none).
void TheJewelChoice(DialogSetup& setup, std::uint8_t kind, Point mouse)
{
    TheJewelDialog(setup, 0xa2, mouse);
    setup.world.States().chaosMix.jewels.kind = kind;
}

void AddTheJewelChoices(std::vector<DialogState>& states)
{
    AddDialog(states, "jewel-choice-none", [](DialogSetup& s) { TheJewelChoice(s, 0xff, Point{0, 0}); });
    AddDialog(states, "jewel-choice-none-kind-hovered",
              [](DialogSetup& s) { TheJewelChoice(s, 0xff, Point{300, 240}); });
    AddDialog(states, "jewel-choice-bless", [](DialogSetup& s) { TheJewelChoice(s, 0, Point{0, 0}); });
    AddDialog(states, "jewel-choice-soul", [](DialogSetup& s) { TheJewelChoice(s, 1, Point{0, 0}); });
    AddDialog(states, "jewel-choice-bless-soul-hovered", [](DialogSetup& s) { TheJewelChoice(s, 0, Point{405, 210}); });
    for (int bundle = 0; bundle < 3; ++bundle)
    {
        AddDialog(states, std::format("jewel-choice-soul-bundle-{}-hovered", bundle),
                  [bundle](DialogSetup& s) { TheJewelChoice(s, 1, Point{300, 235 + 45 * bundle}); });
    }
    AddDialog(states, "jewel-choice-soul-cancel-hovered",
              [](DialogSetup& s) { TheJewelChoice(s, 1, Point{300, 380}); });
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
    AddDialog(states, "jewel-unmix-none-cancel-edge",
              [](DialogSetup& s) { TheJewelUnmix(s, 0xff, 0, 0, 0, Point{279, 200}); });
    AddDialog(states, "jewel-unmix-none-cancel-hovered",
              [](DialogSetup& s) { TheJewelUnmix(s, 0xff, 0, 0, 0, Point{280, 200}); });
    AddDialog(states, "jewel-unmix-bless-no-bundles",
              [](DialogSetup& s) { TheJewelUnmix(s, 0, 0, 0, 0, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-soul-no-bundles", [](DialogSetup& s) { TheJewelUnmix(s, 1, 0, 0, 0, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-soul-3-bundles-unchosen",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 3, 0, 0, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-soul-3-bundles-chosen",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 3, 0, 2, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-soul-3-bundles-ok-hovered",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 3, 0, 2, Point{260, 370}); });
    AddDialog(states, "jewel-unmix-soul-3-bundles-cancel-hovered",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 3, 0, 2, Point{330, 380}); });
    AddDialog(states, "jewel-unmix-soul-12-bundles-scrolled",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 12, 2, 5, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-soul-12-bundles-at-the-end",
              [](DialogSetup& s) { TheJewelUnmix(s, 1, 12, 4, 12, Point{0, 0}); });
    AddDialog(states, "jewel-unmix-bless-3-bundles-chosen",
              [](DialogSetup& s) { TheJewelUnmix(s, 0, 3, 0, 1, Point{0, 0}); });
}

void AddTheJewelEnds(std::vector<DialogState>& states)
{
    AddDialog(states, "jewel-wait", [](DialogSetup& s) { TheJewelDialog(s, 0xa5, Point{0, 0}); });
    for (const std::int32_t mode : {0, 1})
    {
        AddDialog(states, std::format("jewel-result-mode-{}", mode),
                  [mode](DialogSetup& s)
                  {
                      TheJewelDialog(s, 0xa6, Point{0, 0});
                      s.world.States().chaosMix.jewels.mode = mode;
                  });
        AddDialog(states, std::format("jewel-result-mode-{}-hovered", mode),
                  [mode](DialogSetup& s)
                  {
                      TheJewelDialog(s, 0xa6, Point{353, 195});
                      s.world.States().chaosMix.jewels.mode = mode;
                  });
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
    const auto add =
        [&states](std::string name, std::uint32_t flags, int lines, std::int32_t placed, int hovered, int pressed)
    {
        Add(states, std::move(name), DialogPiece::PanelDialog, [flags, lines, placed, hovered, pressed](DialogSetup& s)
            { ThePanelDialog(s, flags, PanelLines(lines), placed, hovered, pressed); });
    };
    add("panels-ok", PanelDialogOk, 3, 0, -1, -1);
    add("panels-ok-hovered", PanelDialogOk, 3, 0, static_cast<int>(PanelOkButton), -1);
    add("panels-ok-pressed", PanelDialogOk, 3, 0, static_cast<int>(PanelOkButton), static_cast<int>(PanelOkButton));
    add("panels-yes-no", PanelDialogYesNo, 3, 0, -1, -1);
    add("panels-yes-no-yes-hovered", PanelDialogYesNo, 3, 0, static_cast<int>(PanelOkButton), -1);
    add("panels-yes-no-no-hovered", PanelDialogYesNo, 3, 0, static_cast<int>(PanelNoButton), -1);
    add("panels-yes-no-no-pressed", PanelDialogYesNo, 3, 0, static_cast<int>(PanelNoButton),
        static_cast<int>(PanelNoButton));
    add("panels-confirm-cancel", PanelDialogConfirm, 3, 0, -1, -1);
    add("panels-confirm-hovered", PanelDialogConfirm, 3, 0, static_cast<int>(PanelConfirmButton), -1);
    add("panels-cancel-hovered", PanelDialogConfirm, 3, 0, static_cast<int>(PanelCancelButton), -1);
    add("panels-cancel-pressed", PanelDialogConfirm, 3, 0, static_cast<int>(PanelCancelButton),
        static_cast<int>(PanelCancelButton));
    add("panels-ten-lines", PanelDialogYesNo, 10, 0, -1, -1);
    add("panels-one-line", PanelDialogOk, 1, 0, -1, -1);
    add("panels-placed-at-the-top", PanelDialogYesNo, 3, 1, -1, -1);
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
    return Tables::MoveRequirement{
        .index = index, .name = std::move(name), .searchName = {}, .level = level, .zen = zen, .gate = 0};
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
                               void (*extra)(Kernel::WorldState&))
    {
        Add(
            states, std::move(name), DialogPiece::Move,
            [mouse, extra](DialogSetup& s)
            {
                TheMoveWindow(s, mouse);
                if (extra != nullptr)
                    extra(s.world);
            },
            screen);
    };
    // The design widths: 640, 800 and 1280 have their own screens; 1024 is every state's.
    add("move-640", Point{0, 0}, Core::PixelSize{640, 480}, nullptr);
    add("move-800", Point{0, 0}, Core::PixelSize{800, 600}, nullptr);
    add("move-1280", Point{0, 0}, Core::PixelSize{1280, 1024}, nullptr);
    add("move", Point{0, 0}, std::nullopt, nullptr);
    add("move-allowed-hovered", Point{50, 45}, std::nullopt, nullptr);
    add("move-denied-hovered", Point{50, 59}, std::nullopt, nullptr);
    add("move-close-hovered", Point{50, 125}, std::nullopt, nullptr);
    add("move-640-allowed-hovered", Point{50, 45}, Core::PixelSize{640, 480}, nullptr);
    add("move-640-denied-hovered", Point{50, 59}, Core::PixelSize{640, 480}, nullptr);
    add("move-640-close-hovered", Point{50, 125}, Core::PixelSize{640, 480}, nullptr);
    add("move-magic-gladiator", Point{50, 59}, std::nullopt,
        [](Kernel::WorldState& world) { world.OwnCharacter().characterClass = 0x23; });
    add("move-zen-short", Point{50, 45}, std::nullopt,
        [](Kernel::WorldState& world) { world.OwnCharacter().zen = 50; });
    add("move-pk-6", Point{50, 45}, std::nullopt, [](Kernel::WorldState& world) { world.Hero().pk = 6; });
}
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

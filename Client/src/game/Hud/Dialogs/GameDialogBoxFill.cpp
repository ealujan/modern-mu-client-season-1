#include "Hud/Dialogs/GameDialogFillParts.h"

#include "Core/Expected.h"
#include "Events/EventDrawing.h"
#include "Events/EventsState.h"
// The optional eventObject is read through, which needs the whole type.
#include "Events/EventMapObject.h" // IWYU pragma: keep
#include "Hud/ModuleStates.h"
#include "Kernel/WorldState.h"
#include "Ui/DialogRows.h"
#include "Ui/DialogView.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameHudContext.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

namespace Client::Hud::Dialogs
{
namespace
{
constexpr std::int32_t DevilSquareBoxDialog = 0x8b;
constexpr std::int32_t BloodCastleBoxDialog = 0x97;
constexpr std::int32_t ChaosCastleBoxDialog = 0x9b;
// 0x6310da..0x631202: the boxes' frame from y = 60, with rows of 40 (by the table 0x632b00: 4 in 0x8a, 0x8c and 0x9b;
// those of the text and the answers in 0x8d; 7 in the rest).
constexpr int BoxTop = 60;
constexpr int BoxRowStep = 40;
constexpr int ShortBoxRows = 4;
constexpr int TallBoxRows = 7;
// 0x631150..0x631182: 0x8d's, ((lines + answers) · 0x12 + 0x31) / 40, from 4 to 9.
constexpr int AnswersBoxRowsMaximum = 9;
constexpr int AnswersBoxRowsRound = 0x31;
// 0x631205..0x63127c: each button with a state, 0xf0 + state at (x + 213, y + 60, w, h − 1).
constexpr float ButtonLeft = 213.0f;
constexpr float ButtonTop = 60.0f;
// 0x631297..0x6313fa: 0x8c's arrows at (253, 210) and (383, 210), and the mouse over them with x in (0xf8, 0x109) or
// (0x178, 0x189) and y in (0xc9, 0xdf).
constexpr int LeftArrowLeft = 0xf8;
constexpr int LeftArrowRight = 0x109;
constexpr int RightArrowLeft = 0x178;
constexpr int RightArrowRight = 0x189;
constexpr int ArrowTop = 0xc9;
constexpr int ArrowBottom = 0xdf;
// Half of 640: 0x554180's centered texts.
constexpr int CenterX = 0x140;

int BoxRowsOf(const Ui::DialogBoxState& box, std::int32_t id)
{
    if (id == Ui::MessageBoxDialog || id == Ui::PagedDialog || id == ChaosCastleBoxDialog)
        return ShortBoxRows;
    if (id != Ui::AnswersDialog)
        return TallBoxRows;
    const int rows = ((box.lineCount + box.answerCount) * Ui::DialogLineStep + AnswersBoxRowsRound) / BoxRowStep;
    return std::clamp(rows, ShortBoxRows, AnswersBoxRowsMaximum);
}

// 0x631205..0x63127c: the state picks the art (0xf1 and 0xf2 the OK, 0xf3 and 0xf4 the no).
void AddTheBoxButtons(Fill& fill)
{
    const auto& buttons = fill.context.world.DialogBox().buttons;
    for (std::size_t index = 0; index < buttons.size(); ++index)
    {
        const Ui::DialogButton& button = buttons[index];
        if (button.state <= 0)
            continue;
        fill.view.buttons.push_back({.art = button.state <= 2 ? "aceptar" : "cancelar",
                                     .state = button.state % 2 == 0 ? "encima" : "normal",
                                     .x = static_cast<float>(button.x) + ButtonLeft,
                                     .y = static_cast<float>(button.y) + ButtonTop,
                                     .width = static_cast<float>(button.width),
                                     .height = static_cast<float>(button.height) - 1.0f,
                                     .zone = static_cast<int>(index)});
    }
}

// An arrow of 0x8c (`index` 0 the left, 1 the right): gray at its limit; hovered, and pressed with the click, which it
// spends (Q-C553). The mouse over it: its zone `flecha`, without its edges.
Ui::DialogArrow ArrowOf(Fill& fill, int index, bool atTheEnd, int left, int right)
{
    const Ui::Point mouse = fill.context.mouse;
    bool& click = fill.context.world.Mouse().pendingClick;
    if (atTheEnd)
        return {.shown = true, .state = "tope"};
    const Ui::Rect box = ArtZoneOf(fill, "flecha", index,
                                   {.x = left, .y = ArrowTop, .width = right - left, .height = ArrowBottom - ArrowTop});
    if (!(box.x < mouse.x && box.y < mouse.y && mouse.x < box.x + box.width && mouse.y < box.y + box.height))
        return {.shown = true, .state = "normal"};
    if (!click)
        return {.shown = true, .state = "encima"};
    click = false;
    return {.shown = true, .state = "apretada"};
}

// 0x632515..0x632596: each answer with its color and, if its first byte is not 0, its line (the y goes down only with
// those drawn).
Core::Expected<void, std::string> FillTheAnswers(Fill& fill, std::int32_t y)
{
    const Ui::DialogBoxState& box = fill.context.world.DialogBox();
    if (box.answerCount > static_cast<std::int32_t>(Ui::DialogAnswerRows))
        return Core::Unexpected(
            std::format("0x632563: {} respuestas pasan los 10 renglones de 0x7d3691c", box.answerCount));
    // 0x632515..0x632535: the answer under the mouse, on its zone `respuesta`.
    const Ui::Point mouse = fill.context.mouse;
    std::int32_t hovered = -1;
    for (std::int32_t answer = 0; answer < box.answerCount; ++answer)
    {
        const Ui::Rect place = Ui::AnswerBoxOf(y, answer);
        fill.view.answerTops.push_back(place.y);
        const Ui::Rect zone = ArtZoneOf(fill, "respuesta", answer, place);
        if (zone.x <= mouse.x && mouse.x <= zone.x + zone.width && zone.y <= mouse.y && mouse.y < zone.y + zone.height)
            hovered = answer;
    }
    for (std::int32_t answer = 0; answer < box.answerCount; ++answer)
    {
        const std::size_t first = static_cast<std::size_t>(answer) * Ui::DialogRowBytes;
        if (box.answers[first] == '\0')
            continue;
        Ui::AddDialogRow(fill.context, fill.view.rows,
                         {.x = CenterX, .y = y, .kind = answer == hovered ? "respuesta-encima" : "amarillo"},
                         Ui::DialogAnswer(box, static_cast<std::size_t>(answer)));
        y += Ui::DialogLineStep;
    }
    return {};
}

// 0x632a2b: the event object's box text; without the object, nothing. Devil Square's ranking leaves the hero's own
// color set.
Core::Expected<void, std::string> FillTheEventText(Fill& fill)
{
    const auto& event = fill.states.events.eventObject;
    if (!event)
        return {};
    if (event->kind == Events::EventMapKind::DevilSquare && event->field24 > 0)
        fill.view.leftKind = "propio";
    return Events::FillTheEventBoxRows(fill.context, *event, fill.view.rows);
}
} // namespace

Core::Expected<void, std::string> FillTheBoxText(Fill& fill, std::int32_t id)
{
    const Ui::DialogBoxState& box = fill.context.world.DialogBox();
    std::int32_t y = Ui::DialogTextTop(box, id);
    for (std::int32_t row = 0; row < box.lineCount; ++row, y += Ui::DialogLineStep)
        Ui::AddDialogRow(fill.context, fill.view.rows, {.x = CenterX, .y = y},
                         Ui::DialogRow(box, static_cast<std::size_t>(row)));
    if (id == Ui::AnswersDialog)
        return FillTheAnswers(fill, y);
    return {};
}

bool IsABoxDialog(std::int32_t id)
{
    return id == Ui::MessageBoxDialog || id == Ui::PagedDialog || id == Ui::AnswersDialog ||
           id == DevilSquareBoxDialog || id == BloodCastleBoxDialog || id == ChaosCastleBoxDialog;
}

// 0x630e14..0x6313ff: the frame, the buttons and 0x8c's arrows; then the tail's texts.
Core::Expected<void, std::string> FillTheBoxDialog(Fill& fill, std::int32_t id)
{
    Ui::DialogView& view = fill.view;
    const Ui::DialogBoxState& box = fill.context.world.DialogBox();
    view.layer = Ui::DialogLayer::Box;
    view.frameTop = BoxTop;
    view.frameRows = BoxRowsOf(box, id);
    AddTheBoxButtons(fill);
    if (id == Ui::PagedDialog)
    {
        view.kind = "paginas";
        view.arrows = {ArrowOf(fill, 0, box.page == 0, LeftArrowLeft, LeftArrowRight),
                       ArrowOf(fill, 1, box.page == box.lastPage, RightArrowLeft, RightArrowRight)};
        return FillTheBoxText(fill, id);
    }
    if (id == Ui::MessageBoxDialog || id == Ui::AnswersDialog)
    {
        view.kind = id == Ui::MessageBoxDialog ? "mensaje" : "respuestas";
        return FillTheBoxText(fill, id);
    }
    view.kind = "evento";
    return FillTheEventText(fill);
}
} // namespace Client::Hud::Dialogs

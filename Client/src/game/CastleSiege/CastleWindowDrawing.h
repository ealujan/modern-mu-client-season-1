#pragma once

#include "Ui/HelpView.h"
#include "Ui/BoxedText.h"
#include "Ui/Widget.h"
#include "Core/Expected.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "CastleSiege/CastleWindowView.h"
#include "GameApi.h"
#include "Ui/GameHudContext.h"
#include "CastleSiege/CastleSeniorWindow.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/OldWindowBase.h"
#include "Crt/SprintfFormat.h"

#include <cstdint>
#include <string>
#include <vector>
#include <string_view>
#include <utility>

namespace Client::CastleSiege::CastleDraw
{
// The fills: what the draw reads and writes of the game, in its order and with its rand(), into the view; they draw
// nothing. A failed fill keeps the writes made before it.

// Where the layer's document, laid out with the view's page, puts the zone; `original` without one.
[[nodiscard]] Ui::Rect Placed(const CastlePorts* ports, CastleLayer layer, const CastleViews& views,
                              std::string_view zone, int index, Ui::Rect original);
// The box of a button of `size` at (x, y).
[[nodiscard]] constexpr Ui::Rect ButtonAt(std::int32_t x, std::int32_t y, const Ui::Rect& size)
{
    return {.x = x, .y = y, .width = size.width, .height = size.height};
}
// Placed for a button, whose box without a zone is `original`: the button takes the size and the game clicks it where
// the point returned says.
[[nodiscard]] Ui::Point PlaceTheButton(const CastlePorts* ports, CastleLayer layer, const CastleViews& views,
                                       Ui::OldButton& button, CastleButtonId id, const Ui::Rect& original);
// Center without the drawing: the columns the text goes out in, by the same measure.
[[nodiscard]] Ui::BoxedText Boxed(Ui::GameHudContext& context, std::string_view bytes, std::int32_t width = 190);
// Where a page's text goes: the registration's and the hunting ground's are all at x 450 in 190 units, so a bare top
// converts to it.
struct LinePlace
{
    LinePlace(std::int32_t lineTop, std::int32_t lineLeft = 450, std::int32_t lineWidth = 190)
        : top(lineTop), left(lineLeft), width(lineWidth)
    {
    }

    std::int32_t top;
    std::int32_t left;
    std::int32_t width;
};

// The line's look by what the DC holds: its color, and with white its font.
[[nodiscard]] std::string_view KindOfTheDc(const Ui::GameHudContext& context);
// A boxed text of the page at its place, its kind by KindOfTheDc.
void AddLine(Ui::GameHudContext& context, std::vector<CastleTextView>& lines, std::string_view slot, LinePlace at,
             std::string_view bytes);
[[nodiscard]] Core::Expected<void, std::string> AddText(Ui::GameHudContext& context, std::vector<CastleTextView>& lines,
                                                        std::string_view slot, LinePlace at, std::uint32_t address);
template <typename... Args>
[[nodiscard]] Core::Expected<void, std::string> AddFormatted(Ui::GameHudContext& context,
                                                             std::vector<CastleTextView>& lines, std::string_view slot,
                                                             LinePlace at, std::uint32_t address, Args... args)
{
    auto text = CastleUi::Text(context.texts, address);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    AddLine(context, lines, slot, at, Crt::Sprintf(text.Value(), args...));
    return {};
}
[[nodiscard]] Core::Expected<void, std::string> FillButton(Ui::GameHudContext& context, Ui::OldButton& button,
                                                           CastleButtonId id, std::int32_t x, std::int32_t y,
                                                           std::uint32_t label, std::int32_t state,
                                                           CastleButtonView& view);
[[nodiscard]] Core::Expected<void, std::string> FillBack(Ui::GameHudContext& context, std::uint32_t title,
                                                         Ui::BoxedText& view);
// The close button's help where the mouse is over the square.
[[nodiscard]] Core::Expected<void, std::string> FillClose(Ui::GameHudContext& context, Ui::Rect button,
                                                          Ui::HelpView& help);
// 0x64d860, 0x64a060 and 0x6694c0.
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheRegistration(Ui::GameHudContext& context,
                                                                             SiegeRegistrationWindow& window,
                                                                             CastleRegistrationView& view,
                                                                             const CastlePorts* ports = nullptr);
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheHunt(Ui::GameHudContext& context,
                                                                     HuntZoneWindow& window, CastleHuntView& view,
                                                                     const CastlePorts* ports = nullptr);
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheSenior(Ui::GameHudContext& context,
                                                                       CastleSeniorWindow& window, CastleData& data,
                                                                       std::int32_t tab, CastleSeniorView& view,
                                                                       const CastlePorts* ports = nullptr);
// The list's frame, its headers (the lines of slot "cabecera") and the rows it shows.
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheGuildList(Ui::GameHudContext& context,
                                                                          SiegeRegistrationWindow& window,
                                                                          bool registered,
                                                                          CastleRegistrationView& view);
} // namespace Client::CastleSiege::CastleDraw

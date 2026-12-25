#pragma once

#include "Ui/HelpView.h"
#include "Ui/BoxedText.h"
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
void Center(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
            std::int32_t width = 190);
[[nodiscard]] Core::Expected<void, std::string> Text(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                     std::uint32_t address, std::int32_t width = 190);
template <typename... Args>
[[nodiscard]] Core::Expected<void, std::string> FormattedWidth(Ui::GameHudContext& context, std::int32_t x,
                                                               std::int32_t y, std::int32_t width,
                                                               std::uint32_t address, Args... args)
{
    auto text = CastleUi::Text(context.texts, address);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    Center(context, x, y, Crt::Sprintf(text.Value(), args...), width);
    return {};
}
template <typename... Args>
[[nodiscard]] Core::Expected<void, std::string> Formatted(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                          std::uint32_t address, Args... args)
{
    return FormattedWidth(context, x, y, 190, address, args...);
}
[[nodiscard]] Core::Expected<void, std::string> Button(Ui::GameHudContext& context, Ui::OldButton& button,
                                                       std::int32_t x, std::int32_t y, std::uint32_t label,
                                                       std::int32_t state);
[[nodiscard]] Core::Expected<void, std::string> Back(Ui::GameHudContext& context, std::int32_t x, std::uint32_t title);
[[nodiscard]] Core::Expected<void, std::string> Close(Ui::GameHudContext& context, std::int32_t x);
// The fills: what the draw reads and writes of the game, in its order and with its rand(), into the view; they draw
// nothing. A failed fill keeps the writes made before it.

// Center without the drawing: the columns the text goes out in, by the same measure.
[[nodiscard]] Ui::BoxedText Boxed(Ui::GameHudContext& context, std::string_view bytes, std::int32_t width = 190);
// A boxed text of the page at (450, top), its kind by the font the DC holds.
void AddLine(Ui::GameHudContext& context, std::vector<CastleTextView>& lines, std::string_view slot, std::int32_t top,
             std::string_view bytes);
[[nodiscard]] Core::Expected<void, std::string> AddText(Ui::GameHudContext& context, std::vector<CastleTextView>& lines,
                                                        std::string_view slot, std::int32_t top, std::uint32_t address);
template <typename... Args>
[[nodiscard]] Core::Expected<void, std::string> AddFormatted(Ui::GameHudContext& context,
                                                             std::vector<CastleTextView>& lines, std::string_view slot,
                                                             std::int32_t top, std::uint32_t address, Args... args)
{
    auto text = CastleUi::Text(context.texts, address);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    AddLine(context, lines, slot, top, Crt::Sprintf(text.Value(), args...));
    return {};
}
[[nodiscard]] Core::Expected<void, std::string> FillButton(Ui::GameHudContext& context, Ui::OldButton& button,
                                                           CastleButtonId id, std::int32_t x, std::int32_t y,
                                                           std::uint32_t label, std::int32_t state,
                                                           CastleButtonView& view);
[[nodiscard]] Core::Expected<void, std::string> FillBack(Ui::GameHudContext& context, std::uint32_t title,
                                                         Ui::BoxedText& view);
[[nodiscard]] Core::Expected<void, std::string> FillClose(Ui::GameHudContext& context, std::int32_t x,
                                                          Ui::HelpView& help);
// 0x64d860 and 0x64a060.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
FillTheRegistration(Ui::GameHudContext& context, SiegeRegistrationWindow& window, CastleRegistrationView& view);
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheHunt(Ui::GameHudContext& context,
                                                                     HuntZoneWindow& window, CastleHuntView& view);
[[nodiscard]] Core::Expected<void, std::string> Senior(Ui::GameHudContext& context,
                                                       CastleSiege::CastleSeniorWindow& window,
                                                       CastleSiege::CastleData& data, std::int32_t tab);
// The list's frame, its headers (the lines of slot "cabecera") and the rows it shows.
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheGuildList(Ui::GameHudContext& context,
                                                                          SiegeRegistrationWindow& window,
                                                                          bool registered,
                                                                          CastleRegistrationView& view);
} // namespace Client::CastleSiege::CastleDraw

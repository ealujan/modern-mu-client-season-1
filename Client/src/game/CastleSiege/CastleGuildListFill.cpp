#include "Kernel/ShownName.h"
#include "Render/Text/FontSet.h"
#include "CastleSiege/CastleWindowDrawing.h"

#include "CastleSiege/CastleWindowView.h"
#include "Core/Expected.h"
#include "Core/MixedText.h"
#include "Core/Windows1252.h"
#include "Render/PackedColor.h"
#include "Render/Text/TextLayout.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "Ui/GameHudContext.h"
#include "Kernel/WorldState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace Client::CastleSiege::CastleDraw
{
namespace
{
// What 0x5542f0 measures after it draws a text that is not empty (the text's height).
void MeasureTheDrawn(Ui::GameHudContext& context, std::string_view bytes)
{
    if (!bytes.empty())
        static_cast<void>(context.measure.Measure(context.hud.dcFont, bytes));
}

// 0x46fe00 (the siege guilds) and 0x470d50 (the registered ones).
Core::Expected<void, std::string> Head(Ui::GameHudContext& context, Ui::OldList& list, std::size_t count,
                                       bool registered, CastleRegistrationView& view)
{
    const auto& base = list.base;
    view.list = Ui::FrameOfTheList(
        list, count,
        {.mouseX = context.mouse.x, .mouseY = context.mouse.y, .leftClick = context.world.Mouse().pendingClick});
    constexpr std::array<std::uint32_t, 4> SiegeHeaders{0x76ca724, 0x772d07c, 0x772d1a8, 0x772d2d4};
    constexpr std::array<std::uint32_t, 3> RegisteredHeaders{0x76ca724, 0x7732860, 0x773298c};
    constexpr std::array<std::int32_t, 4> SiegeLeft{5, 63, 98, 123};
    constexpr std::array<std::int32_t, 3> RegisteredLeft{5, 80, 120};
    const std::size_t columns = registered ? RegisteredHeaders.size() : SiegeHeaders.size();
    for (std::size_t i = 0; i < columns; ++i)
    {
        auto label = CastleUi::Text(context.texts, registered ? RegisteredHeaders[i] : SiegeHeaders[i]);
        if (!label.HasValue())
            return Core::Unexpected(std::move(label).Error());
        view.lines.push_back({.text = {.text = Core::ReadMixed(label.Value())},
                              .kind = "titulo",
                              .slot = "cabecera",
                              .left = base.x + (registered ? RegisteredLeft[i] : SiegeLeft[i]),
                              .top = base.y - base.height - 12});
        MeasureTheDrawn(context, label.Value());
    }
    return {};
}

// The columns after the name: they end at their anchor, even with a fractional rx.
Core::Expected<void, std::string> Columns(Ui::GameHudContext& context, const Ui::OldList& list,
                                          const CastleSiege::CastleGuildRow& item, bool registered,
                                          CastleGuildRowView& row)
{
    const auto add = [&](std::int32_t x, std::string_view text)
    {
        const auto left = Render::Text::EndingAt(list.base.x + x, context.measure.Measure(context.hud.dcFont, text),
                                                 context.canvas.area);
        row.columns.push_back({.text = Core::ReadMixed(text), .left = left});
        MeasureTheDrawn(context, text);
    };
    auto first = CastleUi::Text(context.texts, registered ? (item.first == 1 ? 0x7732be4 : 0x7732ab8)
                                                          : (item.first == 0 ? 0x772d52c : 0x772d400));
    if (!first.HasValue())
        return Core::Unexpected(std::move(first).Error());
    if (registered)
    {
        add(104, first.Value());
        auto second = CastleUi::Text(context.texts, item.second == 1 ? 0x7732d10 : 0x7732e3c);
        if (!second.HasValue())
            return Core::Unexpected(std::move(second).Error());
        add(141, second.Value());
    }
    else
    {
        add(89, std::to_string(std::bit_cast<std::int32_t>(item.marks)));
        add(124, first.Value());
        add(144, std::to_string(item.second));
    }
    return {};
}

// 0x470360 (the siege guilds) and 0x471280 (the registered ones): 1 with the row added, 0 with it skipped.
Core::Expected<std::int32_t, std::string> Row(Ui::GameHudContext& context, CastleSiege::SiegeRegistrationWindow& window,
                                              bool registered, std::int32_t visual, std::size_t at,
                                              CastleRegistrationView& view)
{
    const auto& list = registered ? window.registeredGuildList : window.siegeGuildList;
    const auto& item = (registered ? window.registeredGuilds : window.siegeGuilds)[at];
    const std::string_view name(item.name.data());
    if (!registered)
    {
        auto names = CastleUi::GuildNames(context.world);
        if (!names.HasValue())
            return Core::Unexpected(std::move(names).Error());
        // 0x64de50: the registration's state (+0x1c) above 3.
        if (name != names.Value().first && name != names.Value().second && window.state <= 3)
            return 0;
    }
    CastleGuildRowView row;
    row.top = Ui::ListRowY(list, registered ? window.registeredGuilds.size() : window.siegeGuilds.size(), visual);
    const bool highlighted = registered ? item.first == 1 : list.selection == list.scroll + visual + 1;
    if (highlighted)
    {
        row.kind = registered ? "inscripta" : "elegida";
        if (!registered)
            context.hud.textColors.text = Render::PackedColor{0xff000000u};
    }
    else
        context.hud.textColors.text = Render::PackedColor{0xffc8dce6u};
    context.hud.textColors.background = Render::PackedColor{};
    row.color = context.hud.textColors.text;
    row.name = Kernel::ShownName(name, context.world.Encodings().server);
    MeasureTheDrawn(context, row.name);
    // 0x47057f/0x4705de/0x470627 and 0x471404/0x471465: mode 4 of 0x465950, width 0.
    if (auto columns = Columns(context, list, item, registered, row); !columns.HasValue())
        return Core::Unexpected(std::move(columns).Error());
    view.rows.push_back(std::move(row));
    return 1;
}
} // namespace

Core::Expected<void, std::string> FillTheGuildList(Ui::GameHudContext& context,
                                                   CastleSiege::SiegeRegistrationWindow& window, bool registered,
                                                   CastleRegistrationView& view)
{
    auto& list = registered ? window.registeredGuildList : window.siegeGuildList;
    const auto count = registered ? window.registeredGuilds.size() : window.siegeGuilds.size();
    view.registeredList = registered;
    if (auto head = Head(context, list, count, registered, view); !head.HasValue())
        return head;
    // 0x47a80c..0x47a8ed: from the first in view in the normal font; a skipped row takes no place.
    std::size_t at = Ui::FirstShownInTheList(list);
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    for (std::int32_t row = 0; row < list.rows && at < count; ++row, ++at)
    {
        auto shown = Row(context, window, registered, row, at, view);
        if (!shown.HasValue())
            return Core::Unexpected(std::move(shown).Error());
        if (shown.Value() == 0)
            --row;
    }
    return {};
}
} // namespace Client::CastleSiege::CastleDraw

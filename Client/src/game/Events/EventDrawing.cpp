#include "Kernel/ShownName.h"
#include "Events/EventDrawing.h"

#include "Actors/ActorName.h"
#include "Core/Expected.h"
#include "Core/Letters.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Kernel/ActorState.h"
#include "Chat/ChatBubbles.h"
#include "Events/EventMapObject.h"
#include "Tables/TextIndex.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/DialogRows.h"
#include "Ui/DialogView.h"
#include "Ui/HudText.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/KitColors.h"
#include "Crt/OriginalFormat.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Events
{
Core::Expected<std::string, std::string> FormattedInBuffer(const Tables::TextTable* texts, Crt::FormatFunction function,
                                                           std::string_view format,
                                                           std::span<const Crt::FormatArgument> arguments,
                                                           std::size_t buffer, std::string_view where)
{
    auto text = Crt::FormatOriginal(function, format, arguments, where);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    if (Ui::PassesTheBuffer(texts, Core::LettersIn(text.Value()), buffer))
        return Core::Unexpected(std::format("{}: \"{}\" ocupa {} bytes con su '\\0' y el buffer de la pila tiene {}",
                                            where, text.Value(), Core::LettersIn(text.Value()) + 1, buffer));
    return text;
}

Core::Expected<std::string, std::string> FormattedTextInBuffer(const Ui::GameHudContext& context,
                                                               Crt::FormatFunction function, std::size_t index,
                                                               std::span<const Crt::FormatArgument> arguments,
                                                               std::size_t buffer, std::string_view where)
{
    const std::optional<std::string_view> format = Ui::TextAt(context.texts, index);
    if (!format)
        return Core::Unexpected(std::format("{}: sin el texto {} de Text.bmd", where, index));
    return FormattedInBuffer(context.texts, function, *format, arguments, buffer, where);
}

namespace
{
using Render::Text::FontKind;
using Result = Core::Expected<void, std::string>;

constexpr Render::PackedColor WhiteText = Ui::KitColors::White;
constexpr std::size_t CastleTextBuffer = 0x100;

// 0x632a2b → method +0x10: the texts of the results boxes, *static*. Their glColor3f: "titulo" (0.5; 1; 0.5) at
// 0x40bdfe, 0x40c452 and 0x405232, "cabecera" (0.5; 0.5; 1) at 0x40be76 and "propio" (0.9; 0.9; 0) at 0x40bf26.
constexpr int BoxCenter = 0x140;
constexpr Render::PackedColor ExperienceColor{0xffd2ffd2u};
constexpr Render::PackedColor ZenColor{0xffd2d2ffu};
constexpr Render::PackedColor PointsColor{0xffffd2d2u};
// 0x40c46c..0x40c495: 857 and 858 with +0x24, 859 and 860 without it; 861, 862 (only with +0x24) and 863 with dwords
// +0x3c, +0x40 and +0x38.
constexpr std::size_t BloodCastleWonText = 857;
constexpr std::size_t BloodCastleQuestText = Tables::Texts::CompletedSuccessfullyText;
constexpr std::size_t BloodCastleLostText = 859;
constexpr std::size_t BloodCastleFailedText = 860;
constexpr std::size_t ExperienceText = 861;
constexpr std::size_t ZenText = 862;
constexpr std::size_t BloodCastlePointsResultText = 863;
// 0x40524c..0x405379: 1151 and "%s %s" with 1152 and 858 with +0x24; "%s %s" with 1152 and 860 and 1153 without it;
// 861, 1162 and 1163 with +0x3c, +0x38 and +0x40.
constexpr std::size_t ChaosCastleWonText = 1151;
constexpr std::size_t ChaosCastleQuestText = 1152;
constexpr std::size_t ChaosCastleRetryText = 1153;
constexpr std::size_t ChaosCastleMonstersText = 1162;
constexpr std::size_t ChaosCastlePlayersText = 1163;
constexpr std::string_view TwoTextsFormat = "%s %s"; // 0x6c6350
// 0x40bdd0: the columns from 0xdb (+0x10, +0x34, +0x3a, +0x26), 647 at (0xe5, 0x46), 648 with the hero's name at
// (0xe5, 0x56), titles 680..684 at y 0x6e (without 681, and 682 ten further right) and the rows from 0x7e in steps of
// 16; the last, the hero's own, with 685 at 0x11e and the row at 0x12e.
constexpr std::array<int, 5> RankingColumns{0xdb, 0xeb, 0x11f, 0x159, 0x17f};
constexpr int RankingTitleLeft = 0xe5;
constexpr std::size_t RankingCongratulationsText = 647;
constexpr std::size_t RankingHonorText = 648;
constexpr std::size_t FirstRankingHeaderText = 680;
constexpr std::size_t SkippedRankingHeaderText = 681;
constexpr std::size_t OwnRankingText = 685;
constexpr int RankingHeaderTop = 0x6e;
constexpr int RankingFirstRow = 0x7e;
constexpr int RankingRowStep = 0x10;
constexpr int OwnRankingTitleTop = 0x11e;
constexpr int OwnRankingRow = 0x12e;
constexpr std::string_view RankFormat = "%2d";   // 0x6c63c0
constexpr std::string_view ScoreFormat = "%10d"; // 0x6c63b8
constexpr std::string_view RewardFormat = "%6d"; // 0x6c63b4
// A results record: 24 bytes, the name in the first 10 and dwords +0xc, +0x10 and +0x14.
constexpr std::size_t ResultRecordBytes = 24;
constexpr std::size_t ResultNameBytes = 10;

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// Dword `offset` of the 0x108 bytes of +0x2c (the 24-byte records that 93 copies).
std::int32_t ResultDword(const EventMapObject& event, std::size_t offset)
{
    return event.field2c[offset / sizeof(std::int32_t)];
}

// The 10 name bytes of record `record`, up to the first 0 (0x40bfa4..0x40bfe8: 11 bytes at 0 and the record's 10 on
// top).
std::string ResultName(const EventMapObject& event, std::size_t record)
{
    std::string name;
    for (std::size_t at = 0; at < ResultNameBytes; ++at)
    {
        const std::size_t byte = record * ResultRecordBytes + at;
        const auto word = static_cast<std::uint32_t>(event.field2c[byte / sizeof(std::int32_t)]);
        const auto value = static_cast<char>((word >> ((byte % sizeof(std::int32_t)) * 8U)) & 0xffU);
        if (value == '\0')
            break;
        name.push_back(value);
    }
    return name;
}

// The box's texts as rows of the dialog view: where they go and the glColor3f that tints them.
struct BoxText
{
    Ui::GameHudContext& context;
    std::vector<Ui::DialogRowView>& rows;
    std::string_view tint = "normal";
};

void AddLine(BoxText& box, int x, int y, std::string_view text)
{
    Ui::AddDialogRow(box.context, box.rows, {.x = x, .y = y, .centered = false, .kind = box.tint}, text);
}

void AddCentered(BoxText& box, int y, std::string_view text)
{
    Ui::AddDialogRow(box.context, box.rows, {.x = BoxCenter, .y = y, .kind = box.tint}, text);
}

Result AddTheRankingHeaders(BoxText& box)
{
    for (std::size_t column = 0; column < RankingColumns.size(); ++column)
    {
        const std::size_t index = FirstRankingHeaderText + column;
        if (index == SkippedRankingHeaderText)
            continue;
        auto header = TextOf(box.context, index, "0x40beb9");
        if (!header.HasValue())
            return Core::Unexpected(std::move(header).Error());
        const int x = RankingColumns[column] + (column == 2 ? 10 : 0);
        AddLine(box, x, RankingHeaderTop, header.Value());
    }
    return {};
}

Result AddTheRankingCells(BoxText& box, const EventMapObject& event, std::size_t record, int y)
{
    struct Cell
    {
        Render::PackedColor color;
        std::string_view format;
        std::size_t offset;
        std::string_view where;
    };
    const std::array<Cell, 3> cells{{{PointsColor, ScoreFormat, 0xc, "0x40c011"},
                                     {ExperienceColor, RewardFormat, 0x10, "0x40c047"},
                                     {ZenColor, RewardFormat, 0x14, "0x40c07d"}}};
    for (std::size_t cell = 0; cell < cells.size(); ++cell)
    {
        box.context.hud.textColors.text = cells[cell].color;
        const std::array<Crt::FormatArgument, 1> value{
            ResultDword(event, record * ResultRecordBytes + cells[cell].offset)};
        auto text = FormattedInBuffer(box.context.texts, Crt::FormatFunction::Wsprintf, cells[cell].format, value,
                                      CastleTextBuffer, cells[cell].where);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        AddLine(box, RankingColumns[cell + 2], y, text.Value());
    }
    return {};
}

// 0x40bdd0: Devil Square.
Result FillTheDevilSquareRanking(BoxText& box, const EventMapObject& event)
{
    constexpr auto Wsprintf = Crt::FormatFunction::Wsprintf;
    box.tint = "titulo";
    auto title = TextOf(box.context, RankingCongratulationsText, "0x40be35");
    if (!title.HasValue())
        return Core::Unexpected(std::move(title).Error());
    AddLine(box, RankingTitleLeft, 0x46, title.Value());
    // 0x40be3a..0x40be6e: wsprintfA with the hero's name (+0x1d9 of [0x743a170]).
    const Kernel::ActorState& hero = box.context.world.Hero();
    const std::string heroName = Actors::ShownNameOf(hero, box.context.world.Encodings().server);
    const std::array<Crt::FormatArgument, 1> nameArguments{Crt::StringArgument{.text = heroName}};
    auto honor =
        FormattedTextInBuffer(box.context, Wsprintf, RankingHonorText, nameArguments, CastleTextBuffer, "0x40be5c");
    if (!honor.HasValue())
        return Core::Unexpected(std::move(honor).Error());
    AddLine(box, RankingTitleLeft, 0x56, honor.Value());
    box.tint = "cabecera";
    if (auto headers = AddTheRankingHeaders(box); !headers.HasValue())
        return headers;
    box.tint = "normal";
    int y = RankingFirstRow;
    const std::int32_t count = event.field24;
    for (std::int32_t row = 0; row < count; ++row)
    {
        // 0x40bf0b..0x40bf1b: record (row + 1) % count: record 0, the hero's own, goes in the last row.
        const auto record = static_cast<std::size_t>((row + 1) % count);
        if ((record + 1) * ResultRecordBytes > event.field2c.size() * sizeof(std::int32_t))
            return Core::Unexpected(std::format("0x40bf1b: el registro {} pasa los 0x108 bytes de +0x2c y lee fuera "
                                                "del objeto de 0x134 bytes",
                                                record));
        std::int32_t rank = row + 1;
        if (row == count - 1)
        {
            box.tint = "propio";
            auto own = TextOf(box.context, OwnRankingText, "0x40bf4c");
            if (!own.HasValue())
                return Core::Unexpected(std::move(own).Error());
            AddLine(box, RankingColumns[0], OwnRankingTitleTop, own.Value());
            y = OwnRankingRow;
            rank = event.field28;
        }
        const std::array<Crt::FormatArgument, 1> rankArguments{rank};
        auto rankText =
            FormattedInBuffer(box.context.texts, Wsprintf, RankFormat, rankArguments, CastleTextBuffer, "0x40bf7e");
        if (!rankText.HasValue())
            return Core::Unexpected(std::move(rankText).Error());
        box.context.hud.textColors.text = WhiteText;
        AddLine(box, RankingColumns[0], y, rankText.Value());
        AddLine(box, RankingColumns[1], y,
                Kernel::ShownName(ResultName(event, record), box.context.world.Encodings().server));
        if (auto cells = AddTheRankingCells(box, event, record, y); !cells.HasValue())
            return cells;
        y += RankingRowStep;
    }
    return {};
}

Result AddTheResultText(BoxText& box, int y, std::size_t index, std::string_view where)
{
    auto text = TextOf(box.context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    AddCentered(box, y, text.Value());
    return {};
}

Result AddTheChaosCastleTitles(BoxText& box, bool won)
{
    auto quest = TextOf(box.context, ChaosCastleQuestText, "0x40527c");
    auto second = TextOf(box.context, won ? BloodCastleQuestText : BloodCastleFailedText, "0x40527c");
    if (!quest.HasValue())
        return Core::Unexpected(std::move(quest).Error());
    if (!second.HasValue())
        return Core::Unexpected(std::move(second).Error());
    const std::array<Crt::FormatArgument, 2> arguments{
        Crt::TextArgument{.index = ChaosCastleQuestText, .text = quest.Value()},
        Crt::TextArgument{.index = won ? BloodCastleQuestText : BloodCastleFailedText, .text = second.Value()}};
    auto joined = FormattedInBuffer(box.context.texts, Crt::FormatFunction::Wsprintf, TwoTextsFormat, arguments,
                                    CastleTextBuffer, won ? "0x40527c" : "0x4052b2");
    if (!joined.HasValue())
        return Core::Unexpected(std::move(joined).Error());
    if (!won)
    {
        AddCentered(box, 0x50, joined.Value());
        return AddTheResultText(box, 0x60, ChaosCastleRetryText, "0x4052d3");
    }
    if (auto drawn = AddTheResultText(box, 0x50, ChaosCastleWonText, "0x405258"); !drawn.HasValue())
        return drawn;
    AddCentered(box, 0x60, joined.Value());
    return {};
}

// 0x40c440 and 0x405220: the two titles (with 0x623690 at x 0x140) and the rows in font 0x5763558.
Result FillTheCastleResult(BoxText& box, const EventMapObject& event)
{
    constexpr auto Wsprintf = Crt::FormatFunction::Wsprintf;
    const bool bloodCastle = event.kind == EventMapKind::BloodCastle;
    const bool won = event.field24 != 0;
    box.tint = "titulo";
    const auto line = [&](int y, std::string_view text) { AddCentered(box, y, text); };
    const auto textLine = [&](int y, std::size_t index, std::string_view where)
    { return AddTheResultText(box, y, index, where); };
    if (bloodCastle)
    {
        if (auto drawn = textLine(0x46, won ? BloodCastleWonText : BloodCastleLostText, "0x40c478"); !drawn.HasValue())
            return drawn;
        if (auto drawn = textLine(0x56, won ? BloodCastleQuestText : BloodCastleFailedText, "0x40c4a1");
            !drawn.HasValue())
            return drawn;
    }
    else if (auto titles = AddTheChaosCastleTitles(box, won); !titles.HasValue())
        return titles;
    // 0x40c4a9..0x40c4dd and 0x4052db..0x40530a: glColor3f(1, 1, 1), font 0x5763558 and the experience.
    box.tint = "normal";
    box.context.hud.textColors.text = WhiteText;
    box.context.hud.dcFont = FontKind::Bold;
    box.context.hud.textColors.text = ExperienceColor;
    const auto valueLine = [&](int y, std::size_t index, std::size_t offset, std::string_view where) -> Result
    {
        const std::array<Crt::FormatArgument, 1> value{ResultDword(event, offset - 0x2c)};
        auto text = FormattedTextInBuffer(box.context, Wsprintf, index, value, CastleTextBuffer, where);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        line(y, text.Value());
        return {};
    };
    if (!bloodCastle)
    {
        if (auto drawn = valueLine(0x7e, ExperienceText, 0x3c, "0x405324"); !drawn.HasValue())
            return drawn;
        if (auto drawn = valueLine(0x92, ChaosCastleMonstersText, 0x38, "0x40534c"); !drawn.HasValue())
            return drawn;
        return valueLine(0xa6, ChaosCastlePlayersText, 0x40, "0x405377");
    }
    if (auto drawn = valueLine(0x6a, ExperienceText, 0x3c, "0x40c4f7"); !drawn.HasValue())
        return drawn;
    int y = 0x82;
    if (won)
    {
        box.context.hud.textColors.text = ZenColor;
        if (auto drawn = valueLine(y, ZenText, 0x40, "0x40c535"); !drawn.HasValue())
            return drawn;
        y = 0x9a;
    }
    box.context.hud.textColors.text = PointsColor;
    return valueLine(y, BloodCastlePointsResultText, 0x38, "0x40c56b");
}

} // namespace

Result FillTheEventBoxRows(Ui::GameHudContext& context, const EventMapObject& event,
                           std::vector<Ui::DialogRowView>& rows)
{
    BoxText box{.context = context, .rows = rows};
    switch (event.kind)
    {
    case EventMapKind::DevilSquare:
        return FillTheDevilSquareRanking(box, event);
    case EventMapKind::BloodCastle:
    case EventMapKind::ChaosCastle:
        return FillTheCastleResult(box, event);
    }
    return {};
}
} // namespace Client::Events

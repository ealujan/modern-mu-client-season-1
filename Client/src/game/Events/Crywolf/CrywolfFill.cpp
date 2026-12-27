#include "Events/Crywolf/CrywolfFill.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Crt/OriginalFormat.h"
#include "Events/Crywolf/CrywolfContract.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Events/EventsState.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/WorldState.h"
#include "Math/Ftol.h"
#include "Math/X87.h"
#include "Protocol/Events/Events.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/KitColors.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Events::Crywolf
{
namespace
{
using Render::Text::FontKind;
using Result = Core::Expected<void, std::string>;
constexpr auto Wsprintf = Crt::FormatFunction::Wsprintf;

using Math::F32;

// [ebp-0x1d8]..[ebp-0xac]: the 300 bytes of the wsprintfA buffer ([0x6b851c]).
constexpr std::size_t TextBuffer = 300;

// 0x436734, 0x4367ed and 0x436a32: the titles in 0xff1594ff, which stays for the rest of the HUD, the rows in white
// and the notice in 0xffff00ff, over 0.
constexpr Render::PackedColor TitleColor{0xff1594ffu};
constexpr Render::PackedColor WhiteText = Ui::KitColors::White;
constexpr Render::PackedColor NoticeColor{0xffff00ffu};
// 0x436723..0x4367db: "%s" (0x6c7084) with 680, 681, 1973 and 1977.
constexpr std::array<std::size_t, 4> Headers{680, 681, 1973, 1977};
// 0x4367fd..0x436a27: five rows from y 0xaf in steps of 15, with "%d" (0x6c7440) of the place, "%s" of the name, the
// class and "%d" of the points.
constexpr int FirstRow = 0xaf;
constexpr int RowStep = 0xf;
constexpr std::int32_t EmptyRow = -1;
constexpr std::string_view TextFormat = "%s";   // 0x6c7084
constexpr std::string_view NumberFormat = "%d"; // 0x6c7440
// 0x43688b..0x4369c1: the class by the 3 low bits, 20 to 24, and with something in the upper ones (>> 3) 25 to 27 for
// the first three; with 5 or more, the buffer keeps the name.
constexpr std::array<std::size_t, 5> ClassTexts{20, 21, 22, 23, 24};
constexpr std::array<std::size_t, 3> SecondClassTexts{25, 26, 27};
constexpr std::uint8_t ClassBits = 7;
constexpr unsigned SecondClassShift = 3;
// 0x436a3c..0x436a9a: with the notice at 1, 2000 and 2001; otherwise 2009 and 2010.
constexpr std::size_t WonText = 2000;
constexpr std::size_t WonSecondText = 2001;
constexpr std::size_t LostText = 2009;
constexpr std::size_t LostSecondText = 2010;
constexpr std::int32_t ButtonPushed = 5;

// 0x436274..0x43656f: the contract window (0x723a44 at 1 or 2): with 1, the No (which closes with 0x723bdc at 1) and
// the Yes (with 2); with 2, the OK (with 3). The lines are centered at x 0x13d: the first at y 0xe3 with a second line
// and at 0xef without, and the second at 0xee.
constexpr std::uint8_t QuestionWindow = 1;
constexpr std::uint8_t NoticeWindow = 2;
struct ContractButton
{
    std::string_view zone;
    Ui::Rect box;
    std::int32_t pushed;
};
constexpr std::array<ContractButton, 2> QuestionButtons{
    {{RefuseZone, ContractRefuseBox, 1}, {AcceptZone, ContractAcceptBox, 2}}};
constexpr std::array<ContractButton, 1> NoticeButtons{{{ConfirmZone, ContractConfirmBox, 3}}};
constexpr std::int32_t ContractFirstLineY = 0xe3;
constexpr std::int32_t ContractSingleLineY = 0xef;
constexpr std::int32_t ContractSecondLineY = 0xee;

// 0x436b97..0x436bc3: with the notice at 1, the count rises and at 400 goes back to 0 with the notice at 0.
constexpr std::int32_t NoticeFrames = 0x190;
// 0x436bd3..0x436c0c: the alpha wave, (2 · count) % 140, peaking at 70.
constexpr std::int32_t AlphaPeriod = 0x8c;
constexpr std::int32_t AlphaPeak = 0x46;
constexpr double AlphaStep = static_cast<double>(0.01f); // 0x6b88d4
constexpr double AlphaBase = static_cast<double>(0.3f);  // 0x6b89dc
// 0x436c0c..0x436c27: what the rank has left drops by 15 down to 0.
constexpr std::int32_t RankStep = 0xf;
// 0x436c27..0x436d37: banner 0x6b6 + 0x6c73dc: still at 150 with 15 · count over 479; with the notice at 0, at
// 15 · count + 150 and the count rises (and past 479, the notice at −1 and the rank at 0x186); with another, it enters
// from 15 · count − 329.
constexpr std::int32_t BannerStep = 15;
constexpr std::int32_t BannerEnd = 0x1df;
constexpr float BannerRestX = 150.0f;
constexpr std::int32_t BannerEnterX = 150;
constexpr std::int32_t BannerWidth = 329;
constexpr std::int32_t RankStart = 0x186;
// 0x436d3a..0x436da5: the rank table and the rank, shifted 0x6c73f8 + 250.
constexpr std::int32_t RankLeft = 0xfa;
// 0x436dba..0x43707e: with the rank arrived, its letter (0x6d2 + 0x723bed), the label and the nine digits of 0x723bf0
// right to left; the ones it does not compute at 0 (0x436e1e..0x436e57).
constexpr std::size_t ExperienceDigits = 9;

// 0x4365e3..0x4366cf and 0x437130..0x4371db: the five altars' art: 0x6cd, 0x6ce or 0x6cf with 0x1? in the high nibble;
// 0x6bd or 0x6be (or nothing) otherwise.
constexpr std::uint8_t AltarHighBits = 0xf0;
constexpr std::uint8_t AltarContracted = 0x10;
constexpr std::uint8_t AltarLowBits = 0x0f;
// 0x4370a8..0x43710b: the decoration at 98 + 0x723a40 (0x6b8b14).
constexpr double DecorationTop = 98.0;
// 0x43726f..0x4372c7: glColor3f(1, 0.6, 0.3) and "1948" with 0x723bd8, centered, in font 0x5763554.
constexpr Render::Color StateColor{1.0f, 0.6f, 0.3f, 1.0f};
constexpr std::size_t CountText = 1948;
// 0x4372dc..0x4373f0: the Balgass bar drops to 21 (0x6b8b10) by 1 (0x6b87d4) with 0x723a3d at 1; once down, its art,
// 1949 (with wsprintfA and no arguments) and the bar of 0x6c73d4 · 0.68f wide and 0x6c73d4 · 0.67f / 128 of UV.
constexpr float DecorationDown = 21.0f;
constexpr double DecorationStep = 1.0;
constexpr std::size_t BossText = 1949;
constexpr double BossBarWidth = static_cast<double>(0.68f); // 0x6b8b04
constexpr double BossBarUv = static_cast<double>(0.67f);    // 0x6b8b0c
constexpr double UvPerPixel = 0.0078125;                    // 0x6b8b08
// 0x4373f6..0x437490: the state clock from 0x7239f4: the minutes with the MUL by 0x45e7b273 (>> 46, unsigned / 60000),
// the seconds by _ftol(ms · 1.6666667e-5f · 60f).
constexpr std::uint64_t MinuteMagic = 0x45e7b273u;
constexpr unsigned MinuteShift = 46;
constexpr double SecondPerMs = static_cast<double>(1.6666667e-5f); // 0x6b8b00
constexpr double SecondsPerMinute = 60.0;                          // 0x6b86cc
constexpr std::int32_t ClockSeconds = 0x3c;
// 0x437496..0x43750b: in white, or (1, 0.3, 0.3) with 0x723a3d.
constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr Render::Color AlarmColor{1.0f, 0.3f, 0.3f, 1.0f};
// 0x437512..0x437557: the light, 0x723c08 · 0.89f wide and 0x723c08 · 0.88f / 128 of UV.
constexpr double LightWidth = static_cast<double>(0.89f); // 0x6b8af8
constexpr double LightUv = static_cast<double>(0.88f);    // 0x6b8afc

// 0x430180: with font 0x5763558, glColor3f(1, 1, 1), background 0xaa000000 and 0x63b0e3(10000), the four lines of
// 1957 + 4 · tip at (0xbe, 0x3f + 13 · row), the first in 0xffffc864 and the others in 0xffff9664.
constexpr Render::PackedColor TipBackground{0xaa000000u};
constexpr Render::PackedColor TipTitleColor{0xffffc864u};
constexpr Render::PackedColor TipColor = Ui::KitColors::Cornflower;
constexpr std::uint32_t TipPeriod = 10000;
constexpr std::int32_t TipCount = 4;
constexpr std::int64_t FirstTipText = 1957;
Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// wsprintfA into the 300-byte stack buffer.
Core::Expected<std::string, std::string>
Formatted(std::string_view format, std::span<const Crt::FormatArgument> arguments, std::string_view where)
{
    auto text = Crt::FormatOriginal(Wsprintf, format, arguments, where);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    if (text.Value().size() >= TextBuffer)
        return Core::Unexpected(std::format("{}: \"{}\" ocupa {} bytes con su '\\0' y el buffer de la pila tiene {}",
                                            where, text.Value(), text.Value().size() + 1, TextBuffer));
    return text;
}

// wsprintfA(buffer, "%s", text) of text `index`.
Core::Expected<std::string, std::string> TextInBuffer(const Ui::GameHudContext& context, std::size_t index,
                                                      std::string_view where)
{
    auto text = TextOf(context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    const std::array<Crt::FormatArgument, 1> arguments{Crt::TextArgument{.index = index, .text = text.Value()}};
    return Formatted(TextFormat, arguments, where);
}

// 0x554180's size of a text, even an empty one, scaled to 640 x 480, which the fill keeps as the drawing did; the
// centered ones (0x623690) measure the same. The text as the documents read it.
std::string Measured(Ui::GameHudContext& context, std::string_view bytes)
{
    Kernel::HudState& hud = context.hud;
    const Render::Text::TextExtent extent = context.text.Measure(hud.dcFont, bytes);
    hud.arrowsTextWidth = Render::Text::DesignX(extent.width, context.sprites.Screen());
    hud.arrowsTextHeight = Render::Text::DesignY(extent.height, context.sprites.Screen());
    return Core::DecodeWindows1252(bytes);
}

std::string NameOf(const std::array<char, 11>& name)
{
    std::string text;
    for (const char letter : name)
    {
        if (letter == '\0')
            break;
        text.push_back(letter);
    }
    return text;
}

// 0x43688b..0x4369c1: the class text, or nothing (the buffer keeps the name).
std::optional<std::size_t> ClassTextOf(std::uint8_t classByte)
{
    const std::size_t base = classByte & ClassBits;
    if (base >= ClassTexts.size())
        return std::nullopt;
    const bool second = (classByte >> SecondClassShift) != 0;
    if (second && base < SecondClassTexts.size())
        return SecondClassTexts[base];
    return ClassTexts[base];
}

Core::Expected<CrywolfPlaceView, std::string> FillTheRankingRow(Ui::GameHudContext& context,
                                                                const Kernel::CrywolfInterface& ui, std::size_t place)
{
    CrywolfPlaceView row;
    const std::array<Crt::FormatArgument, 1> placeArguments{static_cast<std::int32_t>(place + 1)};
    auto placeText = Formatted(NumberFormat, placeArguments, "0x43683c");
    if (!placeText.HasValue())
        return Core::Unexpected(std::move(placeText).Error());
    row.place = Measured(context, placeText.Value());
    const std::string name = NameOf(ui.rankingNames[place]);
    const std::array<Crt::FormatArgument, 1> nameArguments{Crt::StringArgument{.text = name}};
    auto buffer = Formatted(TextFormat, nameArguments, "0x436863");
    if (!buffer.HasValue())
        return Core::Unexpected(std::move(buffer).Error());
    row.name = Measured(context, buffer.Value());
    std::string classText = std::move(buffer).Value();
    if (const std::optional<std::size_t> index = ClassTextOf(ui.rankingClasses[place]))
    {
        auto text = TextInBuffer(context, *index, "0x4368a0");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        classText = std::move(text).Value();
    }
    row.className = Measured(context, classText);
    const std::array<Crt::FormatArgument, 1> scoreArguments{ui.dwords6c73e0[place + 1]};
    auto scoreText = Formatted(NumberFormat, scoreArguments, "0x4369eb");
    if (!scoreText.HasValue())
        return Core::Unexpected(std::move(scoreText).Error());
    row.points = Measured(context, scoreText.Value());
    return row;
}

// 0x4366dc..0x436a37: the headers and the rows.
Result FillTheRanking(Ui::GameHudContext& context, const Kernel::CrywolfInterface& ui, CrywolfView& view)
{
    Kernel::HudState& hud = context.hud;
    hud.dcFont = FontKind::Normal;
    hud.textColors = Render::Text::TextColors{.text = TitleColor};
    for (std::size_t header = 0; header < Headers.size(); ++header)
    {
        auto text = TextInBuffer(context, Headers[header], "0x436744");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        view.headers[header] = Measured(context, text.Value());
    }
    hud.textColors = Render::Text::TextColors{.text = WhiteText};
    std::int32_t top = FirstRow;
    for (std::size_t place = 0; place < ui.rankingNames.size(); ++place, top += RowStep)
    {
        if (ui.dwords6c73e0[place + 1] == EmptyRow)
            continue;
        auto row = FillTheRankingRow(context, ui, place);
        if (!row.HasValue())
            return Core::Unexpected(std::move(row).Error());
        row.Value().top = top;
        view.places.push_back(std::move(row).Value());
    }
    return {};
}

// 0x4366dc..0x436b93: the results, with 0x723bf9 at 1.
Result FillTheResults(Ui::GameHudContext& context, Kernel::CrywolfInterface& ui, const EventsState& events,
                      CrywolfView& view)
{
    view.resultsShown = true;
    if (auto ranking = FillTheRanking(context, ui, view); !ranking.HasValue())
        return ranking;
    context.hud.textColors = Render::Text::TextColors{.text = NoticeColor};
    const bool won = ui.message == 1;
    view.result = won ? "ganado" : "perdido";
    const std::array<std::pair<std::size_t, std::string_view>, 2> lines{
        {{won ? WonText : LostText, "0x436a62"}, {won ? WonSecondText : LostSecondText, "0x436a9a"}}};
    for (std::size_t line = 0; line < lines.size(); ++line)
    {
        auto text = TextOf(context, lines[line].first, lines[line].second);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        view.lines[line] = Measured(context, text.Value());
    }
    // 0x436a9f..0x436b8b.
    const bool over = OverTheResultsButton(ui, events, context.mouse.x, context.mouse.y);
    const bool pushed = over && ui.dwords723bdc[0] == ButtonPushed;
    view.resultButton = pushed ? "apretado" : (over ? "encima" : "normal");
    if (pushed)
    {
        // 0x436b15..0x436b21.
        ui.byte723a44 = 0;
        ui.dwords723bdc[0] = 0;
        ui.byte723bf9 = 0;
    }
    return {};
}

// 0x436dba..0x43707e: the rank letter and the nine digits of 0x723bf0.
void FillTheRank(const Kernel::CrywolfInterface& ui, CrywolfView& view)
{
    view.rankArrived = true;
    view.rank = ui.byte723bed;
    // 0x436e1e..0x436e57: digit k with divisor 10^k while the value is not below it (signed); the first, with the
    // divisor at 0, is value % 10.
    const std::int32_t value = ui.dword723bf0;
    std::int32_t divisor = 0;
    for (std::size_t digit = 0; digit < ExperienceDigits; ++digit)
    {
        if (value < divisor)
            break;
        if (divisor > 0)
            view.digits[digit] = (value / divisor) % 10;
        else
        {
            view.digits[digit] = value % 10;
            divisor = 1;
        }
        divisor *= 10;
    }
}

// 0x436b97..0x436bc3: the notice's count; false with the notice gone.
bool CountTheNotice(Kernel::CrywolfInterface& ui)
{
    if (ui.message == 1)
    {
        ++ui.dword6c73d8;
        if (ui.dword6c73d8 >= NoticeFrames)
        {
            ui.dword6c73d8 = 0;
            ui.message = 0;
        }
        return true;
    }
    return ui.message >= 0;
}

// 0x436b97..0x43708c: the notice banner and the rank.
void FillTheNotice(Render::SpriteBatch& sprites, Kernel::CrywolfInterface& ui, CrywolfView& view)
{
    if (!CountTheNotice(ui))
        return;
    const std::int32_t count = ui.dword6c73d8;
    // 0x436bd3..0x436c11: signed IDIV.
    const std::int32_t wave = (count * 2) % AlphaPeriod;
    view.bannerAlpha = wave > AlphaPeak ? F32(1.0 - (static_cast<double>(wave - AlphaPeak) * AlphaStep))
                                        : F32((static_cast<double>(wave) * AlphaStep) + AlphaBase);
    if (ui.dword6c73f8 <= 0)
        ui.dword6c73f8 = 0;
    else
        ui.dword6c73f8 -= RankStep;
    view.noticeShown = true;
    view.banner = ui.dword6c73dc;
    // 0x621c3f: a quad with an alpha leaves the color in white for what follows.
    sprites.SetColor(White);
    if (count * BannerStep > BannerEnd)
        view.bannerLeft = BannerRestX;
    else if (ui.message == 0)
    {
        // 0x436c7b..0x436c90: 5 · (3 · cuenta + 30).
        view.bannerLeft = static_cast<float>((count * BannerStep) + BannerEnterX);
        ++ui.dword6c73d8;
        if (ui.dword6c73d8 * BannerStep > BannerEnd)
        {
            ui.dword6c73d8 = 0;
            ui.message = -1;
            ui.dword6c73f8 = RankStart;
        }
    }
    else
        view.bannerLeft = static_cast<float>((count * BannerStep) - BannerWidth);
    view.rankLeft = ui.dword6c73f8 + RankLeft;
    if (ui.dword6c73f8 == 0)
        FillTheRank(ui, view);
}

// 0x63b0e3(10000): the timeGetTime clock of 0x7d3a0e4 and 0x7d3a0e8; fires with start + period <= now (signed) and
// then starts again on the next call.
bool TipTimerFires(Kernel::CrywolfInterface& ui, std::uint32_t now)
{
    if (ui.tipTimerRestart != 0)
    {
        ui.tipTimerStart = now;
        ui.tipTimerRestart = 0;
    }
    const auto due = static_cast<std::int32_t>(ui.tipTimerStart + TipPeriod);
    if (due <= static_cast<std::int32_t>(now))
    {
        ui.tipTimerRestart = 1;
        return true;
    }
    return false;
}

// 0x430180: the tips of stage 3.
Result FillTheTips(Ui::GameHudContext& context, Kernel::CrywolfInterface& ui, std::uint8_t stage, CrywolfView& view)
{
    if (stage != Protocol::Events::CrywolfReadyStage)
        return {};
    Kernel::HudState& hud = context.hud;
    hud.dcFont = FontKind::Bold;
    context.sprites.SetColor(White);
    hud.textColors.background = TipBackground;
    std::int32_t& tip = ui.dwords6c73e0[0];
    if (TipTimerFires(ui, context.tickCount))
    {
        ++tip;
        if (tip >= TipCount)
            tip = 0;
    }
    for (std::int32_t row = 0; row < TipCount; ++row)
    {
        hud.textColors.text = row == 0 ? TipTitleColor : TipColor;
        const std::int64_t index = FirstTipText + (std::int64_t{tip} * TipCount) + row;
        if (index < 0)
            return Core::Unexpected(std::format("0x430225: el consejo {} lee el texto {} de Text.bmd", tip, index));
        auto text = TextOf(context, static_cast<std::size_t>(index), "0x430237");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        view.tips.push_back(Measured(context, text.Value()));
    }
    return {};
}

// 0x437113..0x4371f5: an altar's kind.
std::string AltarKindOf(std::uint8_t altar)
{
    const std::uint8_t low = altar & AltarLowBits;
    if ((altar & AltarHighBits) == AltarContracted)
        return low == 1 ? "contratado-1" : (low == 2 ? "contratado-2" : "contratado");
    if (low == 1)
        return "altar-1";
    return low == 2 ? "altar-2" : "";
}

// 0x4373f6..0x437490: the minutes left and the seconds gone, with the frame's GetTickCount in both reads.
Core::Expected<std::int32_t, std::string> StepTheClock(Kernel::CrywolfInterface& ui, std::uint32_t now)
{
    std::int32_t minutes = 0;
    const std::int32_t total = ui.dwords723bdc[3];
    if (total > 0)
    {
        const std::uint32_t elapsed = now - static_cast<std::uint32_t>(ui.dword7239f4);
        // FILD qword with the high part at 0 and FSTP float.
        const auto milliseconds = static_cast<float>(static_cast<double>(elapsed));
        const auto passed = static_cast<std::uint32_t>((std::uint64_t{elapsed} * MinuteMagic) >> MinuteShift);
        minutes = total - static_cast<std::int32_t>(passed);
        const double seconds = static_cast<double>(milliseconds) * SecondPerMs * SecondsPerMinute;
        const std::optional<std::int32_t> second = Math::OriginalFtolLow(seconds);
        if (!second)
            return Core::Unexpected(std::format("0x437453: los segundos {} fuera del perfil de ftol", seconds));
        if (ui.dword723c00 != *second)
        {
            ui.dword723c00 = *second;
            ++ui.dword723bfc;
            if (ui.dword723bfc >= ClockSeconds)
                ui.dword723bfc = 0;
        }
        if (minutes < 0)
            minutes += ClockSeconds;
    }
    if (ui.dword723bf4 != minutes)
    {
        ui.dword723bf4 = minutes;
        ui.dword723bfc = 0;
    }
    return minutes;
}

Result FillTheBoss(Ui::GameHudContext& context, const Kernel::CrywolfInterface& ui, CrywolfView& view)
{
    auto bossFormat = TextOf(context, BossText, "0x437369");
    if (!bossFormat.HasValue())
        return Core::Unexpected(std::move(bossFormat).Error());
    auto boss = Formatted(bossFormat.Value(), {}, "0x437369");
    if (!boss.HasValue())
        return Core::Unexpected(std::move(boss).Error());
    view.bossShown = true;
    view.boss = Measured(context, boss.Value());
    const auto life = static_cast<double>(ui.dword6c73d4);
    view.bossWidth = F32(life * BossBarWidth);
    view.bossDu = F32(life * BossBarUv * UvPerPixel);
    return {};
}

// 0x4370a8..0x43726f: the frame's pieces and the count's line.
Result FillTheFrame(Ui::GameHudContext& context, const Kernel::CrywolfInterface& ui, CrywolfView& view)
{
    view.defense = true;
    view.decorationTop = F32(static_cast<double>(ui.float723a40) + DecorationTop);
    for (std::size_t index = 0; index < view.altars.size(); ++index)
        view.altars[index] = AltarKindOf(ui.altars[index]);
    view.counted = ui.dword723bd8 != 0;
    context.sprites.SetColor(StateColor);
    Kernel::HudState& hud = context.hud;
    hud.dcFont = FontKind::Normal;
    hud.textColors = Render::Text::TextColors{.text = TitleColor};
    auto countFormat = TextOf(context, CountText, "0x4372ba");
    if (!countFormat.HasValue())
        return Core::Unexpected(std::move(countFormat).Error());
    const std::array<Crt::FormatArgument, 1> countArguments{ui.dword723bd8};
    auto count = Formatted(countFormat.Value(), countArguments, "0x4372ba");
    if (!count.HasValue())
        return Core::Unexpected(std::move(count).Error());
    view.count = Measured(context, count.Value());
    return {};
}

// 0x4370a8..0x437564: the defense state.
Result FillTheState(Ui::GameHudContext& context, Kernel::CrywolfInterface& ui, std::uint8_t stage, CrywolfView& view)
{
    if (auto frame = FillTheFrame(context, ui, view); !frame.HasValue())
        return frame;
    if (ui.byte723a3d == 1)
    {
        // FCOMP and C0: under 21 (or a NaN) drops one more.
        if (!(ui.float723a40 >= DecorationDown))
            ui.float723a40 = F32(static_cast<double>(ui.float723a40) + DecorationStep);
        else if (auto boss = FillTheBoss(context, ui, view); !boss.HasValue())
            return boss;
    }
    // FCOMP and C0 or C3: above 0 (and not a NaN) rises one.
    if (ui.byte723a3d == 0 && ui.float723a40 > 0.0f)
        ui.float723a40 = F32(static_cast<double>(ui.float723a40) - DecorationStep);
    ui.byte723bf8 = 1;
    const auto clock = StepTheClock(ui, context.tickCount);
    if (!clock.HasValue())
        return Core::Unexpected(clock.Error());
    view.alarm = ui.byte723a3d != 0;
    context.sprites.SetColor(view.alarm ? AlarmColor : White);
    view.minutes = clock.Value();
    view.seconds = ui.dword723bfc != 0 ? ClockSeconds - ui.dword723bfc : 0;
    const auto light = static_cast<double>(ui.light);
    view.lightWidth = F32(light * LightWidth);
    view.lightDu = F32(light * LightUv * UvPerPixel);
    if (auto tips = FillTheTips(context, ui, stage, view); !tips.HasValue())
        return tips;
    context.sprites.SetBlend(Render::BlendMode::Opaque);
    return {};
}

// The layer's document shows the view, and from then the game reads its zones for that opening of the window.
void Show(EventsState& events, CrywolfLayer layer, const CrywolfViews& views, std::uint32_t openings)
{
    if (events.crywolfPorts == nullptr || !events.crywolfPorts->show || !events.crywolfPorts->show(layer, views))
        return;
    const auto at = static_cast<std::size_t>(layer);
    events.crywolfZones.at(at).Drawn();
    events.crywolfDrawnOpenings.at(at) = openings;
}

const char* BlendNameOf(Render::BlendMode blend)
{
    if (blend == Render::BlendMode::Additive)
        return "additive";
    return blend == Render::BlendMode::Opaque ? "opaque" : "alpha";
}

// 0x43627x..0x43656c: the buttons, which close the window when pushed, and the lines as C strings, the first higher
// when there is a second.
void FillTheContract(Ui::GameHudContext& context, Kernel::CrywolfInterface& ui, const EventsState& events,
                     CrywolfContractView& view)
{
    const bool question = ui.byte723a44 == QuestionWindow;
    view.kind = question ? "pregunta" : "aviso";
    const Render::Color color = context.sprites.CurrentColor();
    view.tint = std::format("{} {} {} {}", color.red, color.green, color.blue, color.alpha);
    view.blend = BlendNameOf(context.sprites.Blend());
    view.font = context.hud.dcFont;
    const std::span<const ContractButton> buttons =
        question ? std::span<const ContractButton>(QuestionButtons) : std::span<const ContractButton>(NoticeButtons);
    for (std::size_t index = 0; index < buttons.size(); ++index)
    {
        const ContractButton& button = buttons[index];
        const Ui::Rect box = DrawnBoxOr(&events, CrywolfLayer::Contract, ui.contractOpenings, button.zone, button.box);
        const bool over = StrictlyInside(box, context.mouse.x, context.mouse.y);
        const bool pushed = over && ui.dwords723bdc[0] == button.pushed;
        view.buttons[index] = pushed ? "apretado" : (over ? "encima" : "normal");
        if (pushed)
        {
            // 0x43630e, 0x4363b7 and 0x4364da: the rest is shown the same.
            ui.byte723a44 = 0;
            ui.dwords723bdc[0] = 0;
        }
    }
    const auto lineOf = [](const std::array<char, 200>& line)
    { return std::string_view(line.data(), std::char_traits<char>::length(line.data())); };
    const std::string_view first = lineOf(ui.contractLines[0]);
    const std::string_view second = lineOf(ui.contractLines[1]);
    view.lineTops = {second.empty() ? ContractSingleLineY : ContractFirstLineY, ContractSecondLineY};
    if (!first.empty())
        view.lines[0] = Measured(context, first);
    if (!second.empty())
        view.lines[1] = Measured(context, second);
}
} // namespace

Ui::Rect DrawnBoxOr(const EventsState* events, CrywolfLayer layer, std::uint32_t openings, std::string_view zone,
                    Ui::Rect original)
{
    const auto at = static_cast<std::size_t>(layer);
    if (events == nullptr || events->crywolfDrawnOpenings.at(at) != openings)
        return original;
    return Ui::ZoneOr(events->crywolfZones.at(at), zone, -1, original);
}

bool OverTheResultsButton(const Kernel::CrywolfInterface& ui, const EventsState& events, std::int32_t x, std::int32_t y)
{
    const Ui::Rect box =
        DrawnBoxOr(&events, CrywolfLayer::Interface, ui.resultsOpenings, ConfirmZone, ResultsButtonBox);
    return StrictlyInside(box, x, y);
}

Result DrawTheCrywolfInterface(Ui::GameHudContext& context, EventsState& events)
{
    Kernel::CrywolfInterface& ui = context.world.Crywolf().ui;
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    CrywolfView view;
    if (ui.byte723bf9 == 1)
    {
        if (auto results = FillTheResults(context, ui, events, view); !results.HasValue())
            return results;
    }
    FillTheNotice(context.sprites, ui, view);
    if (InTheCrywolfDefense(context.world.Crywolf(), context.world.CurrentMap()))
    {
        if (auto state = FillTheState(context, ui, context.world.Crywolf().stage, view); !state.HasValue())
            return state;
    }
    if (view.resultsShown || view.noticeShown || view.defense)
        Show(events, CrywolfLayer::Interface, {.state = &view}, ui.resultsOpenings);
    return {};
}

Core::Expected<void, std::string> DrawTheCrywolfContract(Ui::GameHudContext& context, EventsState& events)
{
    if (!InTheCrywolfDefense(context.world.Crywolf(), context.world.CurrentMap()))
        return {};
    // 0x436264..0x43626e: before looking at the window.
    context.hud.textColors = Render::Text::TextColors{.text = TitleColor};
    Kernel::CrywolfInterface& ui = context.world.Crywolf().ui;
    if (ui.byte723a44 != QuestionWindow && ui.byte723a44 != NoticeWindow)
        return {};
    CrywolfContractView view;
    FillTheContract(context, ui, events, view);
    Show(events, CrywolfLayer::Contract, {.contract = &view}, ui.contractOpenings);
    return {};
}
} // namespace Client::Events::Crywolf

#include "Events/EventNoticeFill.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Crt/OriginalFormat.h"
#include "Crt/SprintfFormat.h"
#include "Events/EventDrawing.h"
#include "Events/EventMapObject.h"
#include "Events/EventNoticeView.h"
#include "Events/EventsState.h"
#include "Events/In/EventPackets.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Math/Ftol.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/DialogZones.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/KitColors.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Events
{
namespace
{
using Render::Text::FontKind;
using Result = Core::Expected<void, std::string>;
using Ui::WindowDrawing::KeepTheMeasure;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// 0x40bafe and 0x40bb08: the countdown's colors (0x6c8e5c and 0x6c8e64).
constexpr Render::PackedColor CountdownTextColor{0xffff8080u};

// 0x40c322..0x40c339 and 0x4050e2..0x4050f9: the points in 0xff0096ff over 0, from y = 345f.
constexpr Render::PackedColor CastlePointsColor = Ui::KitColors::Orange;
constexpr float CastleFirstRow = 345.0f;
constexpr float CastleSecondRow = 357.0f;
constexpr float CastleTimeGap = 10.0f; // 0x6b87a8
// 0x40c33f..0x40c348: Blood Castle with +0x10 at 1, 2 or 5; 0x405100..0x40510a: Chaos Castle from 6 to 8.
constexpr std::uint8_t BloodCastleLastPlay = 2;
constexpr std::uint8_t BloodCastleSoccerPlay = 5;
constexpr std::uint8_t ChaosCastleFirstPlay = 6;
constexpr std::uint8_t ChaosCastleLastPlay = 8;
constexpr std::int32_t NoKillTarget = 0xffff;
// 0x40c381, 0x40c393 and 0x40513e: "Monstruos: ( %d/%d )", the one of 5 and Chaos Castle's.
constexpr std::size_t BloodCastlePointsText = 864;
constexpr std::size_t BloodCastleSoccerPointsText = 866;
constexpr std::size_t ChaosCastlePointsText = 1161;
// 0x40c3ee and 0x405197: "Tiempo restante", by wsprintfA with no arguments.
constexpr std::size_t TimeLeftText = 865;
constexpr std::size_t CastleTextBuffer = 0x100;
// The maps of the two (0x6c9dd0).
using Maps::FirstBloodCastleMap;
using Maps::FirstChaosCastleMap;
using Maps::LastBloodCastleMap;
using Maps::LastChaosCastleMap;
// 0x4051d9..0x405214: the trap area by +0x20, in (40, 46], (30, 36] and (20, 26].
struct TrapArea
{
    std::int32_t above;
    std::int32_t upTo;
    std::uint8_t area;
};
constexpr std::array<TrapArea, 3> TrapAreas{{{0x28, 0x2e, 0}, {0x1e, 0x24, 3}, {0x14, 0x1a, 6}}};

// 0x40bbf0: " %.2d :" with the minutes, " %.2d" with the seconds (if not negative) and, under 15 minutes, ": %.2d"
// with ftol(0x5767b88) % 60; under 5, the text in 0xff2020ff.
constexpr std::int32_t SecondsPerMinute = 60;
constexpr std::string_view MinutesFormat = " %.2d :";   // 0x6c63ac
constexpr std::string_view SecondsFormat = " %.2d";     // 0x6c63a4
constexpr std::string_view HundredthsFormat = ": %.2d"; // 0x6c639c
constexpr std::int32_t RedMinutes = 5;
constexpr std::int32_t HundredthsMinutes = 15;
constexpr Render::PackedColor LastMinutesColor{0xff2020ffu};
// [ebp-0xc]: 12 bytes for the seconds and the hundredths.
constexpr std::size_t TimePartBuffer = 0xc;

// 0x5a7eb9..0x5a7f16: the F3 22 word in minutes and seconds (IDIV by 60), with up to 10 minutes.
constexpr std::int32_t MaxEventTimeMinutes = 10;
// 0x5a7f36..0x5a7f76: the text in 0xff0a0aff, or 0xff0affff with type 3 or under a minute, over 0.
constexpr Render::PackedColor EventTimeColor{0xff0a0affu};
constexpr Render::PackedColor EventTimeLastMinuteColor{0xff0affffu};
constexpr std::uint8_t EventTimeStartKind = 3;
// 0x5a7f52, 0x5a7f8a and 0x5a7f95: 1392 "…%d segundos" with type 3; 1390 "…%d:0%d" under 10 seconds and 1391 "…%d:%d"
// with 10 or more.
constexpr std::size_t EventTimeStartText = 1392;
constexpr std::size_t EventTimeShortText = 1390;
constexpr std::size_t EventTimeText = 1391;
constexpr std::int32_t EventTimeTwoDigits = 10;
// [ebp-0x1c]: 28 bytes, filled first by the strcpy of 0x77f3cbc (.bss, empty).
constexpr std::size_t EventTimeBuffer = 0x1c;

// 0x5a801e..0x5a8300: the outcome's texts and its button, which lights on a half-open box.
constexpr std::size_t OutcomeTitleText = 1393;
constexpr std::size_t OutcomeVersusText = 1394;
constexpr std::size_t OutcomeDrawText = 1395;
constexpr std::size_t OutcomeWonText = 1396;
constexpr std::size_t OutcomeLostText = 1397;
constexpr Render::PackedColor OutcomeTitleColor{0xfffff0c8u};
constexpr Render::PackedColor OutcomeVersusColor{0xff0affffu};
constexpr Render::PackedColor OutcomeFirstColor{0x0a0affffu};
constexpr Render::PackedColor OutcomeSecondColor{0xff0a0affu};
constexpr Ui::Rect OutcomeOkBox{285, 280, 70, 20};

// A centred or loose text of the pass: it keeps the measure as drawing it would, and gives it in UTF-8.
std::string Measured(Ui::GameHudContext& context, std::string_view bytes)
{
    KeepTheMeasure(context, bytes, 0);
    return Core::DecodeWindows1252(bytes);
}

// 0x40baf2..0x40bbd8: 0x620980 and 0x620a00(0), the text in 0xffff8080 on 0x80000000 and 0x554180(10, 0x174).
void ShowTheCountdown(Ui::GameHudContext& context, const EventsState& events, std::string_view text)
{
    context.sprites.SetBlend(Render::BlendMode::Opaque);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    context.hud.textColors =
        Render::Text::TextColors{.text = CountdownTextColor, .background = Ui::KitColors::HalfBlack};
    const CountdownView view{.text = Core::DecodeWindows1252(text)};
    if (events.noticePorts != nullptr && events.noticePorts->show)
        events.noticePorts->show(NoticeLayer::Countdown, {.countdown = &view});
}

// 0x40bbf0(x, y, seconds), in font 0x576355c.
Result FillTheTimeLeft(Ui::GameHudContext& context, std::int32_t seconds, CastlePointsView& view)
{
    constexpr auto Wsprintf = Crt::FormatFunction::Wsprintf;
    const std::int32_t minutes = seconds / SecondsPerMinute;
    const std::array<Crt::FormatArgument, 1> minuteArguments{minutes};
    auto text = FormattedInBuffer(Wsprintf, MinutesFormat, minuteArguments, CastleTextBuffer, "0x40bc27");
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    std::string line = std::move(text).Value();
    // 0x40bc29..0x40bc37: the remainder by subtraction, and without it if negative (JS).
    const std::int32_t rest = seconds - minutes * SecondsPerMinute;
    if (rest >= 0)
    {
        const std::array<Crt::FormatArgument, 1> restArguments{rest};
        auto part = FormattedInBuffer(Wsprintf, SecondsFormat, restArguments, TimePartBuffer, "0x40bc43");
        if (!part.HasValue())
            return Core::Unexpected(std::move(part).Error());
        line += part.Value();
    }
    view.timeKind = "normal";
    if (minutes < RedMinutes)
    {
        context.hud.textColors.text = LastMinutesColor;
        view.timeKind = "poco";
    }
    if (minutes < HundredthsMinutes)
    {
        // 0x40bc90..0x40bca1: _ftol of the world clock and the signed division's remainder.
        const std::optional<std::int32_t> clock = Math::OriginalFtolLow(static_cast<double>(context.worldClock));
        if (!clock)
            return Core::Unexpected(
                std::format("0x40bc96: el reloj del mundo {} fuera del perfil de ftol", context.worldClock));
        const std::array<Crt::FormatArgument, 1> clockArguments{*clock % SecondsPerMinute};
        auto part = FormattedInBuffer(Wsprintf, HundredthsFormat, clockArguments, TimePartBuffer, "0x40bcad");
        if (!part.HasValue())
            return Core::Unexpected(std::move(part).Error());
        line += part.Value();
    }
    if (line.size() >= CastleTextBuffer)
        return Core::Unexpected(std::format("0x40bcde: el tiempo ocupa {} bytes con su '\\0'", line.size() + 1));
    context.hud.dcFont = FontKind::BigBold;
    view.time = Measured(context, line);
    return {};
}

Result FillTheKills(Ui::GameHudContext& context, const EventMapObject& event, CastlePointsView& view)
{
    const bool bloodCastle = event.kind == EventMapKind::BloodCastle;
    const std::size_t format = !bloodCastle                             ? ChaosCastlePointsText
                               : event.field10 == BloodCastleSoccerPlay ? BloodCastleSoccerPointsText
                                                                        : BloodCastlePointsText;
    const std::array<Crt::FormatArgument, 2> arguments{event.field14[3], event.field14[2]};
    auto points = FormattedTextInBuffer(context, Crt::FormatFunction::Wsprintf, format, arguments, CastleTextBuffer,
                                        bloodCastle ? "0x40c399" : "0x405144");
    if (!points.HasValue())
        return Core::Unexpected(std::move(points).Error());
    context.hud.dcFont = FontKind::Bold;
    context.hud.textColors.text = CastlePointsColor;
    view.points = Measured(context, points.Value());
    return {};
}

void SetTheTrapArea(EventsState& events, std::int32_t kills)
{
    for (const TrapArea& trap : TrapAreas)
    {
        if (kills > trap.above && kills <= trap.upTo)
        {
            events.chaosCastleArea = trap.area;
            break;
        }
    }
}

Result FillTheCastlePoints(Ui::GameHudContext& context, const EventMapObject& event, CastlePointsView& view)
{
    float y = CastleFirstRow;
    if (event.field14[2] != NoKillTarget)
    {
        if (auto points = FillTheKills(context, event, view); !points.HasValue())
            return points;
        y = CastleSecondRow;
    }
    context.hud.dcFont = FontKind::Bold;
    auto timeLeft = FormattedTextInBuffer(context, Crt::FormatFunction::Wsprintf, TimeLeftText, {}, CastleTextBuffer,
                                          event.kind == EventMapKind::BloodCastle ? "0x40c3f4" : "0x40519d");
    if (!timeLeft.HasValue())
        return Core::Unexpected(std::move(timeLeft).Error());
    view.title = Measured(context, timeLeft.Value());
    view.titleTop = static_cast<std::int32_t>(y);
    view.timeTop = static_cast<std::int32_t>(y + CastleTimeGap);
    return FillTheTimeLeft(context, event.field14[1], view);
}

// The event object's method +4. Without a play state and time left, only its batch and colors stay set.
Result DrawTheCastleTimeAndPoints(Ui::GameHudContext& context, const EventMapObject& event, EventsState& events)
{
    const bool bloodCastle = event.kind == EventMapKind::BloodCastle;
    if (!bloodCastle && event.kind != EventMapKind::ChaosCastle)
        return {};
    if (event.field10 == 0)
        return {};
    const Maps::MapId map = context.world.CurrentMap();
    if (bloodCastle ? map < FirstBloodCastleMap || map > LastBloodCastleMap
                    : map < FirstChaosCastleMap || map > LastChaosCastleMap)
        return {};
    // 0x40c2fe..0x40c32c: 0x620980, 0x620a00(0), glColor3f(1, 1, 1) and the colors.
    context.sprites.SetBlend(Render::BlendMode::Opaque);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    context.sprites.SetColor(White);
    context.hud.textColors = Render::Text::TextColors{.text = CastlePointsColor};
    const std::uint8_t state = event.field10;
    const bool playing = bloodCastle ? state <= BloodCastleLastPlay || state == BloodCastleSoccerPlay
                                     : state >= ChaosCastleFirstPlay && state <= ChaosCastleLastPlay;
    if (!playing || event.field14[1] <= 0)
        return {};
    CastlePointsView view;
    if (auto filled = FillTheCastlePoints(context, event, view); !filled.HasValue())
        return filled;
    if (events.noticePorts != nullptr && events.noticePorts->show)
        events.noticePorts->show(NoticeLayer::CastlePoints, {.points = &view});
    if (!bloodCastle)
        SetTheTrapArea(events, event.field14[3]);
    return {};
}

Core::Expected<std::string, std::string> EventTimeLine(Ui::GameHudContext& context, const Kernel::GuildBattle& battle)
{
    // 0x5a7f1c..0x5a7fa0: font 0x576355c, the colors and the sprintf.
    Kernel::HudState& hud = context.hud;
    hud.dcFont = FontKind::BigBold;
    hud.textColors = Render::Text::TextColors{.text = EventTimeColor};
    constexpr auto Sprintf = Crt::FormatFunction::Sprintf;
    const std::uint16_t time = battle.timeValue;
    const std::int32_t seconds = time % SecondsPerMinute;
    if (battle.timeKind == EventTimeStartKind)
    {
        hud.textColors.text = EventTimeLastMinuteColor;
        const std::array<Crt::FormatArgument, 1> arguments{seconds};
        return FormattedTextInBuffer(context, Sprintf, EventTimeStartText, arguments, EventTimeBuffer, "0x5a7f62");
    }
    if (time < SecondsPerMinute)
        hud.textColors.text = EventTimeLastMinuteColor;
    const std::array<Crt::FormatArgument, 2> arguments{time / SecondsPerMinute, seconds};
    return FormattedTextInBuffer(context, Sprintf, seconds < EventTimeTwoDigits ? EventTimeShortText : EventTimeText,
                                 arguments, EventTimeBuffer, "0x5a7f9b");
}

Result FillTheEventTime(Ui::GameHudContext& context, EventTimeView& view)
{
    const Kernel::GuildBattle& battle = context.world.GuildBattle();
    if (battle.timeValue == 0 || battle.timeValue / SecondsPerMinute > MaxEventTimeMinutes)
        return {};
    auto text = EventTimeLine(context, battle);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    Kernel::HudState& hud = context.hud;
    view.timeKind = hud.textColors.text == EventTimeLastMinuteColor ? "ultimo" : "normal";
    // 0x5a7fa3: 0x5bb8d0, with its queries; FILD · 0.5f stored as a float.
    const std::int32_t worldWidth = Ui::PanelRegistry(context.world, context.random).WorldWidth();
    view.center = static_cast<std::int32_t>(static_cast<float>(static_cast<double>(worldWidth) * 0.5));
    view.time = Measured(context, text.Value());
    hud.textColors.text = Ui::KitColors::White;
    static_cast<void>(Measured(context, text.Value()));
    // 0x5a7ff4..0x5a8006: the normal font and the white text.
    hud.dcFont = FontKind::Normal;
    hud.textColors.text = Ui::KitColors::White;
    return {};
}

template <std::size_t Size> std::string_view NameOf(const std::array<char, Size>& name)
{
    const auto end = std::ranges::find(name, '\0');
    return {name.data(), static_cast<std::size_t>(end - name.begin())};
}

// One of Text.bmd's lines of the outcome, printed with no arguments, in the DC's font.
Core::Expected<std::string, std::string> OutcomeLine(Ui::GameHudContext& context, std::size_t index)
{
    auto format = Ui::TextOrError(context.texts, index, "0x5a7eb0");
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    return Measured(context, Crt::Sprintf(format.Value()));
}

// The two names, centred by their bytes, and the two scores.
void FillTheSides(Ui::GameHudContext& context, const Kernel::GuildWarOutcomeState& outcome, EventTimeView& view)
{
    context.hud.textColors.text = Ui::KitColors::White;
    const std::string first(NameOf(outcome.firstName));
    // 0x5767904 follows right after the second name: the sprintf reads its bytes if the zero is missing in the ten.
    std::array<char, 13> secondBytes{};
    std::ranges::copy(outcome.secondName, secondBytes.begin());
    secondBytes[10] = static_cast<char>(outcome.secondScore & 0xffu);
    secondBytes[11] = static_cast<char>(outcome.secondScore >> 8);
    const std::string second(NameOf(secondBytes));
    view.nameLefts = {230 - static_cast<std::int32_t>(first.size()) * 5,
                      400 - static_cast<std::int32_t>(second.size()) * 5};
    view.names[0] = Measured(context, first);
    view.names[1] = Measured(context, second);
    view.scores[0] = Measured(context, std::format("({})", outcome.firstScore));
    view.scores[1] = Measured(context, std::format("({})", outcome.secondScore));
}

Result AddTheVerdict(Ui::GameHudContext& context, std::size_t index, VerdictView line, Render::PackedColor color,
                     EventTimeView& view)
{
    context.hud.textColors.text = color;
    auto text = OutcomeLine(context, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    line.text = std::move(text).Value();
    view.verdict.push_back(std::move(line));
    return {};
}

Result FillTheVerdict(Ui::GameHudContext& context, const Kernel::GuildWarOutcomeState& outcome, EventTimeView& view)
{
    if (outcome.firstScore == outcome.secondScore)
    {
        if (auto added = AddTheVerdict(context, OutcomeDrawText, {.text = {}, .left = 285, .kind = "empate"},
                                       OutcomeVersusColor, view);
            !added.HasValue())
            return added;
        context.hud.textColors.text = Ui::KitColors::White;
        return {};
    }
    const bool firstWon = outcome.firstScore > outcome.secondScore;
    if (auto added = AddTheVerdict(context, firstWon ? OutcomeWonText : OutcomeLostText,
                                   {.text = {}, .left = 217, .kind = "primero"}, OutcomeFirstColor, view);
        !added.HasValue())
        return added;
    return AddTheVerdict(context, firstWon ? OutcomeLostText : OutcomeWonText,
                         {.text = {}, .left = 388, .kind = "segundo"}, OutcomeSecondColor, view);
}

Result FillTheOutcomeTexts(Ui::GameHudContext& context, const Kernel::GuildWarOutcomeState& outcome,
                           EventTimeView& view)
{
    context.hud.dcFont = FontKind::BigBold;
    context.hud.textColors.text = OutcomeTitleColor;
    auto title = OutcomeLine(context, OutcomeTitleText);
    if (!title.HasValue())
        return Core::Unexpected(std::move(title).Error());
    view.title = std::move(title).Value();
    context.hud.textColors.text = OutcomeVersusColor;
    auto versus = OutcomeLine(context, OutcomeVersusText);
    if (!versus.HasValue())
        return Core::Unexpected(std::move(versus).Error());
    view.versus = std::move(versus).Value();
    FillTheSides(context, outcome, view);
    return FillTheVerdict(context, outcome, view);
}

// The F3 24 frame, texts and button. 0x5a801e: the strcmp compares only one byte with the empty string, without
// checking present.
Result FillTheOutcome(Ui::GameHudContext& context, const EventsState& events, EventTimeView& view)
{
    const Kernel::GuildWarOutcomeState& outcome = context.world.GuildBattle().guildWarOutcome;
    if (outcome.firstName[0] == '\0')
        return {};
    view.outcomeShown = true;
    view.background = context.hud.textColors.background;
    if (auto filled = FillTheOutcomeTexts(context, outcome, view); !filled.HasValue())
        return filled;
    context.hud.dcFont = FontKind::Normal;
    const Ui::Rect lit =
        Ui::ZoneOfTheOpeningOr(&events.noticeZones, context.world.Dialogs().openings, "aceptar", -1, OutcomeOkBox);
    view.okLit = context.mouse.x >= lit.x && context.mouse.x < lit.x + lit.width && context.mouse.y >= lit.y &&
                 context.mouse.y < lit.y + lit.height;
    return {};
}

std::string BlendName(Render::BlendMode blend)
{
    if (blend == Render::BlendMode::Additive)
        return "additive";
    return blend == Render::BlendMode::Alpha ? "alpha" : "opaque";
}
} // namespace

Result DrawTheEventObject(Ui::GameHudContext& context, EventsState& events)
{
    if (!events.eventObject)
        return {};
    EventMapObject& event = *events.eventObject;
    // 0x40bab0: the 30-second countdown with +8 from 1 to 14 (GetTickCount against +0xc and the entry's texts).
    auto countdown = In::EventCountdownText(event, context.tickCount, context.texts);
    if (!countdown.HasValue())
        return Core::Unexpected(std::move(countdown).Error());
    if (countdown.Value())
        ShowTheCountdown(context, events, *countdown.Value());
    // Method +4: Blood Castle's (0x40c2d0), Chaos Castle's (0x405090) and Devil Square's (0x40bdb0), a ret. The 9B
    // writes the fields (CL9 milestone 11).
    return DrawTheCastleTimeAndPoints(context, event, events);
}

Result DrawTheEventTimeAndOutcome(Ui::GameHudContext& context, EventsState& events)
{
    EventTimeView view;
    const Render::Color color = context.sprites.CurrentColor();
    view.blend = BlendName(context.sprites.Blend());
    view.tint = std::format("{} {} {} {}", color.red, color.green, color.blue, color.alpha);
    if (auto time = FillTheEventTime(context, view); !time.HasValue())
        return time;
    if (auto outcome = FillTheOutcome(context, events, view); !outcome.HasValue())
        return outcome;
    if (view.time.empty() && !view.outcomeShown)
        return {};
    if (events.noticePorts != nullptr && events.noticePorts->show)
        events.noticePorts->show(NoticeLayer::EventTime, {.time = &view});
    // The outcome's texts and button go out added, and leave the batch white and without blend.
    if (view.outcomeShown)
    {
        context.sprites.SetColor(White);
        context.sprites.SetBlend(Render::BlendMode::Opaque);
    }
    return {};
}
} // namespace Client::Events

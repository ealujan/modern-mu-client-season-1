#include "Ui/SlideBanner.h"
#include "Ui/SlidesView.h"

#include "Core/Expected.h"
#include "Core/Letters.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/StepTime.h"
#include "Tables/SlideTable.h"
#include "Tables/TextTable.h"
#include "Math/X87.h"
#include "Render/PackedColor.h"
#include "Render/CanvasTransform.h"
#include "Render/ReferenceScreen.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/ChatLogWindow.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Ui
{
namespace
{
using Render::Text::FontKind;

// 0x46b01d..0x46b04b: the two queues at (0, 0x1ad), with 0x46a460's second 10.
constexpr std::int32_t SlideTop = 0x1ad;
constexpr std::uint32_t FirstSecond = 10;
// 0x46b73e and 0x46b746: up to 30 repeats and the kinds 0 to 5.
constexpr std::int32_t MaxRepeats = 0x1e;
constexpr std::int32_t LastKind = 5;
constexpr std::int32_t FirstBoldKind = 3;
// 0x46ac98: the kind that goes in with key 0.
constexpr std::int32_t AtOnceKind = 1;
// 0x46ae07: the kind that expires, and after how many seconds.
constexpr std::int32_t ExpiringKind = -1;
constexpr std::uint32_t ExpirySeconds = 0x3c;
// 0x46ada0: one timeGetTime second.
constexpr std::uint32_t Second = 1000;
// 0x46a9c0: the buffer cap, 1024 (0x6b89b8); the reference width is 0x6b8cb0.
constexpr double BufferLetters = 1024.0;
// 0x46ab30 with 4: the front chunk.
constexpr std::size_t ChunkLetters = 4;
// 0x46abc0: the speed of an entry without one (0x40200000).
constexpr float DefaultSpeed = 2.5f;
// 0x46a540: the opacity rises and falls by 30 up to 205; the strips subtract 25 up to 180 (0xb4), and the text adds
// 50.
constexpr float AlphaStep = 30.0f;
constexpr float MaxAlpha = 205.0f;
constexpr std::int32_t PlainBandAlpha = 0xb4;
constexpr std::int32_t BandFade = 0x19;
constexpr std::int32_t TextLift = 0x32;
// 0x6b88f8: 1/255 as float (0x3b808081).
constexpr float InverseByte = 1.0f / 255.0f;
// 0x46a7e3..0x46a7ee: the blink, half of every 10.
constexpr std::int32_t BlinkCycle = 10;
constexpr std::int32_t BlinkDim = 5;
// 0x46a910: the mouse rectangle (0x459f00 with mode 1), 3 above and 6 more than the letter.
constexpr std::int32_t HoverMode = 1;
constexpr std::int32_t HoverAbove = 3;
constexpr std::int32_t HoverExtra = 6;

using Math::F32;

// 0x46a510.
bool IsIdle(const SlideQueue& queue)
{
    return queue.text.empty() || queue.text.size() < queue.chunkBytes;
}

// 0x46a460(fuente, parpadeo).
void ResetTheQueue(SlideQueue& queue, FontKind font, std::uint32_t now)
{
    queue.font = font;
    queue.seconds = FirstSecond;
    queue.blink = 0;
    queue.lastTick = now;
    queue.text.clear();
    queue.scroll = 0.0f;
    queue.push = 1.0f;
    queue.velocity = 0.0f;
    queue.chunkBytes = 0;
    queue.chunkWidth = 0;
    queue.lineHeight = 0;
    queue.alpha = 0.0f;
    queue.notice.clear();
    queue.ran = 0.0f;
    queue.journey = 0.0f;
    queue.measuredOn = {};
}

// 0x46abf0(repeats, gap, text, kind, speed, color), with the scene and the text already checked.
void Enqueue(SlideQueue& queue, std::int32_t repeats, std::uint16_t gap, std::string_view text, std::int32_t kind,
             float speed, Render::PackedColor color)
{
    std::uint32_t offset = 0;
    for (std::int32_t i = 0; i < repeats; ++i)
    {
        SlideEntry entry{.kind = kind, .text = std::string(text), .color = color, .speed = speed};
        // 0x46ac98: kind 1 goes in with key 0 (0x476040); the others, with the second plus the gap. The multimap (+0x8c
        // at 1) inserts after those with the same key, like std::multimap.
        const std::uint32_t key = kind == AtOnceKind ? 0U : queue.seconds + offset;
        queue.entries.emplace(key, std::move(entry));
        offset += gap;
    }
}

// 0x46ab30(text, 4): the front chunk's bytes go in +0x8c0, except with the empty text, which does not touch it and
// measures 0.
std::int32_t MeasureTheChunk(SlideQueue& queue, const Render::Text::ITextMeasure& measure)
{
    if (queue.text.empty())
        return 0;
    const std::string_view chunk = Core::FirstLetters(queue.text, ChunkLetters);
    queue.chunkBytes = static_cast<std::uint32_t>(chunk.size());
    return measure.Measure(queue.font, chunk).width;
}

// 0x46a9c0(text, color): a screen width of spaces and the text, behind what is scrolling. Without room in the 0x400
// letters, false.
Core::Expected<bool, std::string> Append(SlideQueue& queue, const SlideEntry& entry, const SlideStepContext& context)
{
    if (entry.text.empty())
        return true;
    queue.color = entry.color;
    context.dcFont = queue.font;
    if (context.measure == nullptr)
        return Core::Unexpected(std::string("0x46a9c0: no hay con qué medir el espacio del cartel"));
    // 0x46aa2e..0x46aa52: 640 / cx · rx on the x87, up to 1024. A space of width 0 gives infinity, which also stops at
    // 1024.
    const std::int32_t space = context.measure->Measure(queue.font, " ").width;
    double spaces = BufferLetters;
    if (space != 0)
        spaces = static_cast<double>(Render::ReferenceWidth) / static_cast<double>(space) *
                 static_cast<double>(Render::RatioX(context.screen));
    spaces = std::min(spaces, BufferLetters);
    const std::size_t letters = Core::LettersIn(queue.text) + Core::LettersIn(entry.text);
    if (static_cast<double>(letters) + spaces > BufferLetters)
        return false;
    queue.text.append(static_cast<std::size_t>(spaces), ' ');
    queue.text += entry.text;
    queue.notice = entry.text;
    // The last chunk's scroll past its width stays for this text.
    queue.ran = -queue.scroll;
    queue.journey = 0.0f;
    return true;
}

// 0x46abc0: rx times the speed, or times 2.5 if it is not positive.
void SetTheSpeed(SlideQueue& queue, float speed, Core::PixelSize screen)
{
    if (speed <= 0.0f)
        speed = DefaultSpeed;
    queue.maxSpeed = F32(static_cast<double>(Render::RatioX(screen)) * static_cast<double>(speed));
}

// 0x46add0.
Core::Expected<void, std::string> StepTheQueue(SlideQueue& queue, const SlideStepContext& context)
{
    if (!IsIdle(queue))
        return {};
    // 0x46ada0: unsigned sum.
    if (static_cast<std::uint32_t>(queue.lastTick + Second) < context.now)
    {
        queue.lastTick = context.now;
        ++queue.seconds;
    }
    if (queue.entries.empty())
        return {};
    const auto head = queue.entries.begin();
    if (head->first > queue.seconds)
        return {};
    const SlideEntry& entry = head->second;
    if (entry.kind != ExpiringKind || queue.seconds <= static_cast<std::uint32_t>(head->first + ExpirySeconds))
    {
        auto appended = Append(queue, entry, context);
        if (!appended.HasValue())
            return Core::Unexpected(std::move(appended).Error());
        if (!appended.Value())
            return {};
    }
    SetTheSpeed(queue, entry.speed, context.screen);
    queue.entries.erase(head);
    return {};
}

// 0x46a850: with the scroll past the front chunk, it drops it and adds its width.
Core::Expected<void, std::string> DropTheChunk(SlideQueue& queue, const Render::Text::ITextMeasure& measure)
{
    if (queue.chunkWidth == 0)
        queue.chunkWidth = MeasureTheChunk(queue, measure);
    if (!(static_cast<double>(queue.scroll) < -static_cast<double>(queue.chunkWidth)))
        return {};
    // 0x46a8c9: strncpy with strlen − [+0x8c0], unsigned. With fewer bytes than the chunk, the length wraps and the
    // original writes zeros outside the buffer (Q-C518).
    if (queue.text.size() < queue.chunkBytes)
        return Core::Unexpected(std::string("0x46a850: el cartel tendría que sacar más bytes de los que le quedan "
                                            "(strncpy con un largo negativo, Q-C518)"));
    queue.text.erase(0, queue.chunkBytes);
    queue.scroll = F32(static_cast<double>(queue.chunkWidth) + static_cast<double>(queue.scroll));
    queue.chunkWidth = MeasureTheChunk(queue, measure);
    return {};
}

// 0x46a5c3..0x46a6b4: the band W units wide, the screen's width in pixels as if it were 640 × 480. On a canvas narrower
// than the screen (ADR 0031), the canvas's 640 units: the band ends at the bar's edges.
float BandWidth(const Render::CanvasTransform& canvas)
{
    if (canvas.area != canvas.screen)
        return static_cast<float>(Render::ReferenceWidth);
    return static_cast<float>(canvas.area.width);
}

// 0x46a910: with the mouse over the strip it slows by 1 per draw, otherwise it speeds up to the maximum. The
// comparisons use the sum on the x87; the speed is stored as float.
void Scroll(SlideQueue& queue, const SlideDrawContext& context, const Kernel::StepTime& time)
{
    const bool hovered =
        Ui::MouseInRect(context.mouseX, context.mouseY, 0, queue.y - HoverAbove,
                        static_cast<std::int32_t>(BandWidth(context.canvas)), queue.lineHeight + HoverExtra, HoverMode);
    queue.push = hovered ? -1.0f : 1.0f;
    const double sum =
        static_cast<double>(queue.velocity) + static_cast<double>(time.FrameRate(queue.push)); // 0x46a957
    if (sum >= static_cast<double>(queue.maxSpeed))
        queue.velocity = queue.maxSpeed;
    else
    {
        queue.velocity = F32(sum);
        if (sum < 0.0)
            queue.velocity = 0.0f;
    }
    const float step = time.FrameRate(queue.velocity); // 0x46a984
    queue.scroll = F32(static_cast<double>(queue.scroll) - static_cast<double>(step));
    queue.ran += step;
}

// The original's whole opacity.
std::int32_t Opacity(const SlideQueue& queue)
{
    return static_cast<std::int32_t>(queue.alpha);
}

// The opacity of the thin strips and the text: up to 180 it subtracts 25, without going below 0.
std::int32_t Faded(std::int32_t alpha)
{
    return alpha <= PlainBandAlpha ? std::max(alpha - BandFade, 0) : alpha;
}

// Returns whether the queue is going out.
bool FadeTheQueue(SlideQueue& queue, bool forced, const Kernel::StepTime& time)
{
    if (IsIdle(queue) || forced)
    {
        if (queue.alpha > 0.0f)
            queue.alpha -= time.FrameRate(AlphaStep); // 0x46a5a0
        if (queue.alpha < 0.0f)
            queue.alpha = 0.0f;
        return true;
    }
    if (queue.alpha < MaxAlpha)
        queue.alpha += time.FrameRate(AlphaStep); // 0x46a6ed
    if (queue.alpha > MaxAlpha)
        queue.alpha = MaxAlpha;
    return false;
}

// 0x46a5c3..0x46a6b4: the two 1-pixel lines and the band, BandWidth wide.
SlideQueueView StripsOf(const SlideQueue& queue, const Render::CanvasTransform& canvas)
{
    const float width = BandWidth(canvas);
    const std::int32_t line = Faded(Opacity(queue));
    SlideQueueView shown;
    shown.opacity = Opacity(queue);
    shown.above = {.top = static_cast<float>(queue.y - 3), .width = width, .height = 1.0f, .alpha = line};
    shown.below = {
        .top = static_cast<float>(queue.lineHeight + 2 + queue.y), .width = width, .height = 1.0f, .alpha = line};
    shown.band = {.top = static_cast<float>(queue.y - 2),
                  .width = width,
                  .height = static_cast<float>(queue.lineHeight + 4),
                  .alpha = std::max(Opacity(queue) - BandFade, 0)};
    shown.bold = queue.font == FontKind::Bold;
    return shown;
}

// 0x46a7e3: the draws of the blink that dim the text.
bool BlinksDim(const SlideBanner& banner, const SlideQueue& queue)
{
    return queue.blink == 1 && banner.drawn % BlinkCycle < BlinkDim;
}

Render::PackedColor WithAlpha(Render::PackedColor color, std::uint32_t alpha)
{
    return Render::PackedColor{(Render::BitsOf(color) & 0xffffffU) + (alpha << 24U)};
}

// 0x46a775..0x46a80a: the color's alpha times the opacity (plus 50) over 255, on the x87, and the _ftol byte.
Render::Text::TextColors TheTextColors(const SlideBanner& banner, const SlideQueue& queue)
{
    const std::uint32_t colorAlpha = Render::AlphaOf(queue.color);
    const double lifted = static_cast<double>(Faded(Opacity(queue)) + TextLift) * static_cast<double>(colorAlpha);
    auto textAlpha = static_cast<std::uint32_t>(
        static_cast<std::uint8_t>(static_cast<std::int32_t>(lifted * static_cast<double>(InverseByte)) & 0xff));
    if (BlinksDim(banner, queue))
        textAlpha >>= 1U;
    return Render::Text::TextColors{.text = WithAlpha(queue.color, textAlpha)};
}

// MuRet's: the queue's color for a skin's own letters, with the blink and without the opacity.
Render::PackedColor TheNoticeColor(const SlideBanner& banner, const SlideQueue& queue)
{
    const std::uint32_t alpha = Render::AlphaOf(queue.color);
    return WithAlpha(queue.color, BlinksDim(banner, queue) ? alpha >> 1U : alpha);
}

// MuRet's: the notice's way on `screen`. When the screen changes in the middle, the letters do too: what is left is
// measured again, with the front chunk at the width it will be dropped by, and what the notice ran keeps its share, so
// it goes on from where it was and is out with the game's text.
void MeasureTheJourney(SlideQueue& queue, const Render::Text::ITextMeasure& measure, Core::PixelSize screen)
{
    if (queue.journey > 0.0f && queue.measuredOn == screen)
        return;
    queue.measuredOn = screen;
    if (queue.journey <= 0.0f)
    {
        queue.journey = static_cast<float>(measure.Measure(queue.font, queue.text).width);
        return;
    }
    const std::string_view behind =
        std::string_view(queue.text).substr(std::min<std::size_t>(queue.chunkBytes, queue.text.size()));
    const float left = static_cast<float>(queue.chunkWidth + measure.Measure(queue.font, behind).width) + queue.scroll;
    const float share = queue.ran / queue.journey;
    if (left <= 0.0f || share >= 1.0f)
        return;
    queue.journey = left / (1.0f - share);
    queue.ran = share * queue.journey;
}

// MuRet's: the share of its way that the notice ran, in hundredths.
float RunOf(const SlideQueue& queue)
{
    constexpr float Whole = 100.0f;
    return queue.journey > 0.0f ? std::min(Whole * queue.ran / queue.journey, Whole) : 0.0f;
}

// 0x46a540(forced): `forced` fades the queue out even if it has text (the normal one, while the thick one scrolls),
// and it keeps drawing and scrolling its text while it fades.
Core::Expected<void, std::string> FillTheQueue(SlideBanner& banner, SlideQueue& queue, bool forced,
                                               const SlideDrawContext& context, SlidesView& view)
{
    if (!context.slidesOn)
        return {};
    const Kernel::StepTime& time = context.time != nullptr ? *context.time : Kernel::OriginalStepTime();
    const bool goingOut = FadeTheQueue(queue, forced, time);
    if (queue.alpha <= 0.0f)
        return {};
    const Core::PixelSize screen = context.canvas.area;
    SlideQueueView& shown = view.queues.emplace_back(StripsOf(queue, context.canvas));
    shown.noticeColor = Render::BitsOf(TheNoticeColor(banner, queue));
    if (goingOut && !forced)
        return {};
    context.dcFont = queue.font;
    MeasureTheJourney(queue, context.measure, screen);
    if (auto dropped = DropTheChunk(queue, context.measure); !dropped.HasValue())
        return dropped;
    if (queue.lineHeight == 0)
    {
        // 0x46a74d: the height of "Z" over ry, truncated, and the y rises by that (0x45a9d0).
        queue.lineHeight = Render::Text::DesignY(context.measure.Measure(queue.font, "Z").height, screen);
        queue.y -= queue.lineHeight;
    }
    context.textColors = TheTextColors(banner, queue);
    // 0x46a816..0x46a82b: 0x5542f0(_ftol(x + scroll), y, text, 0, 6, 0).
    shown.textShown = true;
    shown.text = queue.text;
    shown.clipLeft = static_cast<std::int32_t>(static_cast<double>(queue.x) + static_cast<double>(queue.scroll));
    shown.top = queue.y;
    shown.textColor = Render::BitsOf(context.textColors.text);
    shown.notice = queue.notice;
    shown.run = RunOf(queue);
    Scroll(queue, context, time);
    ++banner.drawn;
    return {};
}
} // namespace

void LoadTheSlides(SlideBanner& banner, const Tables::SlideTable& table)
{
    // 0x46b3c4..0x46b3dc: with some text, 0x46b5b0 empties the lists first; the caps and the counts are overwritten
    // anyway.
    banner.periodSeconds = table.periodSeconds;
    banner.speed = table.speed;
    for (std::size_t group = 0; group < SlideGroups; ++group)
    {
        banner.maxLevels[group] = table.groups[group].maxLevel;
        banner.counts[group] = table.groups[group].count;
        banner.texts[group] = table.groups[group].texts;
    }
}

void ResetTheSlideQueues(SlideBanner& banner, std::uint32_t now)
{
    ResetTheQueue(banner.normal, FontKind::Normal, now);
    ResetTheQueue(banner.bold, FontKind::Bold, now);
    banner.normal.x = 0;
    banner.normal.y = SlideTop;
    banner.bold.x = 0;
    banner.bold.y = SlideTop;
}

std::optional<std::string> PickASlide(SlideBanner& banner, std::uint16_t level, Crt::CrtRandom& random)
{
    // 0x46b689..0x46b69d: CMP with JLE, signed.
    std::size_t group = 0;
    while (static_cast<std::int32_t>(level) > banner.maxLevels[group])
    {
        if (++group == SlideGroups)
            return std::nullopt;
    }
    const std::int32_t count = banner.counts[group];
    if (count == 0)
        return std::nullopt;
    // 0x46b6c7..0x46b6de: IDIV and the unsigned comparison with the list. rand() is not negative: neither is the
    // remainder.
    const std::int32_t at = random.Next() % count;
    const std::vector<std::string>& texts = banner.texts[group];
    if (static_cast<std::uint32_t>(at) >= texts.size())
        return std::nullopt;
    std::string text =
        Tables::WordsIn(banner.words, std::format("slide:{}:{}", group, at), texts[static_cast<std::size_t>(at)]);
    // MuRet's: a blank translation takes a banner out.
    if (text.find_first_not_of(' ') == std::string::npos)
        return std::nullopt;
    return text;
}

void QueueTheSlide(SlideBanner& banner, std::int32_t repeats, std::uint16_t gap, std::string_view text,
                   std::int32_t kind, float speed, Render::PackedColor color)
{
    // 0x46b72f..0x46b749: the text, the signed repeats and the unsigned kind.
    if (text.empty() || repeats > MaxRepeats || kind < 0 || kind > LastKind)
        return;
    if (kind < FirstBoldKind)
        Enqueue(banner.normal, repeats, gap, text, kind - 1, speed, color);
    else
        Enqueue(banner.bold, repeats, gap, text, kind - (FirstBoldKind + 1), speed, color);
}

Core::Expected<void, std::string> StepTheSlides(SlideBanner& banner, const SlideStepContext& context)
{
    if (auto bold = StepTheQueue(banner.bold, context); !bold.HasValue())
        return bold;
    return StepTheQueue(banner.normal, context);
}

bool SlideQueueIsIdle(const SlideQueue& queue)
{
    return IsIdle(queue);
}

Core::Expected<void, std::string> FillTheSlides(SlideBanner& banner, const SlideDrawContext& context, SlidesView& view)
{
    if (!IsIdle(banner.bold))
    {
        if (auto normal = FillTheQueue(banner, banner.normal, true, context, view); !normal.HasValue())
            return normal;
    }
    else if (banner.bold.alpha <= 0.0f)
    {
        if (auto normal = FillTheQueue(banner, banner.normal, false, context, view); !normal.HasValue())
            return normal;
    }
    if (banner.normal.alpha > 0.0f)
        return {};
    return FillTheQueue(banner, banner.bold, false, context, view);
}
} // namespace Client::Ui

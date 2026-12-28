#include "Gui/HeroNoticeWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Hud/HeroNoticesView.h"
#include "Math/X87.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/SpriteVertex.h"
#include "Ui/HudPrimitives.h"
#include "Ui/SlidesView.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
using Hud::HeroNoticeLayer;

constexpr std::string_view IconZone = "icon";
// The gauges of the helper, the summon and the macro, 50 x 2.
constexpr float GaugeWidth = 50.0f;
constexpr float GaugeHeight = 2.0f;
// 0x5a7452: the macro's bar.
constexpr float MacroBarTop = 404.0f;

std::string ColorText(const Render::Color& color)
{
    return std::format("{} {} {} {}", color.red, color.green, color.blue, color.alpha);
}

std::string DwordText(std::uint32_t color)
{
    return std::format("{:08x}", color);
}

// A color as RmlUi writes it back, without the alpha of an opaque one: a style bound to it is then set again only when
// the color changes.
std::string RcssText(Render::PackedColor color)
{
    constexpr std::uint8_t Opaque = 0xff;
    const std::string solid =
        std::format("#{:02x}{:02x}{:02x}", Render::RedOf(color), Render::GreenOf(color), Render::BlueOf(color));
    const std::uint8_t alpha = Render::AlphaOf(color);
    return alpha == Opaque ? solid : solid + std::format("{:02x}", alpha);
}

struct EachIconField
{
    template <typename Icon, typename Visit>
    void operator()(Icon& shown, const NoticeIconFields& view, Visit& visit) const
    {
        visit("slot", shown.slot, view.slot);
        visit("left", shown.left, view.left);
        visit("atlas", shown.atlas, view.atlas);
        visit("cell", shown.cell, view.cell);
    }
};

struct EachAmmoField
{
    template <typename Ammo, typename Visit>
    void operator()(Ammo& shown, const NoticeAmmoFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("text", shown.text, view.text);
    }
};

struct EachRowField
{
    template <typename Row, typename Visit> void operator()(Row& shown, const NoticeRowFields& view, Visit& visit) const
    {
        visit("top", shown.top, view.top);
        visit("text", shown.text, view.text);
        visit("kind", shown.kind, view.kind);
    }
};

struct EachQueueField
{
    template <typename Queue, typename Visit>
    void operator()(Queue& shown, const SlideQueueFields& view, Visit& visit) const
    {
        visit("aboveTop", shown.above.top, view.above.top);
        visit("aboveWidth", shown.above.width, view.above.width);
        visit("aboveHeight", shown.above.height, view.above.height);
        visit("aboveColor", shown.above.color, view.above.color);
        visit("belowTop", shown.below.top, view.below.top);
        visit("belowWidth", shown.below.width, view.below.width);
        visit("belowHeight", shown.below.height, view.below.height);
        visit("belowColor", shown.below.color, view.below.color);
        visit("bandTop", shown.band.top, view.band.top);
        visit("bandWidth", shown.band.width, view.band.width);
        visit("bandHeight", shown.band.height, view.band.height);
        visit("bandColor", shown.band.color, view.band.color);
        visit("textShown", shown.textShown, view.textShown);
        visit("text", shown.text, view.text);
        visit("left", shown.left, view.left);
        visit("clipLeft", shown.clipLeft, view.clipLeft);
        visit("top", shown.top, view.top);
        visit("font", shown.font, view.font);
        visit("color", shown.color, view.color);
        visit("opacity", shown.opacity, view.opacity);
        visit("notice", shown.notice, view.notice);
        visit("run", shown.run, view.run);
        visit("noticeColor", shown.noticeColor, view.noticeColor);
    }
};

using IconRecords = FieldList<NoticeIconFields, EachIconField>;
using AmmoRecords = FieldList<NoticeAmmoFields, EachAmmoField>;
using RowRecords = FieldList<NoticeRowFields, EachRowField>;
using QueueRecords = FieldList<SlideQueueFields, EachQueueField>;

// The records the documents read, one list for each of the three.
struct Records
{
    const IconRecords& icons;
    const AmmoRecords& ammo;
    const RowRecords& durability;
};

struct GaugeNames
{
    std::string_view shown;
    std::string_view end;
    std::string_view top;
    std::string_view text;
    std::string_view left;
    std::string_view gaugeTop;
    std::string_view fill;
};

constexpr GaugeNames HelperNames{.shown = "helperShown",
                                 .end = "helperEnd",
                                 .top = "helperTop",
                                 .text = "helperText",
                                 .left = "helperGaugeLeft",
                                 .gaugeTop = "helperGaugeTop",
                                 .fill = "helperFill"};
constexpr GaugeNames SummonNames{.shown = "summonShown",
                                 .end = "summonEnd",
                                 .top = "summonTop",
                                 .text = "summonText",
                                 .left = "summonGaugeLeft",
                                 .gaugeTop = "summonGaugeTop",
                                 .fill = "summonFill"};

template <typename Visit>
void EachGaugeField(const GaugeNames& names, NoticeGaugeFields& shown, const NoticeGaugeFields& view, Visit& visit)
{
    visit(names.shown, shown.shown, view.shown);
    visit(names.end, shown.end, view.end);
    visit(names.top, shown.top, view.top);
    visit(names.text, shown.text, view.text);
    visit(names.left, shown.left, view.left);
    visit(names.gaugeTop, shown.gaugeTop, view.gaugeTop);
    visit(names.fill, shown.fill, view.fill);
}

// 7 to 9.
template <typename Visit>
void EachWarningsField(HeroNoticesFields& shown, const HeroNoticesFields& view, const Records& records, Visit& visit)
{
    visit("textColor", shown.textColor, view.textColor);
    visit("textBackground", shown.textBackground, view.textBackground);
    visit("ammo", records.ammo, view.ammo);
    EachGaugeField(HelperNames, shown.helper, view.helper, visit);
    EachGaugeField(SummonNames, shown.summon, view.summon, visit);
    visit("summonInk", shown.summonInk, view.summonInk);
    visit("durabilityShown", shown.durabilityShown, view.durabilityShown);
    visit("durabilityLeft", shown.durabilityLeft, view.durabilityLeft);
    visit("durability", records.durability, view.durability);
}

// 10.
template <typename Visit> void EachMacroField(HeroNoticesFields& shown, const HeroNoticesFields& view, Visit& visit)
{
    visit("macroShown", shown.macroShown, view.macroShown);
    visit("macroTextLeft", shown.macroTextLeft, view.macroTextLeft);
    visit("macroGaugeLeft", shown.macroLeft, view.macroLeft);
    visit("macroGaugeTop", shown.macroTop, view.macroTop);
    visit("macroFill", shown.macroFill, view.macroFill);
    visit("macroInk", shown.macroInk, view.macroInk);
    visit("macroTextColor", shown.macroTextColor, view.macroTextColor);
    visit("macroTextBackground", shown.macroTextBackground, view.macroTextBackground);
}

template <typename Visit>
void EachField(HeroNoticeLayer layer, HeroNoticesFields& shown, const HeroNoticesFields& view, const Records& records,
               Visit& visit)
{
    switch (layer)
    {
    case HeroNoticeLayer::Icons:
        visit("ink", shown.ink, view.ink);
        visit("icons", records.icons, view.icons);
        break;
    case HeroNoticeLayer::Warnings:
        visit("ink", shown.ink, view.ink);
        EachWarningsField(shown, view, records, visit);
        break;
    case HeroNoticeLayer::Macro:
        EachMacroField(shown, view, visit);
        break;
    }
}

NoticeGaugeFields GaugeOf(const Hud::PetGaugeView& pet)
{
    if (!pet.shown)
        return {};
    const Ui::GaugeCorner kept = Ui::KeptOnScreen(pet.gaugeLeft, pet.gaugeTop, GaugeWidth, GaugeHeight);
    return {.shown = true,
            .end = pet.end,
            .top = pet.top,
            .text = pet.text,
            .left = kept.x,
            .gaugeTop = kept.y,
            .fill = pet.fill};
}

void TakeTheWarnings(const Hud::HeroNoticesView& view, const Render::Color& ink, HeroNoticesFields& fields)
{
    fields.ink = ColorText(ink);
    fields.textColor = DwordText(view.colours.text);
    fields.textBackground = DwordText(view.colours.background);
    fields.ammo.clear();
    for (const Hud::AmmoView& ammo : view.ammo)
        fields.ammo.push_back({.left = ammo.left, .top = ammo.top, .text = ammo.text});
    fields.helper = GaugeOf(view.helper);
    fields.summon = GaugeOf(view.summon);
    // The helper's gauge leaves its fill's colour, in which the summon's name is then drawn.
    fields.summonInk = view.helper.shown ? ColorText(Ui::GaugeFillColor(false)) : fields.ink;
    fields.durabilityShown = view.durability.shown;
    fields.durabilityLeft = view.durability.left;
    fields.durability.clear();
    for (const Hud::DurabilityRowView& row : view.durability.rows)
        fields.durability.push_back({.top = row.top, .text = row.text, .kind = row.kind});
}

void TakeTheMacro(const Hud::MacroView& macro, const Render::Color& ink, HeroNoticesFields& fields)
{
    const Ui::GaugeCorner kept = Ui::KeptOnScreen(macro.left, MacroBarTop, GaugeWidth, GaugeHeight);
    fields.macroShown = macro.shown;
    fields.macroTextLeft = Math::Truncate(macro.left);
    fields.macroLeft = kept.x;
    fields.macroTop = kept.y;
    fields.macroFill = macro.fill;
    fields.macroInk = ColorText(ink);
    fields.macroTextColor = DwordText(macro.colours.text);
    fields.macroTextBackground = DwordText(macro.colours.background);
}

// `shown` with the layer's fields taken from `view`.
HeroNoticesFields FieldsOfTheLayer(HeroNoticeLayer layer, const Hud::HeroNoticesView& view, const Render::Color& ink,
                                   HeroNoticesFields shown)
{
    switch (layer)
    {
    case HeroNoticeLayer::Icons:
        shown.ink = ColorText(ink);
        shown.icons.clear();
        for (const Hud::StatusIconView& icon : view.icons)
        {
            shown.icons.push_back({.slot = static_cast<int>(shown.icons.size()),
                                   .left = icon.left,
                                   .atlas = icon.atlas,
                                   .cell = icon.cell});
        }
        break;
    case HeroNoticeLayer::Warnings:
        TakeTheWarnings(view, ink, shown);
        break;
    case HeroNoticeLayer::Macro:
        TakeTheMacro(view.macro, ink, shown);
        break;
    }
    return shown;
}

SlideStripFields StripOf(const Ui::SlideStripView& strip)
{
    return {.top = strip.top,
            .width = strip.width,
            .height = strip.height,
            .color = ColorText({0.0f, 0.0f, 0.0f, static_cast<float>(strip.alpha & 0xff) / 255.0f})};
}

SlidesFields FieldsOf(const Ui::SlidesView& view)
{
    SlidesFields fields;
    for (const Ui::SlideQueueView& queue : view.queues)
    {
        fields.queues.push_back({.above = StripOf(queue.above),
                                 .below = StripOf(queue.below),
                                 .band = StripOf(queue.band),
                                 .textShown = queue.textShown,
                                 .text = queue.text,
                                 // Left of the screen, the text is clipped from the screen's left (clip-left).
                                 .left = queue.clipLeft < 0 ? 0 : queue.clipLeft,
                                 .clipLeft = queue.clipLeft,
                                 .top = queue.top,
                                 .font = queue.bold ? "bold" : "normal",
                                 .color = DwordText(queue.textColor),
                                 .opacity = static_cast<float>(queue.opacity) / Ui::SlideFullOpacity,
                                 .notice = queue.notice,
                                 .run = queue.run,
                                 .noticeColor = RcssText(Render::PackedColor{queue.noticeColor})});
    }
    return fields;
}
} // namespace

HeroNoticesModel::HeroNoticesModel()
{
    FieldBinder bind(m_model);
    const IconRecords icons{.shown = m_shown.icons, .records = m_icons, .each = {}};
    const AmmoRecords ammo{.shown = m_shown.ammo, .records = m_ammo, .each = {}};
    const RowRecords durability{.shown = m_shown.durability, .records = m_durability, .each = {}};
    const Records records{.icons = icons, .ammo = ammo, .durability = durability};
    // `ink` is the icons' and the warnings': bound once.
    EachField(HeroNoticeLayer::Icons, m_shown, m_shown, records, bind);
    EachWarningsField(m_shown, m_shown, records, bind);
    EachMacroField(m_shown, m_shown, bind);
    m_model.Zone(std::string(IconZone));
}

Gui::GuiModel& HeroNoticesModel::Model()
{
    return m_model;
}

void HeroNoticesModel::Fill(HeroNoticeLayer layer, const Hud::HeroNoticesView& view, const Render::Color& ink)
{
    FieldFiller fill(m_model);
    const IconRecords icons{.shown = m_shown.icons, .records = m_icons, .each = {}};
    const AmmoRecords ammo{.shown = m_shown.ammo, .records = m_ammo, .each = {}};
    const RowRecords durability{.shown = m_shown.durability, .records = m_durability, .each = {}};
    const Records records{.icons = icons, .ammo = ammo, .durability = durability};
    EachField(layer, m_shown, FieldsOfTheLayer(layer, view, ink, m_shown), records, fill);
}

SlidesModel::SlidesModel()
{
    FieldBinder bind(m_model);
    const QueueRecords queues{.shown = m_shown.queues, .records = m_queues, .each = {}};
    bind("queues", queues, m_shown.queues);
}

Gui::GuiModel& SlidesModel::Model()
{
    return m_model;
}

void SlidesModel::Fill(const Ui::SlidesView& view)
{
    FieldFiller fill(m_model);
    const QueueRecords queues{.shown = m_shown.queues, .records = m_queues, .each = {}};
    fill("queues", queues, FieldsOf(view).queues);
}

Core::Expected<std::unique_ptr<HeroNoticeWindows>, std::string> HeroNoticeWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<HeroNoticeWindows> windows(new HeroNoticeWindows());
    auto layers = DocumentLayers::Open(host, windows->m_notices.Model(), HeroNoticeDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    auto banner = DocumentLayers::Open(host, windows->m_slides.Model(), SlidesDocuments);
    if (!banner.HasValue())
        return Core::Unexpected(std::move(banner).Error());
    windows->m_banner = std::move(banner).Value();
    return windows;
}

HeroNoticeWindows::HeroNoticeWindows() = default;

HeroNoticeWindows::~HeroNoticeWindows() = default;

void HeroNoticeWindows::Show(HeroNoticeLayer layer, const Hud::HeroNoticesView& view, const Render::Color& ink,
                             const Render::CanvasTransform& canvas)
{
    m_notices.Fill(layer, view, ink);
    m_layers->Show(static_cast<std::size_t>(layer), canvas);
}

void HeroNoticeWindows::Draw(HeroNoticeLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(static_cast<std::size_t>(layer), canvas, list);
}

void HeroNoticeWindows::ShowTheSlides(const Ui::SlidesView& view, const Render::CanvasTransform& canvas)
{
    m_slides.Fill(view);
    m_banner->Show(0, canvas);
}

void HeroNoticeWindows::DrawTheSlides(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_banner->Draw(0, canvas, list);
}

std::optional<Hud::StatusIconBox> HeroNoticeWindows::IconBox(int slot) const
{
    const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(IconZone, slot);
    if (!box.has_value())
        return std::nullopt;
    return Hud::StatusIconBox{.left = box->left, .top = box->top, .right = box->right, .bottom = box->bottom};
}
} // namespace Client::GameGui

#include "CastleSiege/CastleWindowDrawing.h"

#include "CastleSiege/CastleSeniorWindow.h"
#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "CastleSiege/CastleWindowView.h"
#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Ui/ChatLogWindow.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/GridCells.h"
#include "Ui/ItemMarks.h"
#include "Ui/OldWindowBase.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::CastleSiege::CastleDraw
{
namespace
{
constexpr std::int32_t Top = 65;
constexpr Render::PackedColor White{0xffffffffu};
constexpr Render::PackedColor Pink{0xff947bbbu};
constexpr Render::PackedColor Black{0xff000000u};
// The size the window's buttons are built with (0x661090).
constexpr std::int32_t ButtonWidth = 49;
constexpr std::int32_t ButtonHeight = 16;

// What a page of the window fills: the game's context, the window, the documents' ports and the view.
struct SeniorFill
{
    Ui::GameHudContext& context;
    CastleSiege::CastleSeniorWindow& window;
    const CastlePorts* ports = nullptr;
    CastleSeniorView& view;
};

// The button of `id` at `at`, or where its zone of the laid out page puts it.
Core::Expected<void, std::string> SeniorButton(const SeniorFill& fill, CastleButtonId id, Ui::Point at,
                                               std::uint32_t label, std::int32_t state)
{
    const auto index = static_cast<std::size_t>(id) - static_cast<std::size_t>(CastleButtonId::NpcAct);
    Ui::OldButton& button = fill.window.buttons.at(index);
    const Ui::Point place = PlaceTheButton(fill.ports, CastleLayer::Senior, {.senior = &fill.view}, button, id,
                                           {.x = at.x, .y = at.y, .width = ButtonWidth, .height = ButtonHeight});
    return FillButton(fill.context, button, id, place.x, place.y, label, state, fill.view.buttons.at(index));
}

std::int32_t Signed(const CastleSiege::CastleData& data, std::uint32_t at)
{
    return std::bit_cast<std::int32_t>(data.U32(at));
}

// 0x660eb0.
std::int32_t Defense(std::uint32_t type, std::int32_t level)
{
    constexpr std::array<std::int32_t, 4> Gate{100, 180, 300, 520};
    constexpr std::array<std::int32_t, 4> Statue{80, 180, 340, 550};
    if (type != CastleSiege::GateType && type != CastleSiege::StatueType)
        return -1;
    const std::size_t tier = level >= 0 && level <= 2 ? static_cast<std::size_t>(level) : 3;
    return (type == CastleSiege::GateType ? Gate : Statue)[tier];
}

// 0x660fe0.
std::int32_t Recovery(std::uint32_t type, std::int32_t level)
{
    if (type == CastleSiege::GateType)
        return 0;
    if (type != CastleSiege::StatueType)
        return -1;
    return level >= 0 && level <= 2 ? level : 3;
}

// 0x660e20.
std::int32_t LifeDelta(std::uint32_t type, std::int32_t maxLife)
{
    if (type == CastleSiege::GateType)
        return maxLife == 500000 ? 300000 : maxLife == 800000 ? 700000 : maxLife == 1500000 ? 1500000 : 0;
    if (type == CastleSiege::StatueType)
        return maxLife == 400000 ? 350000 : maxLife == 750000 ? 550000 : maxLife == 1300000 ? 1200000 : 0;
    return -1;
}

// 0x660f60.
std::int32_t DefenseDelta(std::uint32_t type, std::int32_t level)
{
    constexpr std::array<std::int32_t, 3> Gate{80, 120, 220};
    constexpr std::array<std::int32_t, 3> Statue{100, 160, 210};
    if (type != CastleSiege::GateType && type != CastleSiege::StatueType)
        return -1;
    if (level < 0 || level > 2)
        return 0;
    return (type == CastleSiege::GateType ? Gate : Statue)[static_cast<std::size_t>(level)];
}

float TierWidth(std::int32_t tier)
{
    return static_cast<float>(std::bit_cast<std::int32_t>((static_cast<std::uint32_t>(tier) * 3u + 3u) * 2u));
}

// A text that goes out as it is (0x554180 without its measure).
void AddPlain(Ui::GameHudContext& context, CastleSeniorView& view, std::string_view slot, std::int32_t left,
              std::int32_t top, std::string_view bytes)
{
    view.lines.push_back({.text = {.text = Core::DecodeWindows1252(bytes)},
                          .kind = std::string(KindOfTheDc(context)),
                          .slot = std::string(slot),
                          .left = left,
                          .top = top});
}

Core::Expected<void, std::string> AddUpgrade(Ui::GameHudContext& context, CastleSeniorView& view, std::string_view slot,
                                             std::int32_t top, std::uint32_t address, std::int32_t value)
{
    auto format = CastleUi::Text(context.texts, address);
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    AddPlain(context, view, slot, view.x + 30, top, Crt::Sprintf(format.Value(), value));
    return {};
}

// 0x662010's reads for one record of the plan.
CastleNpcView NpcOf(const CastleSiege::CastleData& data, std::uint32_t at)
{
    CastleNpcView npc;
    const auto type = data.U32(at + CastleSiege::RecordType);
    if (type != CastleSiege::GateType && type != CastleSiege::StatueType)
        return npc;
    npc.shown = true;
    npc.statue = type == CastleSiege::StatueType;
    npc.alive = data.bytes.at(at + CastleSiege::RecordAlive - CastleSiege::CastleDataBase) != 0;
    if (npc.alive)
    {
        const auto maxLife = Signed(data, at + CastleSiege::RecordMaxLife);
        npc.full = TierWidth(CastleSiege::LifeLevelOf(type, maxLife));
        npc.life = CastleSiege::NpcLifeBarWidth(Signed(data, at + CastleSiege::RecordLife), maxLife, npc.full);
        npc.defense = TierWidth(Signed(data, at + CastleSiege::RecordDefense));
        if (npc.statue)
            npc.recovery = TierWidth(Signed(data, at + CastleSiege::RecordRecovery));
    }
    const auto selected = data.U32(npc.statue ? CastleSiege::SelectedStatueAt : CastleSiege::SelectedGateAt);
    npc.chosen = data.U32(at + CastleSiege::RecordIndex) == selected + 1u;
    return npc;
}

struct ChosenNpc
{
    std::uint32_t at = 0;
    bool statue = false;
};

// The living record's buttons: repair and the upgrades.
Core::Expected<void, std::string> NpcButtons(const SeniorFill& fill, const CastleSiege::CastleData& data, ChosenNpc npc)
{
    const auto x = fill.view.x;
    const bool full =
        Signed(data, npc.at + CastleSiege::RecordLife) == Signed(data, npc.at + CastleSiege::RecordMaxLife);
    const auto tier = CastleSiege::LifeLevelOf(data.U32(npc.at + CastleSiege::RecordType),
                                               Signed(data, npc.at + CastleSiege::RecordMaxLife));
    if (auto button = SeniorButton(fill, CastleButtonId::NpcAct, {x + 70, Top + (npc.statue ? 231 : 216)}, 0x772f4d0,
                                   full ? CastleUi::Disabled : 0);
        !button.HasValue())
        return button;
    if (auto button = SeniorButton(fill, CastleButtonId::UpgradeLife, {x + 115, Top + 280}, 0x772ea44,
                                   tier == 3 ? CastleUi::Disabled : 0);
        !button.HasValue())
        return button;
    if (auto button = SeniorButton(fill, CastleButtonId::UpgradeDefense, {x + 115, Top + 298}, 0x772ea44,
                                   CastleUi::DefenseLevel(data, npc.at) == 3 ? CastleUi::Disabled : 0);
        !button.HasValue())
        return button;
    if (!npc.statue)
        return {};
    return SeniorButton(fill, CastleButtonId::UpgradeRecovery, {x + 115, Top + 316}, 0x772ea44,
                        CastleUi::RecoveryLevel(data, npc.at) == 3 ? CastleUi::Disabled : 0);
}

// The living record's numbers, and what each upgrade adds.
Core::Expected<void, std::string> NpcLines(Ui::GameHudContext& context, const CastleSiege::CastleData& data,
                                           ChosenNpc npc, CastleSeniorView& view)
{
    const bool statue = npc.statue;
    const auto life = Signed(data, npc.at + CastleSiege::RecordLife),
               maximum = Signed(data, npc.at + CastleSiege::RecordMaxLife);
    const auto type = data.U32(npc.at + CastleSiege::RecordType);
    const auto defense = CastleUi::DefenseLevel(data, npc.at), recovery = CastleUi::RecoveryLevel(data, npc.at);
    context.hud.textColors = {.text = White};
    if (auto line = AddFormatted(context, view.lines, "vida", {Top + 188, view.x}, 0x772f5fc, life, maximum);
        !line.HasValue())
        return line;
    if (auto line =
            AddFormatted(context, view.lines, "defensa", {Top + 202, view.x}, 0x772f728, Defense(type, defense));
        !line.HasValue())
        return line;
    if (statue)
        if (auto line = AddFormatted(context, view.lines, "recuperacion", {Top + 216, view.x}, 0x772f854,
                                     Recovery(type, recovery));
            !line.HasValue())
            return line;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    if (auto line = AddText(context, view.lines, "mejora", {Top + (statue ? 267 : 259), view.x}, 0x772ea44);
        !line.HasValue())
        return line;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    if (auto line =
            AddUpgrade(context, view, "mejora-vida", Top + (statue ? 284 : 283), 0x772f980, LifeDelta(type, maximum));
        !line.HasValue())
        return line;
    if (auto line = AddUpgrade(context, view, "mejora-defensa", Top + 301, 0x772faac, DefenseDelta(type, defense));
        !line.HasValue())
        return line;
    if (!statue)
        return {};
    return AddUpgrade(context, view, "mejora-recuperacion", Top + 318, 0x772fbd8,
                      CastleSiege::NpcRecoveryIncrease(type, recovery));
}

// 0x663f40 (the gates) and 0x666650 (the statues).
Core::Expected<void, std::string> Npcs(const SeniorFill& fill, const CastleSiege::CastleData& data, bool statue)
{
    Ui::GameHudContext& context = fill.context;
    CastleSeniorView& view = fill.view;
    view.page = statue ? "estatuas" : "puertas";
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    if (auto title = AddText(context, view.lines, "titulo", {Top + 6, view.x}, 0x772f278); !title.HasValue())
        return title;
    const auto first = statue ? CastleSiege::FirstStatueAt : CastleSiege::FirstGateAt;
    const std::uint32_t count = statue ? 4u : 6u;
    for (std::uint32_t i = 0; i < count; ++i)
        view.npcs.push_back(NpcOf(data, first + i * CastleSiege::NpcRecordBytes));
    const auto selected = data.U32(statue ? CastleSiege::SelectedStatueAt : CastleSiege::SelectedGateAt);
    const ChosenNpc npc{.at = first + selected * CastleSiege::NpcRecordBytes, .statue = statue};
    if (!CastleSiege::CastleData::Holds(npc.at, CastleSiege::NpcRecordBytes))
        return Core::Unexpected(std::string("el dibujo de Senior lee un registro fuera de 0x7d5c504..0x7d5c658"));
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    view.dead = data.bytes.at(npc.at + CastleSiege::RecordAlive - CastleSiege::CastleDataBase) == 0;
    if (view.dead)
        return SeniorButton(fill, CastleButtonId::NpcAct, {view.x + 70, Top + 188}, 0x772f3a4, 0);
    if (auto buttons = NpcButtons(fill, data, npc); !buttons.HasValue())
        return buttons;
    return NpcLines(context, data, npc, view);
}

struct Arrow
{
    std::uint32_t address = 0;
    std::int32_t y = 0;
    bool increment = false;
};

// 0x668230's arrows: the release moves the tax, and the first arrow under it spends it.
std::string TaxArrow(const SeniorFill& fill, CastleSiege::CastleData& data, int index, Arrow arrow)
{
    Ui::GameHudContext& context = fill.context;
    const Ui::Rect box = Placed(fill.ports, CastleLayer::Senior, {.senior = &fill.view}, "flecha", index,
                                {.x = fill.view.x + 157, .y = arrow.y, .width = 13, .height = 13});
    const bool hit = Ui::MouseInRect(context.mouse.x, context.mouse.y, box.x, box.y, box.width, box.height, 1);
    const std::string look = context.world.Mouse().pendingClick && hit ? "apretada" : "normal";
    bool& released = context.world.Mouse().releasedClick;
    if (!released || !hit)
        return look;
    auto value = std::bit_cast<std::int32_t>(data.U32(arrow.address) + (arrow.increment ? 1u : 0xffffffffu));
    if (arrow.increment && value > 3)
        value = 3;
    if (!arrow.increment && value < 0)
        value = 0;
    data.SetU32(arrow.address, static_cast<std::uint32_t>(value));
    released = false;
    return look;
}

Core::Expected<void, std::string> TaxRates(const SeniorFill& fill, CastleSiege::CastleData& data)
{
    Ui::GameHudContext& context = fill.context;
    CastleSeniorView& view = fill.view;
    const auto x = view.x;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    if (auto title = AddText(context, view.lines, "titulo", {Top + 7, x + 30}, 0x773040c); !title.HasValue())
        return title;
    const std::array<Arrow, 4> arrows{{{CastleSiege::ChaosTaxAt, Top + 22, true},
                                       {CastleSiege::ChaosTaxAt, Top + 34, false},
                                       {CastleSiege::StoreTaxAt, Top + 47, true},
                                       {CastleSiege::StoreTaxAt, Top + 59, false}}};
    for (std::size_t i = 0; i < arrows.size(); ++i)
        view.arrows[i] = TaxArrow(fill, data, static_cast<int>(i), arrows[i]);
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    if (auto line = AddFormatted(context, view.lines, "impuesto-caos", {Top + 30, view.x, 175}, 0x7730538,
                                 data.U32(CastleSiege::ServerChaosTaxAt), data.U32(CastleSiege::ChaosTaxAt));
        !line.HasValue())
        return line;
    return AddFormatted(context, view.lines, "impuesto-tienda", {Top + 55, view.x, 175}, 0x7730664,
                        data.U32(CastleSiege::ServerStoreTaxAt), data.U32(CastleSiege::StoreTaxAt));
}

// `count` lines of 12 units from `first`, at x + 15 in 160.
Core::Expected<void, std::string> Paragraph(Ui::GameHudContext& context, CastleSeniorView& view, std::string_view slot,
                                            std::int32_t first, std::int32_t count, std::uint32_t address)
{
    for (std::int32_t i = 0; i < count; ++i)
        if (auto line = AddText(context, view.lines, std::string(slot) + "-" + std::to_string(i + 1),
                                {first + 12 * i, view.x + 15, 160}, address + static_cast<std::uint32_t>(i) * 300);
            !line.HasValue())
            return line;
    return {};
}

// The castle's money and its withdrawal.
Core::Expected<void, std::string> Money(const SeniorFill& fill, const CastleSiege::CastleData& data)
{
    Ui::GameHudContext& context = fill.context;
    CastleSeniorView& view = fill.view;
    context.hud.textColors.text = White;
    const auto money = data.U64(CastleSiege::CastleMoneyAt);
    if (auto line = AddFormatted(context, view.lines, "dinero", {Top + 236, view.x}, 0x773121c,
                                 static_cast<std::uint32_t>(money), static_cast<std::uint32_t>(money >> 32u));
        !line.HasValue())
        return line;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    if (auto button = SeniorButton(fill, CastleButtonId::TakeMoney, {view.x + 70, Top + 256}, 0x76ce66c,
                                   fill.window.buttons[5].base.state);
        !button.HasValue())
        return button;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    context.hud.textColors.text = Pink;
    return Paragraph(context, view, "retiro", Top + 282, 3, 0x7731348);
}

// 0x668230.
Core::Expected<void, std::string> Taxes(const SeniorFill& fill, CastleSiege::CastleData& data)
{
    Ui::GameHudContext& context = fill.context;
    CastleSeniorView& view = fill.view;
    view.page = "impuestos";
    context.hud.textColors = {.text = White};
    if (auto rates = TaxRates(fill, data); !rates.HasValue())
        return rates;
    constexpr std::array<std::uint32_t, 3> Labels{0x7730790, 0x77308bc, 0x77309e8};
    for (std::size_t i = 0; i < Labels.size(); ++i)
    {
        auto line = CastleUi::Text(context.texts, Labels[i]);
        if (!line.HasValue())
            return Core::Unexpected(std::move(line).Error());
        AddPlain(context, view, "nota-" + std::to_string(i + 1), view.x + (i == 0 ? 20 : 26),
                 Top + 75 + static_cast<std::int32_t>(i) * 13, line.Value());
    }
    if (auto button = SeniorButton(fill, CastleButtonId::ApplyTaxes, {view.x + 70, Top + 116}, 0x770e1f4,
                                   fill.window.buttons[4].base.state);
        !button.HasValue())
        return button;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    context.hud.textColors.text = Pink;
    if (auto notes = Paragraph(context, view, "explicacion", Top + 136, 6, 0x7730b14); !notes.HasValue())
        return notes;
    return Money(fill, data);
}

// The 8 x 4 cells the craft shows of the chaos box's; white holds before the first.
void Cells(const Kernel::NpcGrids& grids, CastleSeniorView& view)
{
    constexpr std::size_t Count = 8 * 4;
    Ui::ItemMark mark = Ui::ItemMark::Normal;
    view.cells = Ui::GridCellsOf(std::span(grids.chaosBox).first(Count), mark);
}

// 0x668d50.
Core::Expected<void, std::string> Craft(const SeniorFill& fill)
{
    Ui::GameHudContext& context = fill.context;
    CastleSeniorView& view = fill.view;
    view.page = "mezcla";
    context.hud.textColors = {.text = White};
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    if (!Ui::HeroCanCraftAtTheCastle(context.world))
    {
        view.page = "sin-permiso";
        context.hud.textColors.text = Pink;
        return AddText(context, view.lines, "sin-permiso", {Top + 7, view.x}, 0x7735614);
    }
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    for (std::int32_t i = 0; i < 3; ++i)
        if (auto line = AddText(context, view.lines, "nota-" + std::to_string(i + 1), {Top + 7 + 12 * i, view.x},
                                0x7736550 + static_cast<std::uint32_t>(i) * 300);
            !line.HasValue())
            return line;
    Cells(context.world.NpcGrids(), view);
    context.hud.textColors.text = Black;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    for (std::int32_t i = 0; i < 6; ++i)
        if (auto line = AddText(context, view.lines, "aviso-" + std::to_string(i + 1), {Top + 137 + 12 * i, view.x},
                                0x773586c + static_cast<std::uint32_t>(i) * 300);
            !line.HasValue())
            return line;
    return SeniorButton(fill, CastleButtonId::Craft, {view.x + 70, Top + 216}, 0x76e8670,
                        fill.window.buttons[6].base.state);
}

// 0x6694c0, the tabs.
Core::Expected<void, std::string> Tabs(Ui::GameHudContext& context, std::int32_t tab, CastleSeniorView& view)
{
    constexpr std::array<std::uint32_t, 4> Labels{0x77317f8, 0x7731924, 0x7731a50, 0x77353bc};
    auto taxes = CastleUi::HeroCanEditTaxes(context.world);
    if (!taxes.HasValue())
        return Core::Unexpected(std::move(taxes).Error());
    for (std::int32_t i = 0; i < 4; ++i)
    {
        auto text = CastleUi::Text(context.texts, Labels[static_cast<std::size_t>(i)]);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        const bool forbidden = i == 2 && !taxes.Value();
        view.tabs[static_cast<std::size_t>(i)] = {.label = Boxed(context, text.Value(), 40),
                                                  .kind = forbidden  ? "prohibida"
                                                          : tab == i ? "elegida"
                                                                     : "normal"};
    }
    // 0x6698d0: the fourth tab's height checks tab==2, while its y checks tab==3.
    view.fourthTabTall = tab == 2;
    return {};
}

// The blend the close button goes out in: a craft's or a destroyed record's button, drawn last, leaves it opaque
// unless it is disabled; a page ends in alpha, and no page in alpha without its test, as the lines under the tabs.
std::string CloseBlendOf(const CastleSeniorView& view)
{
    if (view.page.empty())
        return "alpha-notest";
    const std::size_t last = view.page == "mezcla" ? 6 : 0;
    const bool buttonLast = view.page == "mezcla" || view.dead;
    const CastleButtonView& button = view.buttons.at(last);
    return buttonLast && button.shown && button.look.kind != "deshabilitado" ? "opaque" : "alpha";
}
} // namespace

// 0x6694c0.
Core::Expected<void, std::string> FillTheSenior(Ui::GameHudContext& context, CastleSiege::CastleSeniorWindow& window,
                                                CastleSiege::CastleData& data, std::int32_t tab, CastleSeniorView& view,
                                                const CastlePorts* ports)
{
    view = {};
    view.x = tab == 3 ? 257 : 450;
    window.x = view.x;
    window.y = 0;
    window.right = view.x + 320;
    window.bottom = 300;
    if (auto back = FillBack(context, 0x77316cc, view.title); !back.HasValue())
        return back;
    if (auto tabs = Tabs(context, tab, view); !tabs.HasValue())
        return tabs;
    const SeniorFill fill{.context = context, .window = window, .ports = ports, .view = view};
    Core::Expected<void, std::string> body;
    if (tab == 0 || tab == 1)
        body = Npcs(fill, data, tab == 1);
    else if (tab == 2)
        body = Taxes(fill, data);
    else if (tab == 3)
        body = Craft(fill);
    if (!body.HasValue())
        return body;
    view.closeMode = CloseBlendOf(view);
    const Ui::Rect close =
        Placed(ports, CastleLayer::Senior, {.senior = &view}, "cerrar", -1,
               {.x = view.x + 25, .y = CastleUi::CloseY, .width = CastleUi::CloseSize, .height = CastleUi::CloseSize});
    return FillClose(context, close, view.closeHelp);
}
} // namespace Client::CastleSiege::CastleDraw

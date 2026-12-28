#include "Party/GamePartyWindow.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Maps/MapId.h"
#include "Math/X87.h"
#include "Protocol/Party/Party.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Kernel/GameProjection.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Maps/MapNames.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/WorldState.h"
#include "Party/PartyView.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Protocol/Outgoing.h"
#include "Kernel/PartySlot.h"
#include "Tables/TextIndex.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_int2.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Party
{
namespace
{
using Render::Text::FontKind;

// 0x5f7465: where the HUD puts the window.
constexpr std::int32_t PartyWindowLeft = 0x1c2;
// 0x5e410d..0x5e4113.
constexpr std::int32_t CloseMouseUpdateTimeMax = 6;
// 0x5e3ddc.
constexpr Audio::SoundId KickSound = Sound::ButtonClickSound;

// The Text.bmd texts (the address − 0x76bd1dc, over 300): the title, the empty party's seven lines
// (0x76cb1b0..0x76cb8b8) and the close button's help (0x76cd4d8).
constexpr std::size_t TitleText = 190;
constexpr std::size_t FirstEmptyText = 191;
constexpr std::size_t CloseHelpText = 221;
constexpr std::size_t EmptyLineCount = 7;

constexpr std::uint8_t MaxTenths = 10;
// 0x5a89b0: the bar over the head (+0x138 + z + 100, 0x6b86b4), 19 to the left (0x5a8a3c). The "HP" with the mouse in
// [x, x + 38) × [y − 2, y + 6).
constexpr double AboveTheHead = 100.0;
constexpr std::int32_t LifeLeft = 0x13;
constexpr double LifeHoverWidth = 38.0;
constexpr std::int32_t LifeHoverAbove = 2;
constexpr std::int32_t LifeHoverBelow = 6;

// 0x5f130a: the right-hand list, from the world's width − 50 (0x6b86b0) and y 5, every 19 (0x6b8870).
constexpr double ListFromTheRight = 50.0;
constexpr float ListTop = 5.0f;
constexpr double ListRow = 19.0;
constexpr double ListBackLeft = 3.0;
constexpr std::int32_t ListSideStep = 19;
constexpr std::uint32_t ListFlag = 8;

// 0x5f0df0..0x5f11ad: each member in the open window has its life bar (90 wide).
constexpr double MemberLifeWidth = 90.0;
// 0x5f108f..0x5f11a1: the kick button's help (text 189, 0x76caf58).
constexpr std::size_t KickHelpText = Tables::Texts::WithdrawText;

// What the documents' pieces leave in the batch for the next ported piece: the blend and white, as the ported drawing
// left them (the documents draw on their own batches).
void LeaveTheBatch(Render::SpriteBatch& sprites, Render::BlendMode blend)
{
    sprites.SetBlend(blend);
    sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
}

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}
// A ten-byte name up to its first 0 (strcmp between the hero's +0x1d9 and 0x77f3cd0's slot; *inferred* with ten
// letters, where strcmp goes on into the hero's +0x1e3 against the 0 at the slot's +0xa).
std::string_view NameView(std::span<const std::byte> name)
{
    const auto end = std::ranges::find(name, std::byte{0});
    return {reinterpret_cast<const char*>(name.data()), static_cast<std::size_t>(end - name.begin())};
}

using Math::F32;
using Math::Truncate;

Core::Expected<std::size_t, std::string> Members(std::int32_t count, std::string_view where)
{
    if (count > static_cast<std::int32_t>(Kernel::PartySlots))
        return Core::Unexpected(
            std::format("{}: {} miembros pasan los cinco lugares de 0x77f3cd0 (Q-C960)", where, count));
    return static_cast<std::size_t>(std::max(count, 0));
}

// The life's tenths (+0x18, from the 44), up to 10.
std::int32_t TenthsOf(const Kernel::PartySlot& slot)
{
    return std::min(slot.tenths, MaxTenths);
}

// 0x5f0be0 with the party closed, one row of 0x5f130a: the mouse over its background (in the viewport only), the bar's
// tenths, the mark and the name, which measures in the normal font.
PartyListRow FillTheListRow(Ui::GameHudContext& context, const Kernel::PartySlot& slot, float left, float top)
{
    const auto mouseX = static_cast<double>(context.mouse.x);
    const auto mouseY = static_cast<double>(context.mouse.y);
    const float backLeft = F32(static_cast<double>(left) - ListBackLeft);
    PartyListRow row;
    row.left = left;
    row.top = top;
    row.backShown = slot.actorIndex != -1;
    row.tenths = TenthsOf(slot);
    row.hovered = row.backShown && mouseX >= static_cast<double>(backLeft) &&
                  mouseX <= static_cast<double>(left) + ListFromTheRight && mouseY >= static_cast<double>(top) &&
                  mouseY <= static_cast<double>(top) + ListRow;
    row.mark = "normal";
    if (slot.actorIndex == -1)
        row.mark = "lejos";
    else if ((slot.actorFlags & ListFlag) == ListFlag)
        row.mark = "marcado";
    Ui::WindowDrawing::SelectFont(context, FontKind::Normal);
    const std::string_view name = NameView(slot.name);
    Ui::WindowDrawing::KeepTheMeasure(context, name, 0);
    row.name = Core::DecodeWindows1252(name);
    return row;
}

// 0x5f130a..0x5f168a.
Core::Expected<void, std::string> FillTheClosedParty(Ui::GameHudContext& context, std::int32_t width, PartyView& view)
{
    Kernel::HudState& hud = context.hud;
    auto counted = Members(hud.partyCount, "0x5f130a");
    if (!counted.HasValue())
        return Core::Unexpected(std::move(counted).Error());
    const Kernel::PartyState& party = context.world.Party();
    view.listShown = true;
    view.listLeft = F32(static_cast<double>(width) - ListFromTheRight);
    float top = ListTop;
    for (std::size_t at = 0; at < counted.Value(); ++at)
    {
        view.list.push_back(FillTheListRow(context, party.slots[at], view.listLeft, top));
        top = F32(static_cast<double>(top) + ListRow);
    }
    view.listEnd = top;
    view.listSides = static_cast<float>(hud.partyCount * ListSideStep);
    return {};
}

// 0x5f0df0..0x5f10c6: a member's name, map, cell and life, with the texts' measures.
Core::Expected<void, std::string> FillTheMember(Ui::GameHudContext& context, std::size_t at, bool heroLeads,
                                                std::string_view hero, PartyMember& member)
{
    Kernel::HudState& hud = context.hud;
    const Kernel::PartySlot& slot = context.world.Party().slots[at];
    member.leader = at == 0;
    hud.textColors = at == 0 ? PartyText::Leader : PartyText::Member;
    Ui::WindowDrawing::SelectFont(context, FontKind::Bold);
    Ui::WindowDrawing::KeepTheMeasure(context, NameView(slot.name), 0);
    member.name = Core::DecodeWindows1252(NameView(slot.name));
    hud.textColors = PartyText::MemberData;
    Ui::WindowDrawing::SelectFont(context, FontKind::Normal);
    auto map = TextOf(context, Maps::MapNameText(Maps::MapId{slot.map}), "0x5f0ec8");
    if (!map.HasValue())
        return Core::Unexpected(std::move(map).Error());
    Ui::WindowDrawing::KeepTheMeasure(context, map.Value(), 0);
    member.map = Core::DecodeWindows1252(map.Value());
    member.cell = std::format("{},{}", slot.x, slot.y);
    Ui::WindowDrawing::KeepTheMeasure(context, member.cell, 0);
    // 0x5f0f71..0x5f0fbb: the lesser, signed, FIDIV by the maximum (with 0, whatever the x87 gives) and · 90
    // (0x6b8948).
    const auto life = static_cast<std::int32_t>(slot.life);
    const auto maxLife = static_cast<std::int32_t>(slot.maxLife);
    const std::int32_t shown = life < maxLife ? life : maxLife;
    member.life = F32(static_cast<double>(shown) / static_cast<double>(maxLife) * MemberLifeWidth);
    member.numbers = std::format("( {} / {} )", life, maxLife);
    Ui::WindowDrawing::KeepTheMeasure(context, member.numbers, 0);
    // 0x5f1013..0x5f1089: the button with the hero as leader (the first slot) or in this slot.
    member.kickShown = heroLeads || NameView(slot.name) == hero;
    return {};
}

// 0x5f0df0..0x5f11ad: the members in the open window.
Core::Expected<void, std::string> FillTheMembers(Ui::GameHudContext& context, PartyView& view)
{
    auto counted = Members(context.hud.partyCount, "0x5f0df0");
    if (!counted.HasValue())
        return Core::Unexpected(std::move(counted).Error());
    Kernel::WorldState& world = context.world;
    const Kernel::PartyState& party = world.Party();
    const std::string_view hero = NameView(world.Hero().name);
    const bool heroLeads = NameView(party.slots[0].name) == hero;
    for (std::size_t at = 0; at < counted.Value(); ++at)
    {
        PartyMember member;
        if (auto filled = FillTheMember(context, at, heroLeads, hero, member); !filled.HasValue())
            return filled;
        view.members.push_back(std::move(member));
    }
    return {};
}

// 0x5f0be0 with the party open, before its place: the title, the empty party's lines and the members.
Core::Expected<void, std::string> FillTheOpenParty(Ui::GameHudContext& context, PartyView& view)
{
    Kernel::HudState& hud = context.hud;
    view.open = true;
    auto title = TextOf(context, TitleText, "0x5f0cf6");
    if (!title.HasValue())
        return Core::Unexpected(std::move(title).Error());
    hud.textColors = PartyText::Title;
    Ui::WindowDrawing::SelectFont(context, FontKind::Bold);
    Ui::WindowDrawing::KeepTheTitleMeasure(context, title.Value());
    view.title = Core::DecodeWindows1252(title.Value());
    Ui::WindowDrawing::SelectFont(context, FontKind::Normal);
    hud.textColors = PartyText::Line;
    if (hud.partyCount == 0)
    {
        view.emptyParty = true;
        for (std::size_t line = 0; line < EmptyLineCount; ++line)
        {
            auto text = TextOf(context, FirstEmptyText + line, "0x5f0d45");
            if (!text.HasValue())
                return Core::Unexpected(std::move(text).Error());
            Ui::WindowDrawing::KeepTheMeasure(context, text.Value(), 0);
            view.emptyLines[line] = Core::DecodeWindows1252(text.Value());
        }
    }
    // 0x5f0dde..0x5f0dea: with members, their names, their life and their kick button; with a negative count, nothing.
    return FillTheMembers(context, view);
}

// Where the window stands: the documents' place, or today's corner and the default layout. Written with the corner
// and the layout the step reads a frame later.
void PlaceTheWindow(Kernel::HudState& hud, const PartyPorts* ports, const PartyView& view, std::int32_t x,
                    std::int32_t y)
{
    PartyPlace place;
    place.x = x;
    place.y = y;
    if (ports != nullptr && ports->place)
    {
        if (const std::optional<PartyPlace> placed = ports->place(view))
            place = *placed;
    }
    hud.partyX = place.x;
    hud.partyY = place.y;
    hud.partyLayout = place.layout;
}

// 0x5f108f..0x5f11a1: the kick button's pressed art and its help, with the mouse over the button where the layout
// puts it. The help's colors and measure stay in the DC only if the next text is not another member's.
Core::Expected<void, std::string> FillTheKickHelps(Ui::GameHudContext& context, PartyView& view)
{
    const Kernel::HudState& hud = context.hud;
    for (std::size_t at = 0; at < view.members.size(); ++at)
    {
        PartyMember& member = view.members[at];
        if (!member.kickShown)
            continue;
        const Kernel::LayoutBox& box = hud.partyLayout.kick[at];
        const float left = F32(static_cast<double>(hud.partyX) + static_cast<double>(box.left));
        const float top = F32(static_cast<double>(hud.partyY) + static_cast<double>(box.top));
        if (!Ui::WindowDrawing::MouseInBox(context.mouse, left, top, box.width, box.height))
            continue;
        member.kickPressed = context.leftDown;
        auto help = TextOf(context, KickHelpText, "0x5f118f");
        if (!help.HasValue())
            return Core::Unexpected(std::move(help).Error());
        member.kickHelp = PartyHelp{.shown = true, .text = Core::DecodeWindows1252(help.Value())};
        if (at + 1 == view.members.size())
        {
            context.hud.textColors = PartyText::KickHelp;
            Ui::WindowDrawing::KeepTheMeasure(context, help.Value(), 0);
        }
    }
    return {};
}

// 0x5f11c2..0x5f12aa: the close button's help with the mouse over it.
Core::Expected<void, std::string> FillTheCloseHelp(Ui::GameHudContext& context, PartyView& view)
{
    const Kernel::HudState& hud = context.hud;
    const Kernel::LayoutBox& box = hud.partyLayout.close;
    if (!Ui::WindowDrawing::MouseInBox(
            context.mouse, F32(static_cast<double>(hud.partyX) + static_cast<double>(box.left)),
            F32(static_cast<double>(hud.partyY) + static_cast<double>(box.top)), box.width, box.height))
        return {};
    auto help = TextOf(context, CloseHelpText, "0x5f12aa");
    if (!help.HasValue())
        return Core::Unexpected(std::move(help).Error());
    view.closeHelp = PartyHelp{.shown = true, .text = Core::DecodeWindows1252(help.Value())};
    Ui::WindowDrawing::LeaveTheCloseHelp(context);
    return {};
}

Core::Expected<void, std::string> StepTheKickButtons(const Ui::GameUiContext& context)
{
    Kernel::WorldState& world = context.world;
    const std::int32_t count = world.Hud().partyCount;
    if (count <= 0)
        return {};
    if (count > static_cast<std::int32_t>(Kernel::PartySlots))
        return Core::Unexpected(
            std::format("0x5e3d03: {} miembros pasan los cinco lugares de 0x77f3cd0 (Q-C960)", count));
    const Kernel::PartyState& party = world.Party();
    const std::string_view hero = NameView(world.Hero().name);
    const std::string_view leader = NameView(party.slots[0].name);
    for (std::int32_t at = 0; at < count; ++at)
    {
        const Kernel::PartySlot& slot = party.slots[static_cast<std::size_t>(at)];
        if (hero != leader && hero != NameView(slot.name))
            continue;
        const Kernel::LayoutBox& box = world.Hud().partyLayout.kick[static_cast<std::size_t>(at)];
        const std::int32_t left = world.Hud().partyX + box.left;
        const std::int32_t top = world.Hud().partyY + box.top;
        if (context.mouseX < left || context.mouseX >= left + box.width || context.mouseY < top ||
            context.mouseY >= top + box.height || !world.Mouse().pendingClick)
            continue;
        world.Mouse().pendingClick = false;
        world.RequestSound(KickSound);
        if (context.requests == nullptr)
            return Core::Unexpected(std::string("0x5e3ded: echar de la party (C1 04 43) sin el cable"));
        context.requests->SendGamePacket(Protocol::Party::WritePartyLeave(slot.number));
    }
    return {};
}

// The party closed: the world's width (the list's x, minus 50) and the colors, before looking at the count.
Core::Expected<void, std::string> DrawTheClosedPartyWindow(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                           const PartyPorts* ports)
{
    // 0x5f12d0..0x5f1304
    const std::int32_t width = panels.WorldWidth();
    context.hud.textColors = PartyText::Closed;
    PartyView view;
    if (context.hud.partyCount != 0)
    {
        if (auto filled = FillTheClosedParty(context, width, view); !filled.HasValue())
            return filled;
    }
    // 0x5f1685: the list leaves the batch in the normal blend and white, if it drew.
    if (view.listShown)
    {
        LeaveTheBatch(context.sprites, Render::BlendMode::Alpha);
        context.paint.blend = Render::BlendMode::Alpha;
    }
    if (ports != nullptr && ports->show)
        ports->show(PartyLayer::List, view);
    return {};
}
} // namespace

Core::Expected<void, std::string> StepThePartyWindow(const Ui::GameUiContext& context, Ui::PanelRegistry& panels)
{
    if (!panels.IsOpen(Ui::PartyPanel))
        return {};
    const std::int32_t x = context.world.Hud().partyX;
    const std::int32_t y = context.world.Hud().partyY;
    const Kernel::PartyLayout& layout = context.world.Hud().partyLayout;
    const std::int32_t mouseX = context.mouseX;
    const std::int32_t mouseY = context.mouseY;
    if (mouseX >= x && mouseX < x + layout.width && mouseY >= y && mouseY < y + layout.height)
        context.world.GameUi().mouseOnUi = 1;
    // 0x5e3cf0..0x5e40b6: with members, each one's kick button, if the hero is the first (the leader) or that member:
    // it spends the click, plays the sound and sends the C1 04 43 with its number, with the XOR32 and without C3. The
    // loop goes on with the click spent.
    if (auto kicked = StepTheKickButtons(context); !kicked.HasValue())
        return kicked;
    const Kernel::LayoutBox& close = layout.close;
    if (mouseX < x + close.left || mouseX >= x + close.left + close.width || mouseY < y + close.top ||
        mouseY >= y + close.top + close.height || !context.world.Mouse().pendingClick)
        return {};
    context.world.Mouse().pendingClick = false;
    context.world.Mouse().updateTime = 0;
    context.world.Mouse().updateTimeMax = CloseMouseUpdateTimeMax;
    auto closed = panels.Close(Ui::PartyPanel);
    if (!closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    return {};
}

Core::Expected<void, std::string> DrawThePartyWindow(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                     std::int32_t x, std::int32_t y, const PartyPorts* ports)
{
    Kernel::HudState& hud = context.hud;
    if (!panels.IsOpen(Ui::PartyPanel))
        return DrawTheClosedPartyWindow(context, panels, ports);
    hud.partyX = x;
    hud.partyY = y;
    PartyView view;
    if (auto filled = FillTheOpenParty(context, view); !filled.HasValue())
        return filled;
    PlaceTheWindow(hud, ports, view, x, y);
    if (auto helped = FillTheKickHelps(context, view); !helped.HasValue())
        return helped;
    // 0x5f11c2: the corner of 0x78a7068 and 0x78a706c, the one it just set.
    if (auto helped = FillTheCloseHelp(context, view); !helped.HasValue())
        return helped;
    LeaveTheBatch(context.sprites, Render::BlendMode::Alpha);
    if (ports != nullptr && ports->show)
        ports->show(PartyLayer::Window, view);
    return {};
}

namespace
{
// 0x5a8a42..0x5a8b3e: the mouse over the bar. 0x6c8e60 stays at 0xffd2e6ff: only 0x553e50 reads it, in the columns of
// a balloon's prefix, which 0x555b00 sets first (MuRet does not keep it). The text goes out in the DC's font with
// whatever colors are set (0x465950 with mode 1) and leaves its size in 0x77f31b8 and 0x77f31bc.
PartyLifeBar FillTheLifeBar(Ui::GameHudContext& context, const Kernel::PartySlot& slot, std::int32_t x, std::int32_t y)
{
    const Ui::Point mouse = context.mouse;
    PartyLifeBar bar;
    bar.left = static_cast<float>(x);
    bar.top = static_cast<float>(y);
    bar.tenths = TenthsOf(slot);
    bar.hovered = mouse.x >= x && static_cast<double>(x) + LifeHoverWidth > static_cast<double>(mouse.x) &&
                  mouse.y >= y - LifeHoverAbove && mouse.y < y + LifeHoverBelow;
    if (bar.hovered)
    {
        bar.text = std::format("HP : {}0%", slot.tenths);
        Ui::WindowDrawing::KeepTheMeasure(context, bar.text, 0);
    }
    return bar;
}

// The projection's point, which is the whole screen's (the Projected canvas), in the units of the canvas the bars are
// drawn and hovered on (ADR 0031): the same point where that canvas covers the screen.
glm::ivec2 OnTheActiveCanvas(const Render::SpriteBatch& sprites, glm::ivec2 point)
{
    const Render::CanvasTransform world =
        Render::ScreenLayout::For(sprites.PixelScreen()).Transform(Render::Canvas::Projected);
    const glm::vec2 pixel{world.X(static_cast<float>(point.x)), world.Y(static_cast<float>(point.y))};
    const glm::vec2 reference = sprites.ActiveCanvas().ToReference(pixel);
    return {static_cast<std::int32_t>(std::lround(reference.x)), static_cast<std::int32_t>(std::lround(reference.y))};
}

// 0x5a89b0 for one member with a character: its bar's place from the projection.
Core::Expected<PartyLifeBar, std::string> FillTheLifeOf(Ui::GameHudContext& context, const Kernel::PartySlot& slot)
{
    const auto actors = context.world.Actors();
    const auto index = static_cast<std::size_t>(slot.actorIndex);
    if (index >= actors.size())
        return Core::Unexpected(std::format("0x5a89f1: el personaje {} de la party pasa el pool", index));
    if (context.projection == nullptr)
        return Core::Unexpected(std::string("0x5a8a2e: la barra de la party no tiene la proyección del pase del "
                                            "mundo"));
    const Kernel::ActorState& actor = actors[index];
    // 0x5a8a00..0x5a8a2b: FLD +0x138, FADD +0x18 and FADD 100 on the x87, and FSTP to float.
    const glm::vec3 above{
        actor.position.x, actor.position.y,
        F32(static_cast<double>(actor.boundsTop) + static_cast<double>(actor.position.z) + AboveTheHead)};
    const auto projected = Kernel::ProjectGamePoint(*context.projection, above);
    if (!projected.HasValue())
        return Core::Unexpected(projected.Error());
    const glm::ivec2 head = OnTheActiveCanvas(context.sprites, projected.Value());
    return FillTheLifeBar(context, slot, head.x - LifeLeft, head.y);
}
} // namespace

Core::Expected<void, std::string> DrawThePartyLife(Ui::GameHudContext& context, const PartyPorts* ports)
{
    Kernel::HudState& hud = context.hud;
    PartyView view;
    if (hud.partyCount > 0)
    {
        auto counted = Members(hud.partyCount, "0x5a89e5");
        if (!counted.HasValue())
            return Core::Unexpected(std::move(counted).Error());
        view.lifeShown = true;
        view.lifeFont = hud.dcFont;
        view.lifeColors = hud.textColors;
        const Kernel::PartyState& party = context.world.Party();
        for (std::size_t at = 0; at < counted.Value(); ++at)
        {
            if (party.slots[at].actorIndex <= -1)
                continue;
            auto bar = FillTheLifeOf(context, party.slots[at]);
            if (!bar.HasValue())
                return Core::Unexpected(std::move(bar).Error());
            view.life.push_back(std::move(bar).Value());
        }
    }
    // 0x5a8c81..0x5a8c95: the bars leave the batch without blend and white, if they drew.
    if (view.lifeShown)
    {
        LeaveTheBatch(context.sprites, Render::BlendMode::Opaque);
        context.paint.blend = Render::BlendMode::Opaque;
    }
    if (ports != nullptr && ports->show)
        ports->show(PartyLayer::Life, view);
    return {};
}

PartyPanels::PartyPanels(Kernel::WorldState& world, std::function<void(Protocol::Outgoing)> send,
                         const PartyWindowState* window)
    : m_world(world), m_send(std::move(send)), m_window(window)
{
}

Core::Expected<void, std::string> PartyPanels::Opened(Ui::PanelId /*id*/, std::uint32_t /*auxiliary*/,
                                                      const Ui::GameUiContext* /*frame*/)
{
    if (!m_send)
        return Core::Unexpected(std::string("0x659aa0: abrir la party pide la lista (C1 03 42) sin el cable"));
    m_world.Hud().partyCount = 0;
    m_send(Protocol::Party::WritePartyListRequest());
    return {};
}

Core::Expected<void, std::string> PartyPanels::Draw(Ui::PanelId /*window*/, Ui::GameHudContext& context,
                                                    Ui::PanelRegistry& panels)
{
    // 0x5f7474: 0x5f0be0(0x1c2, 0), which starts with its IsOpen.
    return DrawThePartyWindow(context, panels, PartyWindowLeft, 0, m_window == nullptr ? nullptr : &m_window->ports);
}

} // namespace Client::Party

#include "Hud/GameHover.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Hud/WorldLabelsView.h"
#include "Maps/MapId.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Actors/ActorName.h"
#include "Kernel/ActorState.h"
#include "Chat/ChatBubbles.h"
#include "Tooltips/FloorItemNames.h"
#include "Kernel/DrawTailState.h"
#include "Social/PersonalShopTitles.h"
#include "Ui/HudText.h"
#include "Render/Frame/ITextDrawer.h" // IWYU pragma: keep (ITextDrawer as ITextMeasure)
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Hud
{
namespace
{
// 0x5bbbd0..0x5bbbd8: Chaos Castle.
using Maps::IsChaosCastle;
// 0x6c9ccc.
constexpr std::string_view WebzenWord = "webzen";
// A monster's +0x88.
using Kernel::MonsterKind;
constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr std::int32_t NoTarget = -1;

// What a frame's fill writes: the view, and the kind that the next name without a colour takes.
struct HoverFill
{
    GameHoverContext& context;
    WorldNamesView& view;
    // The hover's glColor3f, white.
    Tooltips::FloorNameKind inForce = Tooltips::FloorNameKind::White;
};

// 0x557170(+0x1d9, 0x78abb3c or 0x78abb40, character, 0, −1): the name alone, with the empty .bss text.
Core::Expected<void, std::string> NameBubble(GameHoverContext& context, std::int32_t index)
{
    const Kernel::ActorState& actor = context.world.Actors()[static_cast<std::size_t>(index)];
    return Chat::AddChatBubble(
        context.world, context.chat,
        Chat::ChatBubbleMeasure{.measure = context.measure, .screen = context.sprites.Screen(), .texts = context.texts},
        Actors::ChatNameOf(actor), "", static_cast<std::size_t>(index), Chat::ChatBubbleMode::Chat);
}

// 0x5bbc9e..0x5bbd2f: the chosen character.
Core::Expected<void, std::string> CharacterName(HoverFill& fill, std::int32_t index)
{
    GameHoverContext& context = fill.context;
    const Kernel::ActorState& actor = context.world.Actors()[static_cast<std::size_t>(index)];
    if (actor.kind != MonsterKind)
    {
        // 0x5bbd06..0x5bbd15: with its shop's sign in view (0x451770), nothing; otherwise, the name bubble.
        if (Social::ShopTitleShown(context.world.PersonalShop(), static_cast<std::size_t>(index)))
            return {};
        return NameBubble(context, index);
    }
    // 0x5bbcbb..0x5bbcd4: GetTextExtentPointA of the name, which is not used.
    context.hud.textColors = WorldTextColors;
    // 0x5bbcf1..0x5bbcf9: 0x5bb8d0, with its queries, and the half with CDQ and SAR, toward 0.
    const std::int32_t worldWidth = Ui::PanelRegistry(context.world, context.random).WorldWidth();
    // Centered on the world, on the screen's top edge: the Hud's top variant (ADR 0031 decision 10), whose size the
    // measures take.
    const Render::CanvasScope top(context.sprites, Render::Canvas::HudTop);
    const std::string name = Actors::ChatNameOf(actor);
    Ui::NoteHudLine(context.measure, context.sprites.Screen(), context.hud, name);
    fill.view.monster = {.shown = true,
                         .text = Core::DecodeWindows1252(name),
                         .center = worldWidth / 2,
                         .bold = context.hud.dcFont == Render::Text::FontKind::Bold};
    return {};
}

// 0x5ba790 on entry `index` of 0x77f46c8.
Core::Expected<void, std::string> FloorItemName(HoverFill& fill, std::int32_t index, bool atTheItem,
                                                std::string_view where)
{
    GameHoverContext& context = fill.context;
    const auto& items = context.tail.floorItems;
    if (index < 0 || static_cast<std::size_t>(index) >= items.size())
        return Core::Unexpected(std::format("{}: el ítem del piso {} está fuera de la tabla 0x77f46c8", where, index));
    if (context.names == nullptr)
        return Core::Unexpected(
            std::format("{}: el nombre del ítem {} del piso (0x5ba790) sin sus tablas", where, index));
    auto named =
        Tooltips::FloorItemNameOf(*context.names, items[static_cast<std::size_t>(index)], atTheItem, fill.inForce);
    if (!named.HasValue())
        return Core::Unexpected(named.Error());
    fill.view.floor.push_back(std::move(named).Value());
    return {};
}

// 0x5bbd6a..0x5bbde7: Alt.
Core::Expected<void, std::string> FloorItemNames(HoverFill& fill)
{
    GameHoverContext& context = fill.context;
    if (Ui::LatchTheKey(context.altLatch, context.altDown))
        context.altNames = context.altNames == 0 ? 1 : 0;
    if (context.altNames == 0 && !context.altDown)
        return {};
    const auto& items = context.tail.floorItems;
    for (std::size_t index = 0; index < items.size(); ++index)
    {
        // 0x5bbda7..0x5bbdbc: alive (+0x44 of the 0x220-byte entry at 0x77f46d0), in view (+0x1b0) and not the chosen
        // one.
        if (!items[index].alive || !items[index].seen || static_cast<std::int32_t>(index) == context.targets[0])
            continue;
        if (auto named = FloorItemName(fill, static_cast<std::int32_t>(index), true, "0x5bbdd2"); !named.HasValue())
            return named;
    }
    return {};
}

Core::Expected<void, std::string> FillTheHover(HoverFill& fill)
{
    GameHoverContext& context = fill.context;
    Kernel::WorldState& world = context.world;
    const std::int32_t floorItem = context.targets[0];
    const std::int32_t npc = context.targets[1];
    const std::int32_t character = context.targets[2];
    const std::int32_t pickedOther = context.targets[4];
    // 0x5bbbc6..0x5bbc0a.
    const Kernel::ActorState& hero = world.Hero();
    if (IsChaosCastle(world.CurrentMap()) && !Actors::ActorNameContains(hero, WebzenWord) &&
        (npc != NoTarget || character != NoTarget))
        return {};
    // 0x5bbc10..0x5bbc2c.
    context.hud.durabilityWarning = 1;
    context.sprites.SetColor(White);
    context.sprites.SetBlend(Render::BlendMode::Opaque);
    if (npc != NoTarget)
    {
        if (auto named = NameBubble(context, npc); !named.HasValue())
            return named;
    }
    else if (character != NoTarget && pickedOther == NoTarget)
    {
        if (auto named = CharacterName(fill, character); !named.HasValue())
            return named;
    }
    else if (floorItem != NoTarget)
    {
        // 0x5bbd31..0x5bbd62: at the mouse.
        if (auto named = FloorItemName(fill, floorItem, false, "0x5bbd62"); !named.HasValue())
            return named;
    }
    return FloorItemNames(fill);
}
} // namespace

Core::Expected<void, std::string> ShowTheHover(GameHoverContext& context, const WorldLabelPorts* ports)
{
    WorldNamesView view;
    HoverFill fill{.context = context, .view = view};
    auto filled = FillTheHover(fill);
    if (!filled.HasValue())
        view = {};
    if (ports != nullptr && ports->showTheNames)
        ports->showTheNames(view);
    return filled;
}
} // namespace Client::Hud

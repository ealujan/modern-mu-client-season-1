#include "CastleSiege/SiegeBattleUiState.h"
#include "CastleSiege/SiegePanelState.h"
#include "CastleSiege/SiegeView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Kernel/ActorState.h"
#include "Kernel/MouseState.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Text/FontSet.h"
#include "Render/TextureSlot.h"
#include "Ui/Widget.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/SiegeScenes.h"

#include "Core/Windows1252BestFit.h"
#include "Gui/PartyWindows.h"
#include "Ui/HelpView.h"

#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "Protocol/Party/Party.h"
#include "Social/In/SocialReplies.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Hud/GameHud.h"
#include "Hud/ModuleStates.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Render/PackedColor.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/DialogScenes.h"
#include "support/EventMaps.h"
#include "support/FontRecord.h"
#include "support/StageSeam.h"
#include "Chat/ChatViews.h"
#include "FrontEnd/SelectionInventory.h"
#include "Hud/HeroNoticesView.h"
#include "Hud/BarView.h"
#include "Ui/SlidesView.h"
#include "Party/PartyView.h"
#include "Kernel/WindowLayouts.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/InventoryScenes.h"
#include "support/RecordingSink.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <set>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::uint32_t Seed = 0x5eed51e6u;

std::string ClockText(const CastleSiege::SiegeBattleUiState::Clock& clock)
{
    return std::format("clock={},{} at={},{} blink={} blinkTime={:08x} tick={:08x}", clock.hours, clock.minutes,
                       clock.x, clock.y, clock.blink, std::bit_cast<std::uint32_t>(clock.blinkTime), clock.tick);
}

std::string HoldersText(const CastleSiege::CastleSiegeState& castle)
{
    if (!castle.castleSiegeInfo)
        return "-";
    std::string bytes;
    for (const std::uint8_t byte : *castle.castleSiegeInfo)
        bytes += std::format("{:02x}", byte);
    return bytes;
}

std::string ControlsText(const Kernel::WorldState& world)
{
    const CastleSiege::SiegeBattleUiState& ui = world.States().castleSiege.siegeBattleUi;
    return std::format("weapon={},{},{} gate={},{:x},{}", world.Panels().delegated.siegeWeapon, ui.weaponChoice,
                       ui.weaponKey, world.Panels().delegated.siegeGate, ui.gateState, ui.gateKey);
}

std::string SkillText(const Kernel::WorldState& world)
{
    const Kernel::ActorState& hero = world.Hero();
    return std::format("role={} skill={},{},{},{} pressed={}", hero.byte360, hero.byte371, hero.byte372,
                       hero.skillIndex, hero.byte373, world.States().castleSiege.siegeBattleUi.skillPressed);
}

std::string PanelText(const CastleSiege::CastleSiegeState& castle)
{
    const CastleSiege::SiegePanelState& panel = castle.siegePanel;
    std::string marks;
    for (const auto& mark : panel.status)
        marks += std::format("{},{},{},{},{};", mark[0], mark[1], mark[2], mark[3], mark[4]);
    std::string members;
    for (const auto& member : panel.members)
        members += std::format("{},{},{};", member[0], member[1], member[2]);
    return std::format("panel={} at={},{} offset={},{} page={} visible={} alpha={:08x} marks={} members={}:{} "
                       "chosen={} target={},{} command={} ttl={}",
                       castle.siegePanelKind ? std::format("{}", *castle.siegePanelKind) : std::string("-"), panel.x,
                       panel.y, panel.offsetX, panel.offsetY, panel.page, panel.visible,
                       std::bit_cast<std::uint32_t>(panel.alpha), marks, panel.membersHidden,
                       members.empty() ? std::string("-") : members, panel.selected, panel.targetX, panel.targetY,
                       panel.command, panel.targetTtl);
}

std::string StateText(const Kernel::WorldState& world)
{
    const Kernel::HudState& hud = world.Hud();
    const CastleSiege::CastleSiegeState& castle = world.States().castleSiege;
    const Kernel::MouseState& mouse = world.Mouse();
    const Ui::GameUiState& ui = world.GameUi();
    return std::format("{} {} {} {} holders={} click={},{},{} onUi={} wheel={} font={} colors={:08x},{:08x}",
                       ClockText(castle.siegeBattleUi.clock), ControlsText(world), SkillText(world), PanelText(castle),
                       HoldersText(castle), mouse.pendingClick ? 1 : 0, mouse.leftHeld ? 1 : 0, ui.rightClick ? 1 : 0,
                       ui.mouseOnUi, ui.wheel, static_cast<int>(hud.dcFont), Render::BitsOf(hud.textColors.text),
                       Render::BitsOf(hud.textColors.background));
}

// What a piece's drawing draws on: a batch, the fake letters and the HUD's context over the world.
struct Canvas2d
{
    Crt::CrtRandom random{Seed};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FontRecord fonts;
    // The fake letters, which also keep each text's font.
    std::unique_ptr<Render::Text::IGlyphRasterizer> letters{
        std::move(fonts.Letters()(Render::ScreenLayout::For({1920, 1080}))).Value()};
    FakeTextureStore store;
    Render::Text::TextCache cache{*letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer drawer{cache, sprites, log};
    DialogTextTap text{drawer};

    [[nodiscard]] std::vector<DrawnVertex> Vertices()
    {
        return VerticesOf(sprites, [this](std::optional<Render::TextureSlot> slot)
                          { return InventoryTextureName(store, slot); });
    }
};
std::string Hex(std::string_view bytes)
{
    std::string hex;
    for (const char byte : bytes)
        hex += std::format("{:02x}", static_cast<std::uint8_t>(byte));
    return hex;
}

// Each of the `texts` (their bytes in hex) as the name of its font and its bytes.
std::string FontsOf(const FontRecord& fonts, const std::vector<std::string>& texts)
{
    std::string named;
    for (const std::string& drawn : fonts.Drawn())
    {
        const std::size_t colon = drawn.find(": ");
        const std::string hex = Hex(std::string_view(drawn).substr(colon + 2));
        if (std::ranges::find(texts, hex) != texts.end())
            named += drawn.substr(0, colon) + ":" + hex + ",";
    }
    return named.empty() ? std::string("-") : named;
}

// The skill bar asks for the tooltip through a plain function: what it was asked, with the batch it would draw on.
std::string& TooltipAsked()
{
    static std::string asked;
    return asked;
}

Core::Expected<void, std::string> KeepTheTooltip(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                 std::int32_t slot, std::int32_t skill)
{
    // The quads drawn by then: the tooltip goes between the bar and its help.
    const std::size_t quads =
        VerticesOf(context.sprites, [](std::optional<Render::TextureSlot>) { return std::string(); }).size() / 6;
    TooltipAsked() = std::format(" tooltip={},{},{},{} quads={} {}", x, y, slot, skill, quads,
                                 HandOffText(HandOffOf(context.sprites)));
    return {};
}
} // namespace

namespace Packets
{
std::vector<std::byte> SiegeActive(bool active)
{
    const std::array<std::uint8_t, 1> body{static_cast<std::uint8_t>(active ? 1 : 0)};
    return Castle(0x17, body);
}

std::vector<std::byte> SiegeSide(std::uint8_t side)
{
    const std::array<std::uint8_t, 1> body{side};
    return Castle(0x19, body);
}

std::vector<std::byte> GateOpen(std::uint16_t key)
{
    const std::array<std::uint8_t, 3> body{1, static_cast<std::uint8_t>(key >> 8u), static_cast<std::uint8_t>(key)};
    return Castle(0x11, body);
}

std::vector<std::byte> SiegeTime(std::uint8_t hours, std::uint8_t minutes)
{
    const std::array<std::uint8_t, 2> body{hours, minutes};
    return Castle(0x1e, body);
}

std::vector<std::byte> SwitchHolder(const SwitchHolderFields& fields)
{
    // From pkt[4]: the key high byte first, shown, side, the guild's 8 bytes, the name's 10 and a 0.
    std::array<std::uint8_t, 23> body{static_cast<std::uint8_t>(fields.key >> 8u),
                                      static_cast<std::uint8_t>(fields.key), fields.shown, fields.side};
    std::copy_n(fields.guild.begin(), std::min<std::size_t>(fields.guild.size(), 8), body.begin() + 4);
    std::copy_n(fields.name.begin(), std::min<std::size_t>(fields.name.size(), 10), body.begin() + 12);
    return Castle(0x20, body);
}
} // namespace Packets

std::array<EdgePoint, 8> EdgesOf(int left, int top, int right, int bottom)
{
    const int x = (left + right) / 2;
    const int y = (top + bottom) / 2;
    return {{{"izquierda-fuera", {left - 1, y}},
             {"izquierda-dentro", {left, y}, true},
             {"derecha-fuera", {right + 1, y}},
             {"derecha-dentro", {right, y}, true},
             {"arriba-fuera", {x, top - 1}},
             {"arriba-dentro", {x, top}, true},
             {"abajo-fuera", {x, bottom + 1}},
             {"abajo-dentro", {x, bottom}, true}}};
}

void SiegeScene::TheWorld()
{
    m_savedUi = m_world->GameUi();
    m_savedMouse = m_world->Mouse();
    m_savedHud = m_world->Hud();
    m_savedHero = m_world->Hero();
    m_savedGuild = m_world->GuildDirectory();
    m_savedSkillCount = m_world->OwnCharacter().byte6a;
    for (std::size_t at = 0; at < m_savedSkills.size(); ++at)
        m_savedSkills[at] = m_world->OwnCharacter().SkillAt(at).value_or(0);
}

void SiegeScene::Click(Ui::Point point, Render::Canvas canvas)
{
    const Render::CanvasTransform on = Render::ScreenLayout::For(m_shown).Transform(canvas);
    MoveToPixel(on.X(static_cast<float>(point.x) + 0.5f), on.Y(static_cast<float>(point.y) + 0.5f));
    Run("click move");
    Button(Input::MouseButton::Left, true);
    Run("click down");
    Button(Input::MouseButton::Left, false);
    Run("click up");
}

std::uint8_t SiegeScene::CostOfTheSkill() const
{
    const auto record = m_data->skills->Record(m_world->Hero().byte371);
    EXPECT_TRUE(record.has_value());
    return record ? std::to_integer<std::uint8_t>((*record)[0x33]) : std::uint8_t{0};
}

void SiegeScene::Clear()
{
    Kernel::WorldState& world = *m_world;
    world.Panels() = Ui::PanelState{};
    CastleSiege::CastleSiegeState& castle = world.States().castleSiege;
    castle.siegeBattleUi = {};
    castle.siegePanel = {};
    Stand(SiegeHomeX, SiegeHomeY);
    MoveTo(100.5f, 100.5f, Render::Canvas::Right);
    Run("cleared");
    castle.castleSiegeInfo.reset();
    Packet(Packets::SiegeActive(false));
    world.GameUi() = m_savedUi;
    world.Mouse() = m_savedMouse;
    world.Hud() = m_savedHud;
    // A chaos box only constructed counts as full and keeps the inventory open. A rand() of its own.
    Crt::CrtRandom selection;
    FrontEnd::ClearSelectionInventory(world, world.States().chaosMix, selection);
    world.GuildDirectory() = m_savedGuild;
    Kernel::ActorState& hero = world.Hero();
    hero.guildStatus = 0xff;
    hero.word1f2 = 0xffff;
    hero.flags78 = m_savedHero.flags78;
    hero.byte360 = m_savedHero.byte360;
    hero.byte371 = m_savedHero.byte371;
    hero.byte372 = 0;
    hero.byte373 = 0xff;
    hero.skillIndex = m_savedHero.skillIndex;
    hero.characterClass = m_savedHero.characterClass;
    for (std::size_t at = 0; at < m_savedSkills.size(); ++at)
        world.OwnCharacter().SetSkillAt(at, m_savedSkills[at]);
    world.OwnCharacter().byte6a = m_savedSkillCount;
    for (const std::size_t index : m_placed)
        world.Actors()[index] = Kernel::ActorState{};
    m_placed.clear();
    inputs = {};
}

namespace
{
// Stands in for the scene's documents while a piece is drawn on a batch of its own: it keeps what each layer of the
// siege's controls shows and says a document showed it. The minimap stays the game's, and goes to the port that was
// there.
class HoldingPorts
{
public:
    HoldingPorts(CastleSiege::CastleSiegeState& castle, HeldSiegeViews& held)
        : m_castle(castle), m_saved(castle.siegePorts)
    {
        m_ports.show = [this, &held](CastleSiege::SiegeLayer layer, const CastleSiege::SiegeViews& views)
        {
            if (layer == CastleSiege::SiegeLayer::Panel)
                return m_saved != nullptr && m_saved->show && m_saved->show(layer, views);
            Keep(held, layer, views);
            return true;
        };
        m_castle.siegePorts = &m_ports;
    }
    ~HoldingPorts()
    {
        m_castle.siegePorts = m_saved;
    }
    HoldingPorts(const HoldingPorts&) = delete;
    HoldingPorts& operator=(const HoldingPorts&) = delete;
    HoldingPorts(HoldingPorts&&) = delete;
    HoldingPorts& operator=(HoldingPorts&&) = delete;

private:
    static void Keep(HeldSiegeViews& held, CastleSiege::SiegeLayer layer, const CastleSiege::SiegeViews& views)
    {
        using CastleSiege::SiegeLayer;
        if (layer == SiegeLayer::Weapon)
            held.weapon = *views.weapon;
        else if (layer == SiegeLayer::Gate)
            held.gate = *views.gate;
        else if (layer == SiegeLayer::Skill)
            held.skill = *views.skill;
        else if (layer == SiegeLayer::SkillHelp)
            held.help = *views.skill;
        else if (layer == SiegeLayer::Clock)
            held.clock = *views.clock;
        else
            held.holders = *views.holders;
        if (std::ranges::find(held.layers, layer) == held.layers.end())
            held.layers.push_back(layer);
    }

    CastleSiege::CastleSiegeState& m_castle;
    const CastleSiege::SiegePorts* m_saved;
    CastleSiege::SiegePorts m_ports;
};

// The layers a piece's turn shows.
bool IsOfThePiece(SiegePiece piece, CastleSiege::SiegeLayer layer)
{
    using CastleSiege::SiegeLayer;
    switch (piece)
    {
    case SiegePiece::Holders:
        return layer == SiegeLayer::SwitchHolders;
    case SiegePiece::Clock:
        return layer == SiegeLayer::Clock;
    case SiegePiece::Controls:
        return layer == SiegeLayer::Weapon || layer == SiegeLayer::Gate;
    case SiegePiece::Skill:
        return layer == SiegeLayer::Skill || layer == SiegeLayer::SkillHelp;
    case SiegePiece::Minimap:
        break;
    }
    return false;
}
// The texts the documents show, as the drawing that is gone put them out, in its order and with its fonts: after.txt
// holds their bytes.
class DocumentTexts
{
public:
    explicit DocumentTexts(std::vector<std::string>& drawn) : m_drawn(drawn) {}

    // As FontsOf names the fonts the fake letters were asked for: each text once, by font and bytes.
    [[nodiscard]] std::string Fonts() const
    {
        std::string named;
        for (const auto& [font, bytes] : m_fonts)
            named += std::format("{}:{},", font, Hex(bytes));
        return named;
    }

    void Of(const HeldSiegeViews& held, CastleSiege::SiegeLayer layer)
    {
        using CastleSiege::SiegeLayer;
        if (layer == SiegeLayer::Weapon)
            Of(held.weapon);
        else if (layer == SiegeLayer::Gate)
            Of(held.gate);
        else if (layer == SiegeLayer::SkillHelp)
            Help(held.help.help);
        else if (layer == SiegeLayer::SwitchHolders)
        {
            Help(held.holders.lines[0]);
            Help(held.holders.lines[1]);
        }
    }

private:
    void Put(Render::Text::FontKind font, const std::string& utf8)
    {
        const std::string bytes = Core::EncodeWindows1252Xp(utf8).value_or(std::string());
        m_drawn.push_back(Hex(bytes));
        m_fonts.emplace(std::string(GameGui::FontNameOf(font)), bytes);
    }
    void Text(Render::Text::FontKind font, const std::string& utf8)
    {
        if (!utf8.empty())
            Put(font, utf8);
    }
    void Help(const Ui::HelpView& help)
    {
        if (help.shown)
            Put(Render::Text::FontKind::Normal, help.text);
    }
    void Of(const CastleSiege::SiegeWeaponView& view)
    {
        if (view.mode == 0)
            return;
        if (view.mode == 1 || view.mode == 2)
            Text(Render::Text::FontKind::Bold, view.title);
        for (const CastleSiege::SiegeChoiceView& choice : view.choices)
            Text(view.font, choice.label);
        for (const std::string& note : view.notes)
            Text(view.font, note);
        Text(Render::Text::FontKind::BigBold, view.action);
        Help(view.closeHelp);
    }
    void Of(const CastleSiege::SiegeGateView& view)
    {
        if (!view.shown)
            return;
        Text(Render::Text::FontKind::Bold, view.title);
        for (const std::string& note : view.notes)
            Text(Render::Text::FontKind::Bold, note);
        Text(Render::Text::FontKind::BigBold, view.action);
        Help(view.closeHelp);
    }

    std::vector<std::string>& m_drawn;
    std::set<std::pair<std::string, std::string>> m_fonts;
};
} // namespace

CastleSiege::SiegeViews ViewsOf(const HeldSiegeViews& held, CastleSiege::SiegeLayer layer)
{
    return {.weapon = &held.weapon,
            .gate = &held.gate,
            .skill = layer == CastleSiege::SiegeLayer::SkillHelp ? &held.help : &held.skill,
            .clock = &held.clock,
            .holders = &held.holders};
}

SiegeDrawn SiegeScene::DrawThePiece(SiegePiece piece, Core::PixelSize screen)
{
    Kernel::WorldState& world = *m_world;
    Canvas2d canvas;
    canvas.sprites.Begin(screen);
    Ui::GameHudContext context = HudContextOf(world, canvas.random, canvas.sound, canvas.sprites, canvas.text);
    context.texts = &*m_data->text;
    context.items = &m_data->items->table;
    context.skills = &*m_data->skills;
    context.mouse = inputs.mouse;
    context.worldClock = inputs.worldClock;
    CastleSiege::CastleSiegeState& castle = world.States().castleSiege;
    context.tickCount = castle.siegeBattleUi.clock.tick + inputs.elapsed;
    SiegeDrawn drawn;
    const HoldingPorts holding(castle, drawn.shown);
    // The holders' rand(): what the HUD with the object spends over the HUD without it.
    std::uint64_t holdersRandoms = 0;
    switch (piece)
    {
    case SiegePiece::Minimap:
        DrawTheMinimapInto(canvas.sprites, canvas.text, canvas.random, canvas.sound);
        drawn.vertices = canvas.Vertices();
        break;
    case SiegePiece::Skill:
    {
        TooltipAsked().clear();
        const Ui::HudCanvasScope hud(context, Render::Canvas::Hud);
        const auto done = CastleSiege::DrawTheBattleSkill(context, castle, KeepTheTooltip);
        EXPECT_TRUE(done.HasValue()) << done.Error();
        drawn.vertices = canvas.Vertices();
        break;
    }
    case SiegePiece::Controls:
    {
        // The weapon's window sets no blend before its background: the state says with which one the batch enters
        // stage 18.
        canvas.sprites.SetBlend(inputs.entered);
        context.hud.textColors.text = Render::PackedColor{0xffff8080u};
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        // The turn of the panels' table that draws both.
        Ui::IPanel* windows = world.PanelTable().WindowOf(Ui::SiegeWeaponPanel);
        EXPECT_NE(windows, nullptr);
        if (windows == nullptr)
            return drawn;
        Ui::PanelRegistry panels(world, canvas.random);
        const auto done = windows->Draw(Ui::SiegeWeaponPanel, context, panels);
        EXPECT_TRUE(done.HasValue()) << done.Error();
        drawn.vertices = canvas.Vertices();
        break;
    }
    case SiegePiece::Holders:
    {
        // Stage 4 has no door of its own: the whole HUD with the object and without it. Its quads are the batch's
        // first, before every other stage's.
        const auto held = castle.castleSiegeInfo;
        castle.castleSiegeInfo.reset();
        Canvas2d without;
        without.sprites.Begin(screen);
        without.sprites.SetBlend(Render::BlendMode::Opaque);
        canvas.sprites.SetBlend(Render::BlendMode::Opaque);
        Ui::GameHudContext other = HudContextOf(world, without.random, without.sound, without.sprites, without.text);
        other.texts = context.texts;
        other.items = context.items;
        other.skills = context.skills;
        other.mouse = context.mouse;
        other.worldClock = context.worldClock;
        other.tickCount = context.tickCount;
        const auto plain = Hud::DrawTheHud(other, Session::HudModuleStatesOf(world));
        EXPECT_TRUE(plain.HasValue()) << plain.Error();
        castle.castleSiegeInfo = held;
        const auto done = Hud::DrawTheHud(context, Session::HudModuleStatesOf(world));
        EXPECT_TRUE(done.HasValue()) << done.Error();
        const std::vector<DrawnVertex> all = canvas.Vertices();
        const std::vector<DrawnVertex> rest = without.Vertices();
        EXPECT_GE(all.size(), rest.size());
        if (all.size() < rest.size())
            return drawn;
        // They stand where the two differ first: after the sand of the siege, if it is on.
        const std::size_t own = all.size() - rest.size();
        const auto first = static_cast<std::size_t>(std::ranges::mismatch(rest, all).in1 - rest.begin());
        const auto from = all.begin() + static_cast<std::ptrdiff_t>(first);
        drawn.vertices.assign(from, from + static_cast<std::ptrdiff_t>(own));
        EXPECT_TRUE(std::equal(rest.begin() + static_cast<std::ptrdiff_t>(first), rest.end(),
                               from + static_cast<std::ptrdiff_t>(own)));
        std::vector<std::string> texts = canvas.text.drawn;
        for (const std::string& text : without.text.drawn)
        {
            if (const auto found = std::ranges::find(texts, text); found != texts.end())
                texts.erase(found);
        }
        canvas.text.drawn = std::move(texts);
        holdersRandoms = RandomsBetween(without.random.State(), canvas.random.State());
        break;
    }
    case SiegePiece::Clock:
    {
        const Ui::HudCanvasScope hud(context, Render::Canvas::Hud);
        CastleSiege::DrawTheBattleClock(context, castle);
        drawn.vertices = canvas.Vertices();
        break;
    }
    }
    std::erase_if(drawn.shown.layers, [piece](CastleSiege::SiegeLayer layer) { return !IsOfThePiece(piece, layer); });
    drawn.out = piece == SiegePiece::Holders ? SeamsOfTheHud(piece, screen).out : HandOffOf(canvas.sprites);
    // The documents' pieces draw no text on this batch: theirs are the views'.
    DocumentTexts documentTexts(canvas.text.drawn);
    for (const CastleSiege::SiegeLayer layer : drawn.shown.layers)
        documentTexts.Of(drawn.shown, layer);
    std::string texts;
    for (const std::string& text : canvas.text.drawn)
        texts += text + ",";
    const std::string randoms = piece == SiegePiece::Holders ? std::format("+{}", holdersRandoms)
                                                             : std::format("{:08x}", canvas.random.State());
    const std::string documentFonts = documentTexts.Fonts();
    drawn.after = std::format("rand={} {} fonts={} texts={}", randoms, StateText(world),
                              documentFonts.empty() ? FontsOf(canvas.fonts, canvas.text.drawn) : documentFonts,
                              texts.empty() ? "-" : texts);
    if (piece == SiegePiece::Skill)
        drawn.after += TooltipAsked();
    return drawn;
}

namespace
{
// Stands before the windows of the siege weapon's and the gate's turn: tells when it starts and returns.
class ControlsSeam final : public Ui::IPanel
{
public:
    ControlsSeam(Kernel::WorldState& world, std::function<void()> entered, std::function<void()> left)
        : m_world(world), m_inner(world.PanelTable().WindowOf(Ui::SiegeWeaponPanel)), m_entered(std::move(entered)),
          m_left(std::move(left))
    {
        m_world.PanelTable().RegisterTheWindows(Ui::SiegeWeaponPanel, *this);
    }
    ~ControlsSeam() override
    {
        m_world.PanelTable().RegisterTheWindows(Ui::SiegeWeaponPanel, *m_inner);
    }
    ControlsSeam(const ControlsSeam&) = delete;
    ControlsSeam& operator=(const ControlsSeam&) = delete;
    ControlsSeam(ControlsSeam&&) = delete;
    ControlsSeam& operator=(ControlsSeam&&) = delete;

    [[nodiscard]] Core::Expected<void, std::string> Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                         Ui::PanelRegistry& panels) override
    {
        m_entered();
        auto drawn = m_inner->Draw(window, context, panels);
        m_left();
        return drawn;
    }

private:
    Kernel::WorldState& m_world;
    Ui::IPanel* m_inner;
    std::function<void()> m_entered;
    std::function<void()> m_left;
};
} // namespace

SiegeSeams SiegeScene::SeamsOfTheHud(SiegePiece piece, Core::PixelSize screen)
{
    Kernel::WorldState& world = *m_world;
    Canvas2d canvas;
    canvas.sprites.Begin(screen);
    canvas.sprites.SetBlend(Render::BlendMode::Opaque);
    Ui::GameHudContext context = HudContextOf(world, canvas.random, canvas.sound, canvas.sprites, canvas.text);
    context.texts = &*m_data->text;
    context.items = &m_data->items->table;
    context.skills = &*m_data->skills;
    context.mouse = inputs.mouse;
    context.worldClock = inputs.worldClock;
    context.tickCount = world.States().castleSiege.siegeBattleUi.clock.tick + inputs.elapsed;
    // The draw counts and frees things in the world: it goes back as it was.
    const CastleSiege::SiegeBattleUiState savedUi = world.States().castleSiege.siegeBattleUi;
    const CastleSiege::SiegePanelState savedPanel = world.States().castleSiege.siegePanel;
    const auto savedHolders = world.States().castleSiege.castleSiegeInfo;
    SiegeSeams seams;
    const HoldingPorts holding(world.States().castleSiege, seams.shown);
    std::optional<BatchHandOff> in;
    std::optional<BatchHandOff> out;
    const auto read = [&canvas](std::optional<BatchHandOff>& into) { into = HandOffOf(canvas.sprites); };

    Party::PartyPorts& party = world.States().partyWindow.ports;
    Chat::ChatPorts& chat = world.States().chat.ports;
    const Party::PartyPorts savedParty = party;
    const Chat::ChatPorts savedChat = chat;
    Hud::HeroNoticesPorts notices;
    Ui::SlidesPorts slides;
    Hud::BarPorts bar;
    party = {};
    chat = {};
    bar.inZone = [](std::string_view, int) { return false; };
    bar.box = [](std::string_view, int) { return std::optional<Kernel::LayoutBox>(); };
    switch (piece)
    {
    case SiegePiece::Holders:
        // Stage 3 ends at the party's port and stage 6 starts at the icons': the health bars between them are empty.
        party.show = [&](Party::PartyLayer layer, const Party::PartyView&)
        {
            if (layer == Party::PartyLayer::Life)
                read(in);
        };
        notices.show = [&](Hud::HeroNoticeLayer layer, const Hud::HeroNoticesView&)
        {
            if (layer == Hud::HeroNoticeLayer::Icons)
                read(out);
        };
        break;
    case SiegePiece::Clock:
        // Stage 15's banner leaves the batch as it was when it has nothing to show, and the log is the next piece.
        slides.show = [&](const Ui::SlidesView&) { read(in); };
        chat.place = [&](const Chat::ChatViews&, Chat::ChatLayer) -> std::optional<Chat::ChatPlace>
        {
            read(out);
            return std::nullopt;
        };
        break;
    case SiegePiece::Controls:
        break;
    case SiegePiece::Skill:
        // The meters are the last piece before stage 25. The main bar's first fill is the next to ask anything, before
        // it touches the batch.
        bar.show = [&](Hud::BarLayer layer, const Hud::BarView&)
        {
            if (layer == Hud::BarLayer::Medidores)
                read(in);
        };
        bar.inZone = [&](std::string_view, int)
        {
            if (in && !out)
                read(out);
            return false;
        };
        break;
    case SiegePiece::Minimap:
        // The bar's front is the last piece before stage 31, which ends the HUD.
        bar.show = [&](Hud::BarLayer layer, const Hud::BarView&)
        {
            if (layer == Hud::BarLayer::Frente)
                read(in);
        };
        break;
    }
    Hud::ModuleStates states = Session::HudModuleStatesOf(world);
    states.heroNotices = &notices;
    states.slides = &slides;
    states.bar = &bar;
    {
        std::optional<ControlsSeam> controls;
        std::optional<StageSeam> stage;
        if (piece == SiegePiece::Controls)
        {
            controls.emplace(world, [&] { read(in); }, [&] { read(out); });
            stage.emplace(world, [&] { seams.next = HandOffOf(canvas.sprites); });
        }
        const auto done = Hud::DrawTheHud(context, states);
        EXPECT_TRUE(done.HasValue()) << done.Error();
    }
    if (piece == SiegePiece::Minimap)
        read(out);
    party = savedParty;
    chat = savedChat;
    world.States().castleSiege.siegeBattleUi = savedUi;
    world.States().castleSiege.siegePanel = savedPanel;
    world.States().castleSiege.castleSiegeInfo = savedHolders;
    EXPECT_TRUE(in.has_value()) << "the HUD never got to the stage's entry";
    EXPECT_TRUE(out.has_value()) << "the HUD never got to the stage's exit";
    seams.in = in.value_or(BatchHandOff{});
    seams.out = out.value_or(BatchHandOff{});
    return seams;
}

void SiegeScene::DrawTheMinimapInto(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                    Crt::CrtRandom& random, std::optional<Audio::SoundId>& sound)
{
    Kernel::WorldState& world = *m_world;
    Ui::GameHudContext context = HudContextOf(world, random, sound, sprites, text);
    context.texts = &*m_data->text;
    context.items = &m_data->items->table;
    context.skills = &*m_data->skills;
    context.mouse = inputs.mouse;
    context.worldClock = inputs.worldClock;
    // The map's quad goes out with the blend the bar left, at stage 31.
    sprites.SetBlend(Render::BlendMode::Alpha);
    const Ui::HudCanvasScope right(context, Render::Canvas::Right);
    const auto done = CastleSiege::DrawTheBattlePanel(context, world.States().castleSiege);
    EXPECT_TRUE(done.HasValue()) << done.Error();
}

void FillTheField(SiegeScene& scene, int actors, bool everyOneAnEnemy)
{
    Kernel::WorldState& world = scene.MutableWorld();
    std::size_t index = 0;
    for (int at = 0; at < actors; ++at, ++index)
    {
        if (index == world.HeroIndex())
            ++index;
        Kernel::ActorState& actor = world.Actors()[index];
        constexpr std::array<std::uint8_t, 3> Kinds{1, 2, 4};
        actor = Kernel::ActorState{};
        actor.alive = true;
        actor.kind = Kinds.at(static_cast<std::size_t>(at % 3));
        actor.type = at % 7 == 1 ? 0x1a8 : 0;
        actor.flags78 = !everyOneAnEnemy && at % 2 == 0 ? 0x80000 : 0x400000;
        actor.cellX = static_cast<std::uint8_t>(64 + at * 37);
        actor.cellY = static_cast<std::uint8_t>(128 + at * 11);
        scene.Placed(index);
    }
}

std::string SiegeProbe(const GuiScene& scene)
{
    const Kernel::WorldState& world = scene.World();
    return std::format("open={:08x} {}", scene.OpenPanels(), StateText(world));
}

namespace
{
using Setup = std::function<void(SiegeScene&)>;

void Add(std::vector<SiegeState>& states, SiegePiece piece, std::string name, Setup setup, std::string sameAs = {})
{
    states.push_back({.name = std::move(name),
                      .piece = piece,
                      .open =
                          [setup = std::move(setup)](SiegeScene& scene)
                      {
                          scene.Clear();
                          setup(scene);
                      },
                      .sameAs = std::move(sameAs)});
}

// ---- The switch holders.
Setup Holding(std::vector<Packets::SwitchHolderFields> halves, std::uint8_t side = 0, std::uint8_t x = SiegeHomeX,
              std::uint8_t y = SiegeHomeY)
{
    return [halves = std::move(halves), side, x, y](SiegeScene& scene)
    {
        if (side != 0)
            scene.Packet(Packets::SiegeSide(side));
        for (const Packets::SwitchHolderFields& half : halves)
            scene.Packet(Packets::SwitchHolder(half));
        scene.Stand(x, y);
    };
}

void AddTheHolders(std::vector<SiegeState>& states)
{
    const Packets::SwitchHolderFields first{};
    const Packets::SwitchHolderFields second{.key = 0x13e, .side = 3, .guild = "Talas", .name = "Ombu"};
    const auto add = [&states](std::string name, Setup setup, std::string sameAs = {})
    { Add(states, SiegePiece::Holders, "interruptores-" + std::move(name), std::move(setup), std::move(sameAs)); };
    add("ninguno", Holding({}));
    add("primero", Holding({first}));
    add("segundo", Holding({second}));
    add("los-dos", Holding({first, second}));
    add("oculto", Holding({{.shown = 0}}), "interruptores-ninguno");
    // The hero's side (B2 19: 2, 3 and 4) gives the holder's name when it is the half's.
    add("del-bando-con-nombre", Holding({first, second}, 2));
    add("del-segundo-bando", Holding({first, second}, 3));
    add("de-otro-bando", Holding({first, second}, 4), "interruptores-los-dos");
    // The zone is x 150 to 200 and y 180 to 230, edges inside; outside the draw frees the object.
    add("borde-izquierdo", Holding({first}, 0, 150, 205), "interruptores-primero");
    add("borde-derecho", Holding({first}, 0, 200, 205), "interruptores-primero");
    add("borde-de-arriba", Holding({first}, 0, 175, 180), "interruptores-primero");
    add("borde-de-abajo", Holding({first}, 0, 175, 230), "interruptores-primero");
    add("fuera-izquierda", Holding({first}, 0, 149, 205), "interruptores-ninguno");
    add("fuera-derecha", Holding({first}, 0, 201, 205), "interruptores-ninguno");
    add("fuera-arriba", Holding({first}, 0, 175, 179), "interruptores-ninguno");
    add("fuera-abajo", Holding({first}, 0, 175, 231), "interruptores-ninguno");
    // As a player has them: the siege on. Its sand's additive blend does not reach stage 4: stage 2 sets its own.
    add(
        "con-asedio",
        [first, second](SiegeScene& scene)
        {
            scene.Packet(Packets::SiegeActive(true));
            Holding({first, second})(scene);
        },
        "interruptores-los-dos");
    add("nombres-de-10", Holding({{.guild = "Jacarand", .name = "Algarrobos"}}, 2));
    // A guild of 8 bytes has no 0 of its own: its text runs into the name's.
    add("gremio-de-8", Holding({{.guild = "Jacarand", .name = "Ceibo"}}));
}

// ---- The battle's clock.
constexpr std::uint32_t ClockTick = 1000;
struct Clock
{
    std::uint8_t hours = 1;
    std::uint8_t minutes = 5;
    std::uint32_t elapsed = 0;
    float worldClock = 0.0f;
};

Setup Timing(Clock wanted)
{
    return [wanted](SiegeScene& scene)
    {
        scene.Packet(Packets::SiegeActive(true));
        scene.Packet(Packets::SiegeTime(wanted.hours, wanted.minutes));
        // The packet's tick is the session's: the opener it calls fixes it, so that no state depends on the frames
        // run before it.
        CastleSiege::SetSiegeClock(scene.MutableWorld().States().castleSiege, wanted.hours, wanted.minutes, ClockTick);
        scene.inputs.elapsed = wanted.elapsed;
        scene.inputs.worldClock = wanted.worldClock;
    };
}

void AddTheClock(std::vector<SiegeState>& states)
{
    const auto add = [&states](std::string name, Setup setup, std::string sameAs = {})
    { Add(states, SiegePiece::Clock, "reloj-" + std::move(name), std::move(setup), std::move(sameAs)); };
    add("sin-asedio", [](SiegeScene&) {});
    add("al-reiniciar", [](SiegeScene& scene) { scene.Packet(Packets::SiegeActive(true)); });
    add("1h05", Timing({}));
    add("1h05-un-minuto-casi", Timing({.elapsed = 59999}), "reloj-1h05");
    add("1h05-un-minuto", Timing({.elapsed = 60000}));
    add("1h05-pide-prestada-la-hora", Timing({.elapsed = 6 * 60000}));
    add("horas-0", Timing({.hours = 0, .minutes = 30}));
    add("horas-0-pide-prestado", Timing({.hours = 0, .minutes = 0, .elapsed = 60000}));
    // The colon blinks: the draw toggles it more than 1000 ms of the world's clock after the last toggle.
    add("parpadeo-justo-antes", Timing({.worldClock = 1000.0f}), "reloj-1h05");
    add("parpadeo-apagado", Timing({.worldClock = 1001.0f}));
    add(
        "a-mano-parpadeo-encendido",
        [](SiegeScene& scene)
        {
            Timing({.worldClock = 2001.0f})(scene);
            // By hand: a colon already off.
            scene.MutableWorld().States().castleSiege.siegeBattleUi.clock.blink = 0;
        },
        "reloj-1h05");
    add(
        "a-mano-parpadeo-hacia-atras",
        [](SiegeScene& scene)
        {
            Timing({.worldClock = -1000.0f})(scene);
            // By hand: a world clock before the last toggle does not toggle.
        },
        "reloj-1h05");
    add(
        "a-mano-vuelta-del-tick",
        [](SiegeScene& scene)
        {
            Timing({})(scene);
            // By hand: the clock's tick 30 s before the counter wraps, the draw 30001 ms after zero.
            scene.MutableWorld().States().castleSiege.siegeBattleUi.clock.tick = 0xffffffffu - 29999u;
            scene.inputs.elapsed = 60001;
        },
        "reloj-1h05-un-minuto");
}
// ---- The siege weapon's and the gate's windows.
constexpr std::uint16_t ControlKey = 0x105;
// The choices' middles: modes 1 and 2 have a row at y 140 and one more under it.
constexpr std::array<Ui::Point, 3> CatapultChoices{{{486, 156}, {544, 156}, {602, 156}}};
constexpr std::array<Ui::Point, 2> TrapChoices{{{497, 161}, {592, 161}}};
constexpr Ui::Point LastChoice{545, 232};

struct Weapon
{
    std::uint8_t mode = 1;
    // The choice clicked, from 1; 0, none.
    std::uint8_t choice = 0;
    Ui::Point mouse{};
};

Setup Armed(Weapon wanted)
{
    return [wanted](SiegeScene& scene)
    {
        scene.Packet(Packets::SiegeWeaponOpen(ControlKey, wanted.mode));
        if (wanted.choice != 0)
        {
            const std::size_t row = wanted.mode == 1 ? CatapultChoices.size() : TrapChoices.size();
            const auto at = static_cast<std::size_t>(wanted.choice - 1);
            scene.Click(at >= row ? LastChoice : wanted.mode == 1 ? CatapultChoices.at(at) : TrapChoices.at(at));
        }
        scene.inputs.mouse = wanted.mouse;
    };
}

Setup Gated(Ui::Point mouse, bool opened = false)
{
    return [mouse, opened](SiegeScene& scene)
    {
        scene.Packet(Packets::GateOpen(ControlKey));
        if (opened)
        {
            // By hand: the gate's actor, which gives the state, is not in the scene.
            scene.MutableWorld().States().castleSiege.siegeBattleUi.gateState = 0x20000;
        }
        scene.inputs.mouse = mouse;
    };
}

Setup EnteredInAlpha(Setup setup)
{
    return [setup](SiegeScene& scene)
    {
        setup(scene);
        scene.inputs.entered = Render::BlendMode::Alpha;
    };
}

Setup InAParty(Setup setup)
{
    return [setup = EnteredInAlpha(std::move(setup))](SiegeScene& scene)
    {
        Protocol::Party::PartyList list;
        list.members.resize(2);
        RecordingSink sink;
        Core::Log log{sink, Core::LogLevel::Debug};
        Social::In::ApplyPartyList(list, scene.MutableWorld(), log);
        // Both out of view, so that the HUD draws no life bar over them.
        for (std::size_t at = 0; at < list.members.size(); ++at)
            scene.MutableWorld().Party().slots[at].actorIndex = -1;
        setup(scene);
    };
}

void AddTheControls(std::vector<SiegeState>& states)
{
    const auto add = [&states](std::string name, Setup setup, std::string sameAs = {})
    { Add(states, SiegePiece::Controls, std::move(name), std::move(setup), std::move(sameAs)); };
    add("arma-ninguna", [](SiegeScene&) {});
    for (const std::uint8_t mode : {std::uint8_t{1}, std::uint8_t{2}})
    {
        const std::uint8_t choices = mode == 1 ? 4 : 3;
        const std::string name = std::format("arma-{}", mode);
        add(name, Armed({.mode = mode}));
        for (std::uint8_t choice = 1; choice <= choices; ++choice)
        {
            const auto at = static_cast<std::size_t>(choice - 1);
            const Ui::Point middle = choice == choices ? LastChoice
                                     : mode == 1       ? CatapultChoices.at(at)
                                                       : TrapChoices.at(at);
            add(std::format("{}-elegida-{}", name, choice), Armed({.mode = mode, .choice = choice}));
            add(std::format("{}-encima-{}", name, choice), Armed({.mode = mode, .mouse = middle}));
        }
        add(name + "-ayuda-de-cerrar", Armed({.mode = mode, .mouse = {487, 407}}));
    }
    // The hover boxes' sides: the first choice of each mode, the big one and the close box.
    const auto hovers = [&add](const std::string& name, const std::array<EdgePoint, 8>& edges, const auto& setupAt,
                               const std::string& plain, const std::string& over)
    {
        for (const EdgePoint& edge : edges)
            add(std::format("{}-{}", name, edge.name), setupAt(edge.point), edge.inside ? over : plain);
    };
    const auto catapult = [](Ui::Point mouse) { return Armed({.mode = 1, .mouse = mouse}); };
    const auto trap = [](Ui::Point mouse) { return Armed({.mode = 2, .mouse = mouse}); };
    hovers("arma-1-borde-eleccion-1", EdgesOf(470, 140, 502, 172), catapult, "arma-1", "arma-1-encima-1");
    hovers("arma-2-borde-eleccion-1", EdgesOf(470, 140, 524, 182), trap, "arma-2", "arma-2-encima-1");
    hovers("arma-1-borde-eleccion-2", EdgesOf(528, 140, 560, 172), catapult, "arma-1", "arma-1-encima-2");
    hovers("arma-1-borde-eleccion-3", EdgesOf(586, 140, 618, 172), catapult, "arma-1", "arma-1-encima-3");
    hovers("arma-2-borde-eleccion-2", EdgesOf(565, 140, 619, 182), trap, "arma-2", "arma-2-encima-2");
    hovers("arma-2-borde-ultima", EdgesOf(500, 200, 590, 264), trap, "arma-2", "arma-2-encima-3");
    hovers("arma-1-borde-ultima", EdgesOf(500, 200, 590, 264), catapult, "arma-1", "arma-1-encima-4");
    hovers("arma-1-borde-cerrar", EdgesOf(470, 395, 493, 418), catapult, "arma-1", "arma-1-ayuda-de-cerrar");
    // The action does not light under the mouse.
    add("arma-1-accion-encima", Armed({.mode = 1, .choice = 1, .mouse = {545, 350}}), "arma-1-elegida-1");
    // A mode the client has no choices for.
    add("arma-3", Armed({.mode = 3}));
    // By hand: the weapon after a piece that left the batch in alpha, and after a real party.
    add("a-mano-arma-1-en-alpha", EnteredInAlpha(Armed({.mode = 1})));
    add("a-mano-arma-3-en-alpha", EnteredInAlpha(Armed({.mode = 3})));
    add("arma-1-elegida-1-con-grupo", InAParty(Armed({.mode = 1, .choice = 1})));
    add("compuerta-cerrada", Gated({}));
    add("a-mano-compuerta-abierta", Gated({}, true));
    add("compuerta-encima", Gated({545, 350}));
    add("compuerta-encima-bajo-el-dibujo", Gated({480, 380}), "compuerta-encima");
    add("a-mano-compuerta-abierta-encima", Gated({545, 350}, true));
    add("compuerta-ayuda-de-cerrar", Gated({487, 407}));
    const auto gate = [](Ui::Point mouse) { return Gated(mouse); };
    // The light's right side is off the screen: its two points there are never under a player's mouse.
    hovers("compuerta-borde-luz", EdgesOf(470, 325, 682, 388), gate, "compuerta-cerrada", "compuerta-encima");
    hovers("compuerta-borde-cerrar", EdgesOf(470, 395, 493, 418), gate, "compuerta-cerrada",
           "compuerta-ayuda-de-cerrar");
}
// ---- The battle skill's bar.
constexpr std::uint8_t MasterPost = 0x80;
constexpr std::uint8_t AssistantPost = 0x40;
constexpr std::uint8_t BattleMasterPost = 0x20;

struct Fighter
{
    std::uint8_t post = MasterPost;
    // B2 19's side: 1 the defender (role 12), 2 to 4 the attackers (roles 6 to 8).
    std::uint8_t side = 2;
    std::uint8_t points = 200;
    Ui::Point mouse{300, 300};
};

Setup Fighting(Fighter wanted)
{
    return [wanted](SiegeScene& scene)
    {
        Kernel::WorldState& world = scene.MutableWorld();
        Kernel::ActorState& hero = world.Hero();
        // By hand: the hero's post and guild, which the viewport's packets give, and the siege's skills in places 1 to
        // 8 of the list, which the F3 11 gives.
        hero.guildStatus = wanted.post;
        hero.word1f2 = 3;
        for (std::uint8_t at = 0; at < 8; ++at)
            world.OwnCharacter().SetSkillAt(at + 1U, static_cast<std::uint8_t>(0x42 + at));
        // And how many there are, without which the bar's step does nothing.
        world.OwnCharacter().byte6a = 8;
        scene.Packet(Packets::SiegeActive(true));
        scene.Packet(Packets::SiegeSide(wanted.side));
        Crt::CrtRandom random{Seed};
        CastleSiege::InitializeTheBattleSkill(world, random);
        scene.Packet(Packets::KillCount(wanted.points));
        scene.inputs.mouse = wanted.mouse;
    };
}

// The hero's skill, chosen by hand: the list's arrows change it in the steps (presses-skill.txt).
Setup WithSkill(Setup setup, std::uint8_t skill)
{
    return [setup = std::move(setup), skill](SiegeScene& scene)
    {
        setup(scene);
        scene.MutableWorld().Hero().byte371 = skill;
    };
}

// The points `short_` below the hero's skill's cost in Skill.bmd.
Setup WithPoints(Setup setup, std::uint8_t short_)
{
    return [setup = std::move(setup), short_](SiegeScene& scene)
    {
        setup(scene);
        const std::uint8_t cost = scene.CostOfTheSkill();
        scene.Packet(Packets::KillCount(static_cast<std::uint8_t>(cost - short_)));
    };
}

Setup Pressed(Setup setup, std::uint8_t arrow)
{
    return [setup = std::move(setup), arrow](SiegeScene& scene)
    {
        setup(scene);
        scene.MutableWorld().States().castleSiege.siegeBattleUi.skillPressed = arrow;
    };
}

void AddTheSkillBar(std::vector<SiegeState>& states)
{
    const auto add = [&states](std::string name, Setup setup, std::string sameAs = {})
    { Add(states, SiegePiece::Skill, "a-mano-skill-" + std::move(name), std::move(setup), std::move(sameAs)); };
    Add(states, SiegePiece::Skill, "skill-sin-asedio", [](SiegeScene&) {});
    add(
        "sin-gremio",
        [](SiegeScene& scene)
        {
            Fighting({})(scene);
            scene.MutableWorld().Hero().guildStatus = 0;
        },
        "skill-sin-asedio");
    const std::array<std::pair<std::string_view, std::uint8_t>, 3> posts{
        {{"maestro", MasterPost}, {"asistente", AssistantPost}, {"batalla", BattleMasterPost}}};
    for (std::uint8_t side = 1; side <= 4; ++side)
    {
        for (const auto& [post, status] : posts)
        {
            // The bar draws nothing of the role, and a master and an assistant start on the same skill.
            const bool fighter = std::string_view(post) == "batalla";
            const std::string root = fighter ? "a-mano-skill-bando-1-batalla" : "a-mano-skill-bando-1-maestro";
            const std::string name = std::format("bando-{}-{}", side, post);
            add(name, Fighting({.post = status, .side = side}), "a-mano-skill-" + name == root ? std::string{} : root);
        }
    }
    add("sin-puntos", Fighting({.points = 0}));
    for (std::uint8_t skill = 0x43; skill <= 0x49; ++skill)
    {
        const std::string same = skill == 0x43   ? "a-mano-skill-bando-1-batalla"
                                 : skill == 0x46 ? "a-mano-skill-bando-1-maestro"
                                                 : "";
        add(std::format("habilidad-{}", skill), WithSkill(Fighting({}), skill), same);
    }
    for (std::uint8_t arrow = 1; arrow <= 2; ++arrow)
    {
        add(std::format("flecha-{}", arrow), Pressed(Fighting({}), arrow));
        add(std::format("flecha-{}-sin-puntos", arrow), Pressed(Fighting({.points = 0}), arrow));
    }
    // The icon is x 25 to 43 and y 4 to 28; the help's box x 0 to 128 and y 10 to 42, both half open.
    add("tooltip", Fighting({.mouse = {25, 4}}));
    add("tooltip-y-ayuda", Fighting({.mouse = {30, 10}}));
    add("ayuda", Fighting({.mouse = {100, 41}}));
    add("fuera-de-la-ayuda", Fighting({.mouse = {100, 42}}), "a-mano-skill-bando-1-maestro");
    // The points at the skill's cost, which still uses it, and one below.
    add("puntos-justos", WithPoints(Fighting({}), 0));
    add("puntos-uno-menos", WithPoints(Fighting({}), 1));
}
// ---- The minimap's panel, at (489, 259) of the right edge: the zoom is x 616 to 640 and y 272 to 294, the opacity x
// 494 to 532 and y 287 to 303, the map x 512 to 640 and y 304 to 432, the rows x 492 to 511 every 17 from y 308.
constexpr std::uint8_t NoGuildStatus = 0xff;

struct Map
{
    // The panel's class: 0 without guild, 1 a member, 2 a master without union.
    std::uint8_t kind = 0;
    bool zoomedOut = false;
    int actors = 0;
    std::uint8_t x = SiegeHomeX;
    std::uint8_t y = SiegeHomeY;
    int opacityClicks = 0;
};

Ui::Point Row(int row)
{
    return {501, 317 + 17 * (row - 1)};
}

// The menu's order, 0 to 2, beside `row`.
Ui::Point Order(int row, int command)
{
    const int shift = row == 6 ? 18 : row == 7 ? 36 : 0;
    return {526, 317 + 17 * (row - 1) - shift + 18 * command};
}

Setup Mapping(Map wanted)
{
    return [wanted](SiegeScene& scene)
    {
        Kernel::WorldState& world = scene.MutableWorld();
        Kernel::GuildDirectory& guild = world.GuildDirectory();
        guild.heroGuildStatus = wanted.kind == 0 ? NoGuildStatus : wanted.kind == 1 ? std::uint8_t{0} : MasterPost;
        guild.heroGuildIndex = 3;
        guild.table[3].guildName = {'T', 'a', 'l', 'a', 's'};
        guild.table[3].unionName = {};
        world.Hero().guildStatus = guild.heroGuildStatus;
        // The hero's side, by which the dots are friends or enemies.
        scene.Packet(Packets::SiegeSide(2));
        const auto refreshed = CastleSiege::RefreshTheSiegePanel(world.States().castleSiege, guild, Maps::MapId{30});
        EXPECT_TRUE(refreshed.HasValue()) << refreshed.Error();
        scene.Stand(wanted.x, wanted.y);
        if (wanted.zoomedOut)
            scene.Click({628, 283});
        for (int click = 0; click < wanted.opacityClicks; ++click)
            scene.Click({513, 295});
        FillTheField(scene, wanted.actors);
    };
}

// Six marks by B2 1D, the numbers 1 to 6 with the states 3, 0, 1, 2, 3, 0 and 1 in turn: the number 0 is not drawn and
// the state 3 neither. The last mark drawn, whose size the chosen row's highlight takes, is number 6, of state 1.
Setup Marked(Setup setup, std::optional<std::uint8_t> flash = std::nullopt)
{
    return [setup = std::move(setup), flash](SiegeScene& scene)
    {
        setup(scene);
        for (std::uint8_t number = 0; number < 7; ++number)
        {
            const std::array<std::uint8_t, 4> body{number, static_cast<std::uint8_t>(90 + 20 * number),
                                                   static_cast<std::uint8_t>(80 + 15 * number),
                                                   static_cast<std::uint8_t>((number + 3) % 4)};
            scene.Packet(Packets::Castle(0x1d, body));
        }
        if (flash)
        {
            // By hand: what is left of the flash, which the draws count down from 100.
            for (auto& mark : scene.MutableWorld().States().castleSiege.siegePanel.status)
                mark[4] = *flash;
        }
    };
}

// 20 points of B6 and 20 members of BB. A BB's number arrives as one more than sent: 1 and 2 are cyan and yellow, and
// 3 has no color and keeps the one before.
Setup Peopled(Setup setup)
{
    return [setup = std::move(setup)](SiegeScene& scene)
    {
        setup(scene);
        std::vector<Packets::MinimapPointFields> points;
        std::vector<Packets::MinimapMemberFields> members;
        for (int at = 0; at < 20; ++at)
        {
            points.push_back({.x = static_cast<std::uint8_t>(at * 13), .y = static_cast<std::uint8_t>(90 + at * 7)});
            members.push_back({.index = static_cast<std::uint8_t>(at % 3),
                               .x = static_cast<std::uint8_t>(100 + at * 5),
                               .y = static_cast<std::uint8_t>(255 - at * 13)});
        }
        scene.Packet(Packets::MinimapPoints(points));
        scene.Packet(Packets::MinimapMembers(members));
    };
}

// One mark of that state, the last one drawn.
Setup MarkedAs(Setup setup, std::uint8_t markState)
{
    return [setup = std::move(setup), markState](SiegeScene& scene)
    {
        setup(scene);
        const std::array<std::uint8_t, 4> body{1, 150, 180, markState};
        scene.Packet(Packets::Castle(0x1d, body));
    };
}

// The row clicked, and its menu's order if any, with the mouse left at `mouse`.
Setup Ordering(Setup setup, int row, std::optional<int> command, Ui::Point mouse)
{
    return [setup = std::move(setup), row, command, mouse](SiegeScene& scene)
    {
        setup(scene);
        scene.Click(Row(row));
        if (command)
            scene.Click(Order(row, *command));
        scene.inputs.mouse = mouse;
    };
}

void AddTheMinimap(std::vector<SiegeState>& states)
{
    const auto add = [&states](std::string name, Setup setup, std::string sameAs = {})
    { Add(states, SiegePiece::Minimap, "minimapa-" + std::move(name), std::move(setup), std::move(sameAs)); };
    for (std::uint8_t kind = 0; kind < 3; ++kind)
    {
        for (const bool zoomedOut : {false, true})
        {
            const std::string name = std::format("{}-zoom-{}", kind, zoomedOut ? 2 : 1);
            // Without actors, marks or an order a member sees what one without guild does; a master too, with the rows.
            add(name, Mapping({.kind = kind, .zoomedOut = zoomedOut}),
                kind == 1 ? std::format("minimapa-0-zoom-{}", zoomedOut ? 2 : 1) : std::string{});
            add(name + "-5-actores", Mapping({.kind = kind, .zoomedOut = zoomedOut, .actors = 5}));
        }
    }
    add("0-zoom-1-399-actores", Mapping({.actors = 399}));
    add("1-zoom-1-399-actores", Mapping({.kind = 1, .actors = 399}));
    add("2-zoom-2-399-actores", Mapping({.kind = 2, .zoomedOut = true, .actors = 399}));
    const std::array<std::pair<std::string_view, Ui::Point>, 5> corners{
        {{"00", {0, 0}}, {"10", {255, 0}}, {"01", {0, 255}}, {"11", {255, 255}}, {"centro", {128, 128}}}};
    for (const bool zoomedOut : {false, true})
    {
        for (const auto& [name, at] : corners)
        {
            add(std::format("heroe-{}-zoom-{}", name, zoomedOut ? 2 : 1),
                Mapping({.zoomedOut = zoomedOut,
                         .x = static_cast<std::uint8_t>(at.x),
                         .y = static_cast<std::uint8_t>(at.y)}));
        }
    }
    for (int clicks = 1; clicks <= 3; ++clicks)
        add(std::format("opacidad-{}-clics", clicks), Mapping({.opacityClicks = clicks}));
    for (const std::uint8_t kind : {std::uint8_t{1}, std::uint8_t{2}})
    {
        add(std::format("{}-marcas", kind), Marked(Mapping({.kind = kind})));
        // The flash is sin(left / 5) + 1 on green and blue, which the batch cuts at 1: it shows only while the sine is
        // below 0, as with 24 left, and not on its first frame (100), its last (1) or after it.
        const std::string still = std::format("minimapa-{}-marcas", kind);
        add(std::format("a-mano-{}-marcas-destello", kind), Marked(Mapping({.kind = kind}), std::uint8_t{24}));
        add(std::format("a-mano-{}-marcas-al-final", kind), Marked(Mapping({.kind = kind}), std::uint8_t{1}), still);
        add(std::format("a-mano-{}-marcas-quietas", kind), Marked(Mapping({.kind = kind}), std::uint8_t{0}), still);
        add(std::format("{}-marcas-zoom-2", kind), Marked(Mapping({.kind = kind, .zoomedOut = true})));
    }
    add("2-miembros", Peopled(Mapping({.kind = 2})));
    add("2-miembros-zoom-2", Peopled(Mapping({.kind = 2, .zoomedOut = true})));
    for (int row = 1; row <= 7; ++row)
    {
        add(std::format("2-fila-{}", row), Ordering(Mapping({.kind = 2}), row, std::nullopt, {}));
        add(std::format("2-fila-{}-orden-encima", row),
            Ordering(Mapping({.kind = 2}), row, std::nullopt, Order(row, 1)));
    }
    for (int command = 0; command < 3; ++command)
    {
        add(std::format("2-orden-{}-en-la-mano", command), Ordering(Mapping({.kind = 2}), 2, command, {560, 350}));
        add(std::format("2-orden-{}-fuera-del-mapa", command), Ordering(Mapping({.kind = 2}), 2, command, {300, 300}),
            command == 0 ? std::string{} : std::string("minimapa-2-orden-0-fuera-del-mapa"));
    }
    add("2-zoom-2-campo-lleno", Peopled(Marked(
                                    [](SiegeScene& scene)
                                    {
                                        Mapping({.kind = 2, .zoomedOut = true})(scene);
                                        FillTheField(scene, 399, true);
                                    })));
    // The panel's opacity with a thing of each kind over it and a row chosen.
    add("2-todo-opacidad-05",
        Ordering(Peopled(Marked(Mapping({.kind = 2, .actors = 5, .opacityClicks = 2}))), 2, std::nullopt, {}));
    add("2-todo-opacidad-10", Ordering(Peopled(Marked(Mapping({.kind = 2, .actors = 5}))), 2, std::nullopt, {}));
    for (std::uint8_t markState = 0; markState < 3; ++markState)
    {
        add(std::format("2-marca-estado-{}-fila-2", markState),
            Ordering(MarkedAs(Mapping({.kind = 2}), markState), 2, std::nullopt, {}));
    }
    // The order in the hand, over x 489 to 640 and y 304 to 432.
    for (const EdgePoint& edge : EdgesOf(489, 304, 640, 432))
    {
        add(std::format("2-orden-0-borde-{}", edge.name), Ordering(Mapping({.kind = 2}), 2, 0, edge.point),
            edge.inside ? std::string{} : std::string("minimapa-2-orden-0-fuera-del-mapa"));
    }
    add("2-orden-0-franja", Ordering(Mapping({.kind = 2}), 2, 0, {500, 350}));
    // The order in the hand is white at the panel's alpha; the marks on the map are not.
    add("2-orden-0-en-la-mano-opacidad-05", Ordering(Mapping({.kind = 2, .opacityClicks = 2}), 2, 0, {560, 350}));
    // A BB without a B6 before it, whose first member has no color: white at the panel's alpha.
    add("2-miembro-sin-color-opacidad-05",
        [](SiegeScene& scene)
        {
            Mapping({.kind = 2, .opacityClicks = 2})(scene);
            const std::array<Packets::MinimapMemberFields, 1> members{{{.index = 2, .x = 150, .y = 200}}};
            scene.Packet(Packets::MinimapMembers(members));
        });
    // A mark whose order has no case takes the measures of the one before it.
    add("2-marca-orden-4-tras-una-de-orden-1",
        [](SiegeScene& scene)
        {
            Mapping({.kind = 2})(scene);
            scene.Packet(Packets::Castle(0x1d, std::array<std::uint8_t, 4>{1, 150, 190, 1}));
            scene.Packet(Packets::Castle(0x1d, std::array<std::uint8_t, 4>{2, 180, 200, 4}));
        });
    add("oculto",
        [](SiegeScene& scene)
        {
            Mapping({})(scene);
            static_cast<void>(scene.Play({.gesture = Gesture::Key, .key = Input::Key::Tab, .note = "tab"}));
        });
    add(
        "con-una-ventana",
        [](SiegeScene& scene)
        {
            Mapping({})(scene);
            scene.Packet(Packets::SiegeWeaponOpen(ControlKey, 1));
        },
        "minimapa-oculto");
}
} // namespace

std::span<const SiegeState> SiegeStates()
{
    static const std::vector<SiegeState> States = []
    {
        std::vector<SiegeState> states;
        AddTheHolders(states);
        AddTheClock(states);
        AddTheControls(states);
        AddTheSkillBar(states);
        AddTheMinimap(states);
        return states;
    }();
    return States;
}
} // namespace Client::Tests

#include "CastleSiege/SiegeBattleUiState.h"
#include "Core/PixelSize.h"
#include "Render/TextureSlot.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/SiegeScenes.h"

#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Hud/GameHud.h"
#include "Hud/ModuleStates.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Render/PackedColor.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/DialogScenes.h"
#include "support/EventMaps.h"
#include "support/FakeGlyphRasterizer.h"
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
#include <optional>
#include <span>
#include <string>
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

std::string StateText(const Kernel::WorldState& world)
{
    const Kernel::HudState& hud = world.Hud();
    const CastleSiege::CastleSiegeState& castle = world.States().castleSiege;
    return std::format("{} holders={} font={} colors={:08x},{:08x}", ClockText(castle.siegeBattleUi.clock),
                       HoldersText(castle), static_cast<int>(hud.dcFont), Render::BitsOf(hud.textColors.text),
                       Render::BitsOf(hud.textColors.background));
}

// What a piece's drawing draws on: a batch, the fake letters and the HUD's context over the world.
struct Canvas2d
{
    Crt::CrtRandom random{Seed};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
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

void SiegeScene::TheWorld()
{
    m_savedUi = m_world->GameUi();
    m_savedMouse = m_world->Mouse();
    m_savedHud = m_world->Hud();
    m_savedHero = m_world->Hero();
    m_savedGuild = m_world->GuildDirectory();
}

void SiegeScene::Clear()
{
    Kernel::WorldState& world = *m_world;
    world.Panels() = Ui::PanelState{};
    CastleSiege::CastleSiegeState& castle = world.States().castleSiege;
    castle.siegeBattleUi = {};
    castle.castleSiegeInfo.reset();
    Packet(Packets::SiegeActive(false));
    Stand(SiegeHomeX, SiegeHomeY);
    world.GameUi() = m_savedUi;
    world.Mouse() = m_savedMouse;
    world.Hud() = m_savedHud;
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
    inputs = {};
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
    switch (piece)
    {
    case SiegePiece::Holders:
    {
        // Stage 4 has no door of its own: the whole HUD with the object and without it. Its quads are the batch's
        // first, before every other stage's.
        const auto held = castle.castleSiegeInfo;
        castle.castleSiegeInfo.reset();
        Canvas2d without;
        without.sprites.Begin(screen);
        Ui::GameHudContext other = HudContextOf(world, without.random, without.sound, without.sprites, without.text);
        other.texts = context.texts;
        other.items = context.items;
        other.skills = context.skills;
        other.mouse = context.mouse;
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
        const std::size_t own = all.size() - rest.size();
        drawn.vertices.assign(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(own));
        EXPECT_TRUE(std::equal(rest.begin(), rest.end(), all.begin() + static_cast<std::ptrdiff_t>(own)));
        std::vector<std::string> texts = canvas.text.drawn;
        for (const std::string& text : without.text.drawn)
        {
            if (const auto found = std::ranges::find(texts, text); found != texts.end())
                texts.erase(found);
        }
        canvas.text.drawn = std::move(texts);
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
    drawn.out = HandOffOf(canvas.sprites);
    std::string texts;
    for (const std::string& text : canvas.text.drawn)
        texts += text + ",";
    drawn.after = std::format("rand={:08x} {} texts={}", piece == SiegePiece::Holders ? 0 : canvas.random.State(),
                              StateText(world), texts.empty() ? "-" : texts);
    return drawn;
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
    // A guild of 8 bytes has no 0 of its own: its text runs into the name's.
    add("nombres-de-10", Holding({{.guild = "Jacarand", .name = "Algarrobos"}}, 2));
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
} // namespace

std::span<const SiegeState> SiegeStates()
{
    static const std::vector<SiegeState> States = []
    {
        std::vector<SiegeState> states;
        AddTheHolders(states);
        AddTheClock(states);
        return states;
    }();
    return States;
}
} // namespace Client::Tests

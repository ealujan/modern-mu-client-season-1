#include "Scenes/WinMainLoop.h"

#include "Core/IClock.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Models/Animation.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Events/Crywolf/CrywolfMusic.h"
#include "Hud/Slides.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Music/MapMusic.h"
#include "Audio/SoundId.h"
#include "Ui/GameUiState.h"
#include "Weather/LeafWeather.h"
#include "Weather/WeatherState.h"

#include <chrono>
#include <cstdint>
#include <optional>

namespace Client::Scenes
{
namespace
{
// 0x412890: closing a protected variable takes one rand() per byte; the counter has 4.
constexpr std::uint16_t CounterCloseRandoms = Models::SmallLogicalCloseRandoms;
// 0x4c0ec0: the focus byte's close.
constexpr std::uint16_t FocusCloseRandoms = 1;
// 0x4bbd44 and 0x4bbed5: both counters compare with 30.
constexpr std::int32_t LastQuietLoop = 0x1e;

void Draw(Crt::CrtRandom& random, std::uint16_t count)
{
    for (std::uint16_t i = 0; i < count; ++i)
        static_cast<void>(random.Next());
}

void StepTheGameMusic(Kernel::WorldState& world, Crt::CrtRandom& random)
{
    StepWorldAmbience(world, random);
    Kernel::ActorState& hero = world.Hero();
    Music::StepTheMapMusic(world.Music(), world.CurrentMap(), hero.safeZone != 0, world.HeroCellLayer(),
                           [&hero, &random] { return InTheDeviasChurch(hero, random); });
    Events::Crywolf::StepTheCrywolfMusic(world, world.CurrentMap());
}
} // namespace

void StepTheWinMainLoop(WinMainCounters& counters, Crt::CrtRandom& random)
{
    // 0x4bbc57: opens the counter; 0x4bbd35: raises it.
    ++counters.loops;
    if (counters.loops > LastQuietLoop)
    {
        // 0x4bbd51..0x4bbde5: closes the turn's access.
        Draw(random, CounterCloseRandoms);
        // 0x4bbdea..0x4bbecf: opens the second counter and raises it; 0x4bda4d..0x4bdae3: below 31, closes it. With 31
        // or more (0x4bbedc), 0x4bc27d's check, which only the minimized window reaches: the reset below leaves it at 0
        // on each round.
        ++counters.rounds;
        Draw(random, CounterCloseRandoms);
        // 0x4bdaef: with IsIconic(hWnd) at 0, both at 0, each with its open and close (0x4bdbd9, 0x4bdd58). 0x4bddfd:
        // opens the first one again, which the common tail closes.
        counters.rounds = 0;
        Draw(random, CounterCloseRandoms);
        counters.loops = 0;
        Draw(random, CounterCloseRandoms);
    }
    // 0x4bded9: the common tail closes the counter.
    Draw(random, CounterCloseRandoms);
    // 0x4bdf76..0x4bdfdd: opens the focus, reads it and closes it (0x4c0ec0). With focus, the frame.
    Draw(random, FocusCloseRandoms);
}

void CloseTheFrameCounter(Crt::CrtRandom& random)
{
    Draw(random, CounterCloseRandoms);
}

bool InTheDeviasChurch(Kernel::ActorState& hero, Crt::CrtRandom& random)
{
    const auto read = [&random](const std::uint8_t& cell, std::uint8_t& depth, std::uint32_t& left)
    {
        const Models::LogicalAccess access(depth, random, Models::SmallLogicalCloseRandoms, left);
        return cell;
    };
    return read(hero.cellX, hero.cellXAccesses, hero.cellXLeft) >= 205 &&
           read(hero.cellX, hero.cellXAccesses, hero.cellXLeft) <= 214 &&
           read(hero.cellY, hero.cellYAccesses, hero.cellYLeft) >= 13 &&
           read(hero.cellY, hero.cellYAccesses, hero.cellYLeft) <= 31;
}

namespace
{
constexpr Audio::SoundId Wind{0}, Rain{1}, Forest{2}, Dungeon{3}, Tower{5}, Atlans{6}, Tarkan{7}, Icarus{0x14};

void PlayTheMapAmbience(Kernel::WorldState& world, Crt::CrtRandom& random, Maps::MapId map)
{
    Session::RuntimeStates& runtime = world.States();
    const auto loop = [&world](Audio::SoundId id) { world.RequestSound(id, std::nullopt, true); };
    switch (Maps::Number(map))
    {
    case Maps::Number(Maps::LorenciaMap):
        if (world.HeroCellLayer() == 4)
        {
            world.StopSound(Wind, true);
            world.StopSound(Rain, true);
        }
        else
        {
            loop(Wind);
            if (runtime.weather.leaves.current > 0)
                loop(Rain);
        }
        break;
    case Maps::Number(Maps::DungeonMap):
        loop(Dungeon);
        break;
    case Maps::Number(Maps::DeviasMap):
        if (world.HeroCellLayer() == 3 || world.HeroCellLayer() >= 10)
            world.StopSound(Wind, true);
        else
            loop(Wind);
        break;
    case Maps::Number(Maps::NoriaMap):
        loop(Wind);
        if (random.Next() % 512 == 0)
            world.RequestSound(Forest);
        break;
    case Maps::Number(Maps::LostTowerMap):
        loop(Tower);
        break;
    case Maps::Number(Maps::AtlansMap):
        loop(Atlans);
        break;
    case Maps::Number(Maps::TarkanMap):
        loop(Tarkan);
        break;
    case Maps::Number(Maps::IcarusMap):
        loop(Icarus);
        if (random.Next() % 100 != 0)
            random.Discard(1);
        break;
    default:
        break;
    }
}

void StopTheOtherAmbience(Kernel::WorldState& world, Maps::MapId map)
{
    if (map != Maps::LorenciaMap && map != Maps::DeviasMap && map != Maps::NoriaMap)
        world.StopSound(Wind, true);
    if (map != Maps::LorenciaMap && map != Maps::DevilSquareMap)
        world.StopSound(Rain, true);
    if (map != Maps::DungeonMap)
        world.StopSound(Dungeon, true);
    if (map != Maps::NoriaMap)
        world.StopSound(Forest, true);
    if (map != Maps::LostTowerMap)
        world.StopSound(Tower, true);
    if (map != Maps::AtlansMap)
        world.StopSound(Atlans, true);
    if (map != Maps::TarkanMap)
        world.StopSound(Tarkan, true);
    if (map != Maps::IcarusMap)
        world.StopSound(Icarus, true);
}
} // namespace

void StepWorldAmbience(Kernel::WorldState& world, Crt::CrtRandom& random)
{
    const Maps::MapId map = world.CurrentMap();
    PlayTheMapAmbience(world, random, map);
    StopTheOtherAmbience(world, map);
}

void FinishTheWinMainLoop(WinMainLoopState& loop, Kernel::WorldState& world, Crt::CrtRandom& random, Core::Duration now,
                          Models::OriginalFramePace pace, bool gameScene)
{
    world.GameUi().enterPressed = false;
    const int frames = loop.frames.FramesAt(now, pace);
    const auto systemTime =
        static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
    for (int frame = 0; frame < frames; ++frame)
    {
        if (gameScene)
            StepTheGameMusic(world, random);
        CloseTheFrameCounter(random);
        Hud::RunTheSlideTimer(world, world.States().chat, random, systemTime, gameScene);
        StepTheWinMainLoop(loop.counters, random);
    }
}
} // namespace Client::Scenes

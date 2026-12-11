#include "Events/EventsState.h"
#include "Maps/MapId.h"
#include "Pathfinding/PathCell.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameScene.h"
#include "Scenes/GameStages.h"
#include "Core/Expected.h"
#include "Tables/PlayerModels.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Input/MouseMessageState.h"
#include "Fauna/FaunaStep.h"
#include "Fauna/FaunaEffects.h"
#include "Assets/FaunaModels.h"
#include "Movement/GameMovement.h"
#include "Movement/Out/MovementRequests.h"
#include "Combat/Out/CombatRequests.h"
#include "Events/Out/EventRequests.h"
#include "Npc/Out/NpcRequests.h"
#include "Player/Out/PlayerRequests.h"
#include "Quests/Out/QuestRequests.h"
#include "Hud/Dialogs/GameDialogSteps.h"
#include "Tables/GameData.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Tables/MacroFile.h"
#include "Core/Log.h"
#include "Items/InventoryMoves.h"
#include "Weather/GameLeaves.h"
#include "Weather/WeatherState.h"
#include "FrontEnd/SelectionState.h"
#include "Session/ModuleStates.h"
#include "Session/HeroMovementHooks.h"
#include "Kernel/WorldMap.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/Widget.h"
#include "Ui/GameCursor.h"
#include "Terrain/TerrainPicking.h"
#include "Terrain/TerrainPickingState.h"
#include "Terrain/TerrainPickingTarget.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/WorldTerrain.h"
#include "Ui/ChatInput.h"
#include <glm/ext/vector_float3.hpp>
#include <chrono>
#include <cstdint>
#include <optional>
#include <ratio>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
// The terrain the mouse picks on: the current map's, with the dynamic light and the camera's fixed height.
Terrain::TerrainView TerrainViewOf(GameFrame& frame)
{
    const auto& terrain = MapTerrain(frame);
    Terrain::TerrainView view;
    view.mapping = terrain.mapping.get();
    view.heights = terrain.heights.get();
    view.attributes = terrain.attributes.get();
    view.lighting = &DynamicLight(frame).Lighting();
    view.map = static_cast<std::uint8_t>(frame.context.world->CurrentMap());
    view.fixedHeight = CameraState(frame).fixedHeight;
    return view;
}

// 0x59ad45: the options' F3 30 and Macro.txt, when MoveHero closes the options.
Core::Expected<void, std::string> SaveTheOptionsAndMacros(GameFrame& frame)
{
    Kernel::WorldState& world = *frame.context.world;
    std::optional<std::uint8_t> chosenSlot;
    if (frame.session != nullptr)
        if (const auto* chosen = frame.session->ChosenCharacter(); chosen != nullptr)
            chosenSlot = chosen->slot;
    auto body = Hud::Dialogs::OptionBodyOf(world, world.States().chat, frame.context.cloth->random, chosenSlot);
    if (!body.HasValue())
        return Core::Unexpected(std::move(body).Error());
    // 0x61c210 ignores send's return: even if it fails, 0x59ad45 goes on with Macro.txt.
    if (frame.session == nullptr)
        frame.context.log.Warning("no se manda el F3 30: no hay servidor");
    else if (auto sent = Player::Out::SendOptionData(frame.session->WorldSender(), body.Value()); !sent.HasValue())
        frame.context.log.Warning("no se manda el F3 30: {}", sent.Error());
    return Tables::WriteMacroFile(frame.context.dataRoot, Tables::WrittenMacros(world.ChatInput().macros));
}

// 0x57ceea: the skill without a chosen target aims at the terrain under the mouse: 0x5fc260(1), the sweep, and
// 0x5fac90, the retry on the chosen cell; the point is the one the sweep leaves (0x7d366e0..0x7d366e8). *Inferred*:
// the same pair as the click (PickTerrainTarget) after a PickTerrain of the step.
Core::Expected<std::optional<glm::vec3>, std::string> PickTheTerrainPoint(GameFrame& frame)
{
    if (!frame.mouseRay)
        return std::optional<glm::vec3>{};
    const Terrain::TerrainView view = TerrainViewOf(frame);
    if (auto swept = Terrain::PickTerrain(frame.picking, view, frame.terrainRange,
                                          frame.context.states->camera.trapezoid, *frame.mouseRay);
        !swept.HasValue())
        return Core::Unexpected(std::move(swept).Error());
    Terrain::TerrainPickingTarget target;
    const auto picked = Terrain::PickTerrainTarget(frame.picking, target, view, frame.terrainRange,
                                                   frame.context.states->camera.trapezoid, *frame.mouseRay);
    if (!picked.HasValue())
        return Core::Unexpected(picked.Error());
    if (!picked.Value())
        return std::optional<glm::vec3>{};
    return std::optional{frame.picking.hit};
}

// What MoveHero sends through the session: nothing without one, except the walk, which then fails.
void BindTheHeroSenders(Movement::HeroMovementContext& context, GameFrame& frame)
{
    context.sendWalk = [&frame](auto cells, auto target, float angle) -> Core::Expected<void, std::string>
    {
        if (!frame.session)
            return Core::Unexpected(std::string("0x56acd0: no hay sesión para enviar D3"));
        return Movement::Out::SendWalk(frame.session->WorldSender(), cells, target, angle);
    };
    if (!frame.session)
        return;
    Session::ServerSession* session = frame.session;
    context.requestGate = [session](std::uint8_t gate) { Movement::Out::RequestGate(session->WorldSender(), gate); };
    context.sendFacing = [session](std::uint8_t direction)
    { return Movement::Out::SendFacing(session->WorldSender(), direction); };
    // The D7 to attack on arrival (0x5650c0).
    context.sendAttack = [session](std::uint16_t key, std::uint8_t action, std::uint8_t direction)
    { return Combat::Out::SendAttack(session->WorldSender(), key, action, direction); };
    context.sendElfCell = [session](std::uint8_t x, std::uint8_t y)
    { return Combat::Out::SendElfCell(session->WorldSender(), x, y); };
    // The C1 03 97 goes through the session; SetCursorPos is only recorded in GameMovementState::cursorWarpRequest,
    // which TakeTheCursorRequests clears (ADR 0032).
    context.sendEventWindowLeave = [session]() { return Events::Out::SendEventWindowLeave(session->WorldSender()); };
    context.requestQuestList = [session]() { Quests::Out::RequestQuestList(session->WorldSender()); };
    context.sendTalk = [session](std::int16_t key) { Npc::Out::SendTalk(session->WorldSender(), key); };
    context.sendAction = [session](std::uint8_t direction, std::uint8_t action)
    { Movement::Out::SendAction(session->WorldSender(), direction, action); };
}
} // namespace

Core::Expected<void, std::string> StepTheHero(GameFrame& frame)
{
    const Input::InputState& input = *frame.input;
    Kernel::WorldState& world = *frame.context.world;
    // The hero turns to the mouse from where the world draws him: the picture's rows, which the Hud's are only below
    // its ceiling (ADR 0031 decision 10).
    const Ui::Point mouse =
        Ui::MouseInReferenceUnits(input, Render::ScreenLayout::For(frame.screen).WorldTransform(GameWorldViewport));
    const auto ticks = frame.context.clock
                           ? std::chrono::duration_cast<std::chrono::milliseconds>(frame.context.clock->Now()).count()
                           : 0;
    // The click's edge is already at 0x7d366d4 when the step starts (StepTheDialogs), and the UI could use it: MoveHero
    // does not set it again.
    Movement::HeroMovementContext context{
        .world = world,
        .movement = world.States().movement,
        .itemsState = world.States().items,
        .random = frame.context.cloth->random,
        .playerSkeleton = frame.models ? frame.models->SkeletonOf(Tables::PlayerSkeletonModelId) : nullptr,
        .items = frame.items,
        .skills = frame.skills,
        .gates = frame.gates,
        .input = {mouse.x, mouse.y, false, input.MouseMessages().leftDown, input.IsDown(Input::Key::Shift),
                  static_cast<float>(ticks), static_cast<std::uint32_t>(ticks), input.IsDown(Input::Key::Ctrl)},
        .fixedHeight = CameraState(frame).fixedHeight,
        .models = frame.models};
    context.terrain = &MapTerrain(frame);
    context.dynamicLighting = &DynamicLight(frame).Lighting();
    context.faunaModels = &LoadedFaunaModels(frame);
    const Session::HeroMovementHooks hooks{};
    context.hooks = &hooks;
    context.saveOptionsAndMacros = [&frame]() { return SaveTheOptionsAndMacros(frame); };
    context.pickTarget = [&frame] { return GroundUnderTheMouse(frame); };
    BindTheHeroSenders(context, frame);
    context.pickTerrainPoint = [&frame]() { return PickTheTerrainPoint(frame); };
    if (frame.session)
    {
        context.sendSkill = WorldSendOf(frame.session);
        context.playerKey = frame.session->PlayerIndex();
    }
    context.texts = frame.texts;
    context.measure = frame.context.textMeasure;
    context.screen = frame.screen;
    const Items::InventoryServices inventory = InventoryContext(frame);
    context.inventory = &inventory;
    return Movement::StepHeroMovement(context);
}

Core::Expected<std::optional<Pathfinding::PathCell>, std::string> GroundUnderTheMouse(GameFrame& frame)
{
    if (!frame.mouseRay)
        return std::optional<Pathfinding::PathCell>{};
    Terrain::TerrainPickingTarget target;
    const auto picked = Terrain::PickTerrainTarget(frame.picking, target, TerrainViewOf(frame), frame.terrainRange,
                                                   frame.context.states->camera.trapezoid, *frame.mouseRay);
    if (!picked.HasValue())
        return Core::Unexpected(picked.Error());
    if (!picked.Value())
        return std::optional<Pathfinding::PathCell>{};
    return std::optional{
        Pathfinding::PathCell{static_cast<std::uint8_t>(target.x), static_cast<std::uint8_t>(target.y)}};
}

Core::Expected<void, std::string> StepTheFauna(GameFrame& frame)
{
    Kernel::WorldState& world = *frame.context.world;
    if (auto loaded = LoadTheObjectModels(frame, world.CurrentMap()); !loaded.HasValue())
        return loaded;
    auto& hero = world.Hero();
    const float time =
        frame.context.clock
            ? static_cast<float>(std::chrono::duration<double, std::milli>(frame.context.clock->Now()).count())
            : 0;
    Fauna::FaunaStepContext context{world.Fauna(),
                                    world.CurrentMap(),
                                    world.States().events.storm,
                                    hero.position,
                                    hero.animation.action,
                                    hero.safeZone,
                                    StepTerrain(frame),
                                    frame.context.states->terrain.dynamicLight.Lighting(),
                                    LoadedFaunaModels(frame),
                                    *frame.context.cloth,
                                    time};
    context.fixedHeight = CameraState(frame).fixedHeight;
    context.prefixModel = LoadedFaunaModels(frame).PrefixModel();
    context.world = &world;
    context.time = &world.Time();
    auto* slots = frame.worldModels.TextureSlots();
    if (!slots)
        return Core::Unexpected(std::string("612d90: falta la tabla de texturas del mundo"));
    const Assets::FaunaModelLoadContext resources{frame.context.dataRoot,
                                                  frame.context.textures,
                                                  frame.context.log,
                                                  *slots,
                                                  &LoadedFaunaModels(frame).TextureTable(),
                                                  &world.ModelSounds(),
                                                  world.AudioPlayback()};
    context.effects = Fauna::BindFaunaStepEffects(LoadedFaunaModels(frame), resources, world, world.Map().effects,
                                                  frame.context.cloth->random);
    return Fauna::StepGameFauna(context);
}

const Terrain::WorldTerrain& StepTerrain(const GameFrame& frame)
{
    if (frame.context.world->CurrentMap() == Maps::CharacterSelectMap && frame.context.selection &&
        frame.context.selection->Terrain())
        return *frame.context.selection->Terrain();
    return MapTerrain(frame);
}

const Terrain::WorldTerrain& MapTerrain(const GameFrame& frame)
{
    return frame.context.states->terrain.current;
}

Terrain::DynamicWorldLight& DynamicLight(const GameFrame& frame)
{
    return frame.context.states->terrain.dynamicLight;
}

Assets::FaunaModels& LoadedFaunaModels(const GameFrame& frame)
{
    return frame.context.states->assets.fauna;
}

Core::Expected<void, std::string> StepTheLeaves(GameFrame& frame)
{
    Kernel::WorldState& world = *frame.context.world;
    const auto& terrain = StepTerrain(frame);
    if (!terrain.heights || !terrain.attributes)
        return Core::Unexpected(std::string("0x530490: falta terreno para el paso de hojas"));
    auto& hero = world.Hero();
    const float time =
        frame.context.clock
            ? static_cast<float>(std::chrono::duration<double, std::milli>(frame.context.clock->Now()).count())
            : 0;
    Weather::GameLeafContext context{world.Leaves(),
                                     world.States().weather.leaves,
                                     *terrain.heights,
                                     *terrain.attributes,
                                     hero.position,
                                     frame.drawnCamera.position.y,
                                     world.CurrentMap(),
                                     world.HeroCellLayer(),
                                     frame.context.cloth->random,
                                     time,
                                     CameraState(frame).fixedHeight,
                                     &world.Particles()};
    context.cloudHero = &hero;
    context.movementSpeed = &world.States().movementSpeed;
    // 0x5304f6: the Crywolf weather (0x5763358), rolled by 0x430510.
    context.crywolfState = &world.States().weather.crywolf;
    context.time = &world.Time();
    return Weather::StepGameLeaves(context);
}
} // namespace Client::Scenes

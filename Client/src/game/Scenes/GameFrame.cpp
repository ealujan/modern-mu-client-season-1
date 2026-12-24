#include "Scenes/GameFrame.h"

#include "Actors/Drawing/GameItemRenderState.h"
#include "Assets/TextureSets.h"
#include "Camera/GameCamera.h"
#include "Core/IClock.h"
#include "Input/InputState.h"
#include "Kernel/ActorState.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/KalimaWater.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Protocol/Outgoing.h"
#include "Models/IModelLibrary.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Models/ModelTextureSlots.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneContext.h"
#include "Scenes/GameStages.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Session/ServerSession.h"
#include "Tables/GateTable.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Terrain/DynamicWorldLight.h"
#include "Terrain/TerrainHeight.h"
#include "WorldObjects/WorldObjectsState.h"
#include "Terrain/WorldTerrain.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <ratio>
#include <span>
#include <string>
#include <utility>

namespace Client::Scenes
{
GameFrame::GameFrame(const SceneContext& sceneContext, Session::ServerSession* serverSession,
                     const Models::IModelLibrary* modelLibrary, const Tables::ItemTable* itemTable,
                     const Models::ModelTextureSlots* slotTable, const Tables::GateTable* gateTable,
                     const Tables::SkillTable* skillTable, const Tables::TextTable* textTable, GameChatTables chat)
    : context(sceneContext), session(serverSession), models(modelLibrary), items(itemTable), gameSlots(slotTable),
      gates(gateTable), skills(skillTable), texts(textTable), chatTables(chat),
      windowTextures(sceneContext.textures, Assets::WindowTextureSet),
      sandTextures(sceneContext.textures, Assets::SandTextureSet), guildMarks(sceneContext.textures),
      characterDrawHooks(sceneContext.states != nullptr ? &sceneContext.states->monsters : nullptr),
      tiles(sceneContext.textures), options(sceneContext.gui, sceneContext.settings, sceneContext.log)
{
}

GameFrame::~GameFrame() = default;

const Input::InputState& DrawInputOf(const GameFrame& frame)
{
    static const Input::InputState noInput;
    return frame.context.input != nullptr ? *frame.context.input : noInput;
}

std::uint32_t SystemTimeOf(const GameFrame& frame)
{
    if (frame.context.clock == nullptr)
        return 0U;
    return static_cast<std::uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(frame.context.clock->Now()).count());
}

float WorldClockOf(const GameFrame& frame)
{
    if (frame.context.clock == nullptr)
        return 0.0f;
    return static_cast<float>(std::chrono::duration<double, std::milli>(frame.context.clock->Now()).count());
}

std::string MapText(Maps::MapId map)
{
    return "mapa " + std::to_string(Maps::Number(map));
}

std::function<void(Protocol::Outgoing)> WorldSendOf(Session::ServerSession* session)
{
    if (session == nullptr)
        return {};
    return [session](Protocol::Outgoing packet) { static_cast<void>(session->WorldSender().Send(std::move(packet))); };
}

Kernel::GameDrawTailState& FrameTail(GameFrame& frame)
{
    return frame.context.world->DrawTail();
}

Terrain::TerrainLighting& FrameLighting(GameFrame& frame)
{
    return DynamicLight(frame).Lighting();
}

Models::ClothWorld& FrameCloth(GameFrame& frame)
{
    return *frame.context.cloth;
}

Kernel::ObjectModelStepState& FrameModelState(GameFrame& frame)
{
    return frame.context.world->States().worldObjects.modelState;
}

Actors::Drawing::GameItemRenderState& FrameItemRender(GameFrame& frame)
{
    return frame.context.world->States().itemRender;
}

Effects::ModelEffects& FrameEffects(GameFrame& frame)
{
    return frame.context.world->Map().effects;
}

Particles::Particles& FrameParticles(GameFrame& frame)
{
    return frame.context.world->Particles();
}

std::span<Kernel::WorldObject> FrameObjects(GameFrame& frame)
{
    return frame.context.world->Map().objects;
}

Kernel::KalimaWater* FrameKalima(GameFrame& frame)
{
    return frame.context.world->Map().kalima.get();
}

std::uint8_t ReadFrameHeroCell(GameFrame& frame, bool x)
{
    auto& hero = frame.context.world->Hero();
    const Models::LogicalAccess access(x ? hero.cellXAccesses : hero.cellYAccesses, FrameCloth(frame).random,
                                       Models::SmallLogicalCloseRandoms);
    return x ? hero.cellX : hero.cellY;
}

std::function<double(float, float)> TerrainHeightOf(GameFrame& frame)
{
    const Terrain::WorldTerrain* terrain = &StepTerrain(frame);
    if (!terrain->heights || !terrain->attributes)
        return {};
    return [terrain, &frame](float x, float y)
    { return Terrain::TerrainHeightAt(*terrain->heights, *terrain->attributes, x, y, CameraState(frame).fixedHeight); };
}
} // namespace Client::Scenes

#include "Scenes/GameFrame.h"

#include "Assets/TextureSets.h"
#include "Camera/GameCamera.h"
#include "Core/IClock.h"
#include "Input/InputState.h"
#include "Maps/MapId.h"
#include "Protocol/Outgoing.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelTextureSlots.h"
#include "Scenes/GameScene.h"
#include "Scenes/GameSceneFrameProjection.h" // IWYU pragma: keep (the projection's destructor)
#include "Scenes/SceneContext.h"
#include "Scenes/GameStages.h"
#include "Session/ModuleStates.h"
#include "Session/ServerSession.h"
#include "Tables/GateTable.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/WorldTerrain.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <ratio>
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
      tiles(sceneContext.textures)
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

std::function<double(float, float)> TerrainHeightOf(GameFrame& frame)
{
    const Terrain::WorldTerrain* terrain = &StepTerrain(frame);
    if (!terrain->heights || !terrain->attributes)
        return {};
    return [terrain, &frame](float x, float y)
    { return Terrain::TerrainHeightAt(*terrain->heights, *terrain->attributes, x, y, CameraState(frame).fixedHeight); };
}
} // namespace Client::Scenes

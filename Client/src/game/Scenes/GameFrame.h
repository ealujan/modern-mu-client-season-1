#pragma once

#include "Assets/SceneTextures.h"
#include "Assets/TerrainTiles.h"
#include "Assets/WorldModels.h"
#include "Camera/GameCamera.h"
#include "Core/PixelPoint.h"
#include "Core/PixelSize.h"
#include "Effects/GroundEffectFrame.h"
#include "Guild/GuildMarks.h"
#include "Joints/EffectSpawner.h"
#include "Joints/JointPace.h"
#include "Kernel/PoseBuffer.h"
#include "Maps/MapId.h"
#include "Models/ModelTextureSlots.h"
#include "Models/SkinningBuffers.h"
#include "Particles/Sprites.h"
#include "Render/Pass3D.h"
#include "Scenes/GameScene.h"
#include "Scenes/OriginalFramesOfTheSteps.h"
#include "Scenes/SceneContext.h"
#include "Session/CharacterDrawHooks.h"
#include "Session/ServerSession.h"
#include "Tables/GateTable.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Terrain/SphereFrustum.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainPickingSegment.h"
#include "Terrain/TerrainPickingState.h"
#include "Render/ReferenceScreen.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace Client::Input
{
class InputState;
} // namespace Client::Input

namespace Client::Render::Frame
{
struct SceneCanvas;
} // namespace Client::Render::Frame

namespace Client::Scenes
{
struct GameSceneFrameProjection;

// The game scene's state (scene 5), which its step and draw stages share (GameStages.h): what the scene was built with,
// what it loaded, and what one stage leaves for the next.
struct GameFrame
{
    GameFrame(const SceneContext& sceneContext, Session::ServerSession* serverSession,
              const Models::IModelLibrary* modelLibrary, const Tables::ItemTable* itemTable,
              const Models::ModelTextureSlots* slotTable, const Tables::GateTable* gateTable,
              const Tables::SkillTable* skillTable, const Tables::TextTable* textTable, GameChatTables chat);
    ~GameFrame();

    GameFrame(const GameFrame&) = delete;
    GameFrame& operator=(const GameFrame&) = delete;

    SceneContext context;
    Session::ServerSession* session;
    const Models::IModelLibrary* models;
    const Tables::ItemTable* items;
    const Models::ModelTextureSlots* gameSlots;
    const Tables::GateTable* gates;
    const Tables::SkillTable* skills;
    const Tables::TextTable* texts;
    GameChatTables chatTables;
    // The scene's textures: cursors 2 and 3 with the windows, and the HUD sands.
    Assets::SceneTextures windowTextures;
    Assets::SceneTextures sandTextures;
    // The guild marks (0x5f16a0), each in its slot of the scene's table.
    Guild::GuildMarkTextures guildMarks;
    bool sent = false;
    bool firstStep = true;
    bool connectionLost = false;
    bool holdFrame = true;
    // The camera and what it reads, without main's (the tests that do not pass them).
    Camera::GameCamera localCamera;
    Camera::GameCameraInput localCameraInput;
    // The original frames, by the scene's steps (#307).
    OriginalFramesOfTheSteps cameraFrames;
    // 0x4eb620: an original frame starts with the first step after the draw that was one; the previous one's
    // timeGetTime(), for the skills' wait (CL9 milestone 4).
    bool frameStarts = true;
    std::optional<std::uint32_t> lastFrameStart;
    Effects::GroundEffectFrame groundEffects;
    Particles::FrameSprites sprites;
    // What each joint's own step left for the draw, for the 60 FPS steps up to the next mark (Joints/JointPace.h).
    Joints::JointEmissions jointEmissions;
    Particles::FrameSprites spriteReplay;
    bool spriteReplayValid = false;
    Particles::FrameSprites projectedSprites;
    Particles::FrameSprites* frameSprites = nullptr;
    std::unique_ptr<GameSceneFrameProjection> projection;
    bool projectingFrame = false;
    Kernel::PoseBuffer projectedPoseCarry;
    Kernel::PoseBuffer* framePoseCarry = nullptr;
    Models::SkinningBuffers characterBuffers;
    Session::CharacterDrawHooks characterDrawHooks;
    Joints::EffectSpawner effectSpawner;
    Terrain::SphereFrustum frustum;
    Render::Camera3D drawnCamera;
    Terrain::TerrainPickingState picking;
    Core::PixelSize screen = Render::ReferenceScreen;
    // The last SetCursorPos of the steps since TakeCursorWarp.
    std::optional<Core::PixelPoint> cursorWarp;
    Assets::TerrainTiles tiles;
    // The object models of the map that loaded them, if any.
    Assets::WorldModels worldModels;
    std::optional<Maps::MapId> worldModelsMap;
    std::optional<std::uint64_t> loadedRevision;
    // The block range of the scene's last 0x5fbb00, which 0x5fbf60 reads in the step.
    Terrain::TerrainRange terrainRange;
    // The game's water shift (0x78ecbec) and waves (0x78acbd8).
    Terrain::TerrainWater water;
    std::optional<Terrain::TerrainPickingSegment> mouseRay;
    std::optional<std::string> failure;

    // The step's input and the draw's canvas, while a stage table runs.
    const Input::InputState* input = nullptr;
    // The world clock in ms that the step's floor items, characters and effects read (ReadTheWorldClock).
    float worldClock = 0.0f;
    Render::Frame::SceneCanvas* canvas = nullptr;
    // What one draw stage leaves for the next: the original frames this draw stands for (0 in an intermediate draw),
    // the trapezoid (0x5fbb00), the world pass (0x620db0) and an intermediate draw's copy of the chosen ones that its
    // picking (0x59ec80) and its hover read.
    int drawFrames = 0;
    Terrain::TerrainPolygon drawPolygon;
    Render::Pass3D drawPass;
    std::array<std::int32_t, 5> projectedTargets{};
};
} // namespace Client::Scenes

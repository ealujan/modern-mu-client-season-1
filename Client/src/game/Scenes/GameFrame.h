#pragma once

#include "Gui/DamageWindow.h"
#include "Assets/SceneTextures.h"
#include "Assets/TerrainTiles.h"
#include "Assets/WorldModels.h"
#include "Camera/GameCamera.h"
#include "Core/PixelSize.h"
#include "Guild/GuildMarks.h"
#include "Hud/BarView.h"
#include "Gui/AgreementWindows.h"
#include "Gui/BarWindows.h"
#include "Gui/CommandsWindows.h"
#include "Gui/BubbleWindows.h"
#include "Gui/DialogWindows.h"
#include "CastleSiege/CastleWindowView.h"
#include "CastleSiege/SiegeView.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Events/EventWindowView.h"
#include "Gui/DuelWindows.h"
#include "Gui/CastleDocuments.h"
#include "Gui/CrywolfWindows.h"
#include "Gui/SiegeDocuments.h"
#include "Gui/EventNotices.h"
#include "Events/EventNoticeView.h"
#include "Gui/EventWindows.h"
#include "Gui/CharacterWindows.h"
#include "Gui/ChaosBoxWindows.h"
#include "Gui/GridNumbersWindows.h"
#include "Gui/KeypadWindows.h"
#include "Gui/NpcShopWindows.h"
#include "Gui/VaultWindows.h"
#include "Gui/InventoryWindows.h"
#include "Gui/HeroNoticeWindows.h"
#include "Gui/MessageWindows.h"
#include "Gui/OptionsPanelWindow.h"
#include "Gui/OptionsTarget.h"
#include "Gui/ChatWindows.h"
#include "Gui/GuildWindows.h"
#include "Gui/OldWindowDocuments.h"
#include "Guild/GuildView.h"
#include "Gui/PartyWindows.h"
#include "Gui/CursorWindow.h"
#include "Gui/WorldLabelWindows.h"
#include "Gui/MapBannerWindow.h"
#include "Gui/PersonalShopWindows.h"
#include "Gui/TooltipWindows.h"
#include "Gui/TradeWindows.h"
#include "Gui/TrainerWindows.h"
#include "Gui/PetWindows.h"
#include "Gui/QuestWindows.h"
#include "Joints/EffectSpawner.h"
#include "Joints/JointPace.h"
#include "Maps/MapId.h"
#include "Models/ModelTextureSlots.h"
#include "Models/SkinningBuffers.h"
#include "Particles/Sprites.h"
#include "Render/Pass3D.h"
#include "Scenes/GameScene.h"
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
#include "Ui/TooltipView.h"
#include "Render/ReferenceScreen.h"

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
    // 0x4eb620: an original frame starts with the first step after the draw that was one; the previous one's
    // timeGetTime(), for the skills' wait (CL9 milestone 4).
    bool frameStarts = true;
    std::optional<std::uint32_t> lastFrameStart;
    Particles::FrameSprites sprites;
    // What each joint's own step left for the draw, for the 60 FPS steps up to the next mark (Joints/JointPace.h).
    Joints::JointEmissions jointEmissions;
    Models::SkinningBuffers characterBuffers;
    Session::CharacterDrawHooks characterDrawHooks;
    Joints::EffectSpawner effectSpawner;
    Terrain::SphereFrustum frustum;
    Render::Camera3D drawnCamera;
    Terrain::TerrainPickingState picking;
    Core::PixelSize screen = Render::ReferenceScreen;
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
    // What one draw stage leaves for the next: the trapezoid (0x5fbb00) and the world pass (0x620db0).
    Terrain::TerrainPolygon drawPolygon;
    Render::Pass3D drawPass;
    // The options panel the Esc menu opens in place of dialog 0x93, and what it changes, which outlives its window.
    std::unique_ptr<GameGui::OptionsTarget> optionsTarget;
    GameGui::OptionsPanelWindow options;
    // The bar's documents from Enter to Leave, with a GUI host, and the HUD's ports on them (BarPortsOf).
    std::unique_ptr<GameGui::BarWindows> bar;
    Hud::BarPorts barPorts;
    // The character window's document from Enter to Leave, with a GUI host; its port is RuntimeStates::characterPorts.
    std::unique_ptr<GameGui::CharacterWindows> character;
    // The pet window's and the raven label's documents from Enter to Leave, with a GUI host; their port is
    // PetWindowState::ports.
    std::unique_ptr<GameGui::PetWindows> pet;
    // The quest window's document from Enter to Leave, with a GUI host; its port is QuestState::ports.
    std::unique_ptr<GameGui::QuestWindows> quests;
    // The event NPC windows' documents from Enter to Leave, with a GUI host, and EventsState::windowPorts pointing at
    // their ports.
    std::unique_ptr<GameGui::EventWindows> eventWindows;
    Events::EventWindowPorts eventPorts;
    // The castle windows' documents, as the event windows' (GameSceneCastle.cpp).
    std::unique_ptr<GameGui::CastleDocuments> castleWindows;
    CastleSiege::CastlePorts castlePorts;
    // The castle battle's (GameSceneSiege.cpp).
    std::unique_ptr<GameGui::SiegeDocuments> siegeDocuments;
    CastleSiege::SiegePorts siegePorts;
    // Crywolf's (GameSceneCrywolf.cpp).
    std::unique_ptr<GameGui::CrywolfWindows> crywolfWindows;
    Events::Crywolf::CrywolfPorts crywolfPorts;
    // The event notices' (GameSceneNotices.cpp).
    std::unique_ptr<GameGui::EventNotices> noticeDocuments;
    Events::NoticePorts noticePorts;
    // The inventory's documents from Enter to Leave, with a GUI host; their ports are RuntimeStates::inventoryPorts.
    std::unique_ptr<GameGui::InventoryWindows> inventory;
    // The numbers of every other grid, the same: their port is RuntimeStates::gridNumbersPorts.
    std::unique_ptr<GameGui::GridNumbersWindows> gridNumbers;
    // The damage numbers' document from Enter to Leave, with a GUI host.
    std::unique_ptr<GameGui::DamageWindow> damage;
    // The NPC windows' documents from Enter to Leave, with a GUI host; their ports are in RuntimeStates::npcWindows.
    std::unique_ptr<GameGui::NpcShopWindows> npcShop;
    std::unique_ptr<GameGui::VaultWindows> vault;
    std::unique_ptr<GameGui::AgreementWindows> agreement;
    // The trade's document, the same: its port is RuntimeStates::tradePorts.
    std::unique_ptr<GameGui::TradeWindows> trade;
    // The chaos box's, the keypad's and the trainer's documents, the same: their ports are
    // RuntimeStates::chaosMix.ports, keypadPorts and npcWindows.trainerPorts.
    std::unique_ptr<GameGui::ChaosBoxWindows> chaosBox;
    std::unique_ptr<GameGui::KeypadWindows> keypad;
    std::unique_ptr<GameGui::TrainerWindows> trainer;
    // The personal shops' document, the same: its port is RuntimeStates::personalShopPorts.
    std::unique_ptr<GameGui::PersonalShopWindows> personalShop;
    // The dialogs' documents from Enter to Leave, with a GUI host; their ports are RuntimeStates::dialogPorts.
    std::unique_ptr<GameGui::DialogWindows> dialogs;
    // The party's, the commands' and the duel's documents from Enter to Leave, with a GUI host; their ports are
    // PartyWindowState::ports, RuntimeStates::commandsPorts and SocialState::duelPorts.
    std::unique_ptr<GameGui::PartyWindows> party;
    // The chat's documents from Enter to Leave, with a GUI host; their ports are ChatRuntime::ports.
    std::unique_ptr<GameGui::ChatWindows> chatWindows;
    // The message area's and the centred notices' documents (GameSceneMessages.cpp).
    std::unique_ptr<GameGui::MessageWindows> messages;
    // The status icons', the hero's warnings', the macro's and the banner's documents (GameSceneHudNotices.cpp).
    std::unique_ptr<GameGui::HeroNoticeWindows> hudNotices;
    // The bubbles' and the shop signs' documents (GameSceneBubbles.cpp).
    std::unique_ptr<GameGui::BubbleWindows> heads;
    std::unique_ptr<GameGui::CommandsWindows> commands;
    std::unique_ptr<GameGui::DuelWindows> duel;
    // The tooltips' documents and their port from Enter to Leave, with a GUI host.
    std::unique_ptr<GameGui::TooltipWindows> tooltips;
    Ui::TooltipPorts tooltipPorts;
    // The cursor's and the map banner's documents from Enter to Leave, with a GUI host; their ports are in the world's
    // RuntimeStates.
    std::unique_ptr<GameGui::CursorWindow> cursor;
    std::unique_ptr<GameGui::MapBannerWindow> mapBanner;
    // The documents of the labels over the world, from Enter to Leave, with a GUI host.
    std::unique_ptr<GameGui::WorldLabelWindows> worldLabels;
    // The guild's documents from Enter to Leave, with a GUI host, and GuildState::ports pointing at their ports.
    std::unique_ptr<GameGui::GuildWindows> guild;
    Guild::GuildPorts guildPorts;
    // The old windows' documents from Enter to Leave, with a GUI host: the stage "old windows" shows each window in
    // its turn.
    std::unique_ptr<GameGui::OldWindowDocuments> oldWindows;
    // The step's Enter kept a new screen in the options' question: the chat does not read it.
    bool enterTaken = false;
};
} // namespace Client::Scenes

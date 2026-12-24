#pragma once

#include "GameApi.h"
#include "Session/CharacterDrawHooks.h"
#include "Session/ServerSession.h"
#include "Tables/GateTable.h"
#include "Tables/ItemSetTables.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Core/Expected.h"
#include "Tables/ItemTable.h"
#include "Input/InputState.h"
#include "Models/ModelTextureSlots.h"
#include "Render/Pass3D.h"
#include "Scenes/IScene.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Terrain/TerrainPickingSegment.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <span>

// Scene 5: the F303 entry, the gates wait and the logic/draw cycles over WorldState. The wait holds the presentation,
// but does not interrupt the phases after MoveHero. The poses are global across scenes. The services or families not
// ported yet return their boundary after keeping the prefix. Contract: research 06, «La entrada al mundo», «El paso del
// juego» and «El dibujo del juego».
namespace Client::GameGui
{
enum class TooltipDocument : std::uint8_t;
} // namespace Client::GameGui

namespace Client::Models
{
class IModelLibrary;
} // namespace Client::Models

namespace Client::Session
{
struct RuntimeStates;
} // namespace Client::Session

namespace Client::Ui
{
struct TooltipPorts;
} // namespace Client::Ui

namespace Client::Scenes
{
struct GameFrame;

// 0x620db0(0, 0, w, 432), the game's world pass (0x637410): 480 with the top view (0x7d36899), which never turns on.
inline constexpr Render::ViewportRect GameWorldViewport{0, 0, 640, 432};

// Clears the SetCursorPos (0x6b84f4) requests that the step's packets and logic left: the 30's (0x4d28f6), the 37's
// (0x4d562b) and SendMove's (0x56b77f). The original moves the system cursor with them; MuRet does not (ADR 0032),
// since they only followed a world the windows narrowed.
GAME_API void TakeTheCursorRequests(Session::RuntimeStates& runtime);

// What the chat input reads from the load (GameData): the Filter.bmd words (0x622b40) and the ItemSetOption.bmd sets
// (the tail of 0x56c440's names). They must outlive the scene.
struct GameChatTables
{
    std::span<const std::string> filter{};
    // FilterName.bmd: what 0x622c70 looks at in the new guild's name (guild window 2, 0x654f80).
    std::span<const std::string> filterName{};
    const Tables::ItemSetOptionTable* setOptions = nullptr;
    // ItemSetType.bmd and ItemSetOption.bmd whole (0x40c600): 0x550d10 reads them on opening the character (0x65ca1e)
    // from the UI step. nullptr if they were not loaded: 0x550d10 stops at 0x40e1b0.
    const Tables::ItemSetTables* itemSetTables = nullptr;
};

class GAME_API GameScene final : public IScene
{
public:
    // `session`, `models`, `items` and `gameSlots` must outlive it; nullptr without a server, without the models (the
    // dark horse stops with an error if one is alive, and the characters' body without Player.bmd, at 0x4f9580) or
    // without Item.bmd (*[0x7758550]: what reads it stops with an error). `gameSlots` is the load's slot table
    // (GameModels::TextureSlots), which the map's special models follow (WorldModels); without it, from 0x69. Without
    // Text.bmd (`texts`), the HUD stops with an error at the first text it draws. `chat` is what the chat input reads;
    // empty, without a filter and without the set names.
    GameScene(const SceneContext& context, Session::ServerSession* session,
              const Models::IModelLibrary* models = nullptr, const Tables::ItemTable* items = nullptr,
              const Models::ModelTextureSlots* gameSlots = nullptr, const Tables::GateTable* gates = nullptr,
              const Tables::SkillTable* skills = nullptr, const Tables::TextTable* texts = nullptr,
              GameChatTables chat = {});

    ~GameScene() override;

    // Without `context.world` or `context.cloth`, the error: the wait lives in the first and its closes spend the
    // second's rand(). It uploads the cursors and the windows (WindowTextureSet) and the HUD sands (SandTextureSet); a
    // missing one, the error.
    Core::Expected<void, std::string> Enter() override;
    // 0x636290 and the cloth. After the wait it runs the characters (0x508f00) and stops with an error at the first
    // stage MuRet does not have; there the scene stays in Failure. After a cut, nothing.
    void Step(const Input::InputState& input) override;
    // 0x63723a onward, with the frame not held: what MuRet has, in the original's order, up to the first stage it does
    // not have. There the frame stops and the scene stays in Failure. Held, or after a cut, nothing.
    void Render(Render::Frame::SceneCanvas& canvas) override;
    // 0x6371a6..0x63722e: without the world loaded it holds without reading; with it, it reads the counter and holds
    // with more than 30.
    void PrepareFrame() override;
    // Releases the terrain tiles, the object models the draw and the step uploaded, and the textures Enter uploaded.
    void Leave() override;
    // None: without a connection, the game goes on (Q-C70).
    [[nodiscard]] std::optional<Kernel::SceneId> Next() const override;
    [[nodiscard]] bool WantsToQuit() const override;
    [[nodiscard]] bool WantsTextInput() const override;
    // What the last PrepareFrame decided; before the first, it holds.
    [[nodiscard]] bool HoldsTheLastFrame() const override;
    // The draw's cut, with the address of what is missing; empty while it does not stop.
    [[nodiscard]] std::optional<std::string> Failure() const override;

    // The mouse segment the last draw left (0x620480 into 0x7d366c0), for MoveHero's picking (CL7.4); empty before the
    // first.
    [[nodiscard]] const std::optional<Terrain::TerrainPickingSegment>& MouseRay() const;
    // The tooltips' port the HUD gets: with a GUI host, from Enter to Leave.
    [[nodiscard]] const Ui::TooltipPorts& TooltipPort() const;
    // The tooltips' documents opened again with those of `documents`, for a test to draw through the port while no
    // piece of the game shows a box yet.
    [[nodiscard]] Core::Expected<void, std::string>
    OpenTheTooltips(std::span<const GameGui::TooltipDocument> documents);

private:
    std::unique_ptr<GameFrame> m_frame;
};
} // namespace Client::Scenes

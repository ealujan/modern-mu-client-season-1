#pragma once

#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/PoseBuffer.h"
#include "Kernel/WorldState.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/Widget.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeModelLibraries.h"
#include "support/FakeTextureStore.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The game's dialogs, the panels' dialog and the /move window as the dialogs family records them (interface step 6,
// family 7, Task 1): a HUD frame's world with one state of one of them, drawn by the HUD's functions at their points of
// the frame (data/dialogs/). The texts are drawn by the fake letters, so that a text is a textured quad named by its
// pixels, and read from the game's own Text.bmd.
namespace Client::Tests
{
// What a state sets: on the world of a DialogScene or on the one of a scene that plays presses (the openers are the
// game's own), plus what the state asks of the mouse and the frame.
struct DialogSetup
{
    Kernel::WorldState& world;
    const Tables::GameData& data;
    Render::Text::ITextMeasure& measure;
    // In the reference units of the canvas the piece is drawn on.
    Ui::Point mouse{};
    // A click waits for the frame (the paged arrows spend it).
    bool click = false;
    // An arrow key is held (the EDITs' caret lights at once).
    bool arrowHeld = false;
    // GetTickCount() of the frame (the panels' dialog's timer).
    std::uint32_t tick = 0;
};

// Which piece of the frame a state draws: the dialogs' stage, the panels' dialog (the end of the HUD's windows), the
// overlays with the /move window, or the dialog's 3D item.
enum class DialogPiece : std::uint8_t
{
    Dialogs,
    PanelDialog,
    Move,
    Item,
};

struct DialogState
{
    std::string name;
    DialogPiece piece = DialogPiece::Dialogs;
    std::function<void(DialogSetup& setup)> open;
    // The state's own screen; empty for the two sizes every state is recorded on.
    std::optional<Core::PixelSize> screen{};
};

// The 49 windows' states, in the order they are recorded.
[[nodiscard]] std::span<const DialogState> DialogStates();

// The screens `state` is recorded on.
[[nodiscard]] std::vector<Core::PixelSize> DialogScreensOf(const DialogState& state);

// A HUD frame's world, its rand() and its 2D, fresh for each state.
struct DialogScene
{
    static constexpr std::uint32_t Seed = 0x2d1a10c5u;

    explicit DialogScene(const Tables::GameData& tables) : data(tables) {}

    Kernel::WorldState world;
    Crt::CrtRandom random{Seed};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer text{cache, sprites, log};
    const Tables::GameData& data;
    Ui::Point mouse{};
    bool arrowHeld = false;
    std::uint32_t tick = 0;

    // Opens `state` on this scene's world and takes what it asks of the frame.
    void Open(const DialogState& state);
};

// The HUD's context over a scene, as the dialogs' tests build it.
Ui::GameHudContext DialogContextOf(DialogScene& scene);

// What the 3D items need to draw: the UI pass over made-up models.
struct DialogItemsRig
{
    TriangleModels uiModels;
    Render::ModelBatch models;
    Kernel::PoseBuffer poseCarry;
    Actors::Drawing::ItemSpecialDrawContext special;
    Actors::Drawing::ItemDrawContext itemContext;

    Items::UiItemResources Resources(DialogScene& scene, Core::PixelSize screen);
    [[nodiscard]] std::vector<glm::vec3> TriangleOrigins() const;
};

// The state's piece, drawn by the HUD's function as the HUD calls it at its point of the frame. `rig` is the 3D items'
// when the piece is the dialog's item.
Core::Expected<void, std::string> DrawTheDialogPiece(DialogScene& scene, const DialogState& state,
                                                     DialogItemsRig* rig = nullptr);

// The name of what a slot draws: the game's art by its file, a text by its pixels.
std::string DialogTextureName(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot);

// What the dialogs' globals hold: 0x7d3a10c and 0x7d3a110, the buttons' states, the page, 0x6c932e, the panels'
// dialog's handle and elapsed seconds, the EDITs' lengths and focus, the overlay mode, the last text measure and the
// DC's font and text colors.
std::string DialogProbeOf(const Kernel::WorldState& world);

// The piece's quads, hand-off, rand() and counters as the recording lines hold them (the draw's error, if it stopped).
std::string DialogAfterLine(const DialogScene& scene, const DialogState& state, Core::PixelSize screen,
                            const Core::Expected<void, std::string>& drawn);
} // namespace Client::Tests

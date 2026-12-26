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
#include "Render/SpriteVertex.h"
#include "support/GuiParity.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteBatch.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Tables/ItemSetTables.h"
#include "Ui/GameHudContext.h"
#include "Ui/Widget.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeModelLibraries.h"
#include "support/FakeTextureStore.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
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
    // The screen the state is drawn on, for the mouse points that depend on the font's step.
    Core::PixelSize screen{1024, 768};
    // The scene's rand(), for the openers that are packets (the event boxes close panels with it); empty where a state
    // is opened on a world that has none of its own.
    Crt::CrtRandom* random = nullptr;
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
    // The name of the state it is a hovered, pressed or caret-lit version of; its quads must differ from that one's
    // (lesson 13). Empty for the plain states.
    std::string twin{};
    // The earlier state it is byte for byte: its quads, hand-off and after line are the named state's (lesson 13: the
    // state's name does not tell it from that one, and a test asserts it). Empty for a state no other repeats.
    std::string sameAs{};
};

// 0x61ccb0's art of the dialogs: Message_box, ok, ok2, cancel and cancel2; the boxes' frame (Message_box1 and 2), the
// paged arrows (CursorSitDown), 0xa8's button (win_button) and the bundle list's bar (win_scrollbar).
inline constexpr std::array<std::uint16_t, 13> DialogArtSlots{0xf0, 0xf1,  0xf2,  0xf3,  0xf4,  0xfb, 0xfc,
                                                              0x09, 0x646, 0x649, 0x10f, 0x667, 0x668};

// The lines of after.txt, at `path`: what each recorded case left, without the header.
[[nodiscard]] std::vector<std::string> RecordedAfterLines(const std::filesystem::path& path);

// The 49 windows' states, in the order they are recorded.
[[nodiscard]] std::span<const DialogState> DialogStates();

// The screens `state` is recorded on.
[[nodiscard]] std::vector<Core::PixelSize> DialogScreensOf(const DialogState& state);

// The text drawer the dialogs draw through: it forwards to the cache's drawer and keeps each text's bytes, in draw
// order (ruling R5: the fake letters hold only the lengths).
class DialogTextTap final : public Render::Frame::ITextDrawer
{
public:
    explicit DialogTextTap(Render::Frame::ITextDrawer& inner) : m_inner(inner) {}

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        return m_inner.Measure(font, text);
    }
    [[nodiscard]] float LetterGrowth(Render::Text::FontKind font) const override
    {
        return m_inner.LetterGrowth(font);
    }
    void Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override;
    void DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override;
    void DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                     int columns) override;
    void DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                             int firstColumn, int columns) override;
    void DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                   const Render::Text::BoxShape& box, bool clampY) override;

    // Each drawn text's bytes as hex ("-" for an empty one), in draw order.
    std::vector<std::string> drawn;

private:
    void Keep(std::string_view text);

    Render::Frame::ITextDrawer& m_inner;
};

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
    DialogTextTap tap{text};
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
// dialog's handle and elapsed seconds, the EDITs' lengths, focus and draw counters, the click the frame still holds
// (the paged arrows spend it), the bundle list's frame kept for its step (0x46ebe0), the overlay mode, the last text
// measure and the DC's font and text colors.
std::string DialogProbeOf(const Kernel::WorldState& world);

// The first quad of the piece the frame draws after the state's: the tooltips after the dialogs, the Crywolf interface
// (the first piece of steps 19 to 31 of the HUD's stage that draws, after the panels' dialog of step 18) after the
// panels' dialog, the set label after /move and the cursor after the dialog's item. Drawn by its own function on the
// scene after the state's piece.
struct DialogNextQuad
{
    bool drawn = false;
    std::array<Render::SpriteVertex, 6> vertices{};
    Render::BlendMode blend = Render::BlendMode::Alpha;
    bool alphaTest = true;
    std::optional<Render::TextureSlot> texture;
    // Its line of after.txt: its six vertices as bits and the blend, alpha test and texture it went out with.
    std::string text;
};

// The cursor shown after the state's piece: in a real frame with nothing open between, it is the next piece that
// flushes the batch.
[[nodiscard]] Core::Expected<void, std::string> ShowTheCursorAfter(DialogScene& scene);

// ItemSetOption.bmd with one used set, for the set label after /move.
[[nodiscard]] const Tables::ItemSetTables& SetLabelTables();

// What makes the next piece draw something: the skill tooltip the tooltips show, the Crywolf notice's message, the set
// label's byte. A real frame's test sets it in its world the same way.
void PrepareTheNextPiece(Kernel::WorldState& world, DialogPiece piece);

// Call it after DialogAfterLine, which reads the world before it changes.
DialogNextQuad DialogNextQuadOf(DialogScene& scene, const DialogState& state);

// A state's line of handoff.txt: "in", the batch when the piece starts drawing in a real frame, and "out", the batch
// when it stops (the header of handoff.txt says where each is read in a real frame).
[[nodiscard]] std::string HandOffLineOf(const DialogState& state, Core::PixelSize screen, const BatchHandOff& in,
                                        const BatchHandOff& out);

// The piece's rand(), globals, counters and the bytes of each text it drew, as the recording lines hold them (the
// draw's error, if it stopped).
std::string DialogAfterLine(const DialogScene& scene, const DialogState& state, Core::PixelSize screen,
                            const Core::Expected<void, std::string>& drawn);
} // namespace Client::Tests

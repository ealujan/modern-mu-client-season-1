#pragma once

#include "Core/PixelSize.h"
#include "Hud/MapBannerView.h"
#include "Ui/CursorView.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// What the cursor (in the game, the login and the selection) and the map's banner draw and leave (over the world Task
// 5), recorded before they move to documents: data/cursor/ and data/map-banner/. Each state is reached as the game
// reaches it (the server's packets, the mouse, the buttons and keys) on the real scenes. The recording is what the
// ported drawing drew; the pieces are now documents, read from the GUI's flushes of the frame against the same files.
namespace Client::Tests
{
// A recorded state: `twin` names a state that must draw something else, `sameAs` one that must draw the same quads.
struct CursorState
{
    std::string_view name;
    std::string_view twin{};
    std::string_view sameAs{};
};

inline constexpr std::array<Core::PixelSize, 2> CursorScreens{{{1024, 768}, {1920, 1080}}};

// The game's states, then the front end's (their names start with "entrada-" or "seleccion-").
[[nodiscard]] std::span<const CursorState> CursorStates();
[[nodiscard]] std::span<const CursorState> BannerStates();

// One piece of the frame: the quads it drew and the batch it leaves (`drawn.handOff`, "out"), and the batch it got
// ("in"). `inSeen` and `outSeen` are false where the frame has no seam to read it at.
struct DrawnPiece
{
    RecordedCase drawn;
    BatchHandOff in{};
    bool inSeen = false;
    bool outSeen = false;
};

// A state drawn: the cursor's pieces in the frame's order (two in the game, one in the front end), the banner's none or
// one, and the line of what the frame left.
struct DrawnFrame
{
    std::vector<DrawnPiece> pieces;
    std::string after;
    // The cursor's states: the view of what the frame left, and the batch ShowTheGameCursor leaves after showing it to
    // a port that draws nothing, over one left additive and in another color (the game's states only).
    std::optional<Ui::CursorView> view{};
    std::optional<BatchHandOff> shown{};
    // The banner's states: the view its document was shown in the recorded frame.
    std::optional<Hud::MapBannerView> banner{};
    // Whether the 3D was drawn between the two cursors (the dialog's item).
    bool modelsBetween = false;
    // Whether nothing was drawn after the second cursor (the game's states; the front end's is read from the end).
    bool cursorLast = false;
};

[[nodiscard]] DrawnFrame DrawnCursorState(const CursorState& state, Core::PixelSize screen);
[[nodiscard]] DrawnFrame DrawnBannerState(const CursorState& state, Core::PixelSize screen);

// The five targets, 0x78abb08's repair mode, the push cursor's flag, the mouse on the UI, the dialog, the key pad, the
// open panels and the safe zone. The rand() is the frame line's.
[[nodiscard]] std::string CursorProbe(const GuiScene& scene);

// A press script played with each frame's line followed by the probe and the cursors it drew.
[[nodiscard]] std::vector<std::string> PlayedGameScript();
[[nodiscard]] std::vector<std::string> PlayedLoginScript();
[[nodiscard]] std::vector<std::string> PlayedSelectionScript();
} // namespace Client::Tests

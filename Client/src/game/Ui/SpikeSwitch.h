#pragma once

#include "GameApi.h"
#include "Render/UiImage.h"

#include <array>
#include <cstdint>
#include <vector>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Render
{
class SpriteBatch;
}

// Spike (never merged): with MURET_SPIKE_RMLUI set, the ported bar and chat lines are not drawn when the RmlUi spike
// (src/app/Spike/) shows their replacement. The variable is a comma list of documents: bar, inventory, chat, tooltip,
// login (the account window, the server list and the version line) and selection (the selection bar).
namespace Client::Ui
{
// Which of the ported windows the spike replaced were open in the frame just drawn: the ported Draw sets its flag when
// the switch is on and returns; SceneRuns reads and clears them before the swap.
struct SpikeSeen
{
    bool account = false;
    bool serverList = false;
    bool selectionBar = false;
};

// The bottom bar's values as its ported drawing computes them (GameHud.cpp), for the RmlUi bar that draws in its place
// with the same art, at the same points of the 2D (SpriteBatch::Mark). Filled each frame the switch "bar" is on.
// A help box (0x554340) of the bar, recorded instead of drawn: its layer (the marker it draws at), its place and text.
struct SpikeHelp
{
    std::uint8_t layer = 0;
    int x = 0;
    int y = 0;
    std::string text;
};

struct SpikeBar
{
    // 20. The bottom bar (0x5a9290): the dragons, before the three strips.
    bool dragons = false;
    // 23. The experience (0x5abcd0): the fill's width in reference units and the phase digit, with a level.
    bool experience = false;
    float experienceWidth = 0.0f;
    int experienceDigit = 0;
    // 24. The AG (0x5a8cc0): the fill's height (0 to 36) and the number.
    int agHeight = 0;
    int ag = 0;
    // 29. The main bar (0x5a9630): the orbs' missing parts, the poison's green orb, the buttons pressed, the numbers.
    float missingLife = 0.0f;
    float missingMana = 0.0f;
    bool poisoned = false;
    bool partyOpen = false;
    bool characterOpen = false;
    bool inventoryOpen = false;
    bool commandsOpen = false;
    bool guildOpen = false;
    int cellX = 0;
    int cellY = 0;
    int life = 0;
    int mana = 0;
    int quickSlots[3] = {0, 0, 0};
    // The helps of the frame, in drawing order (emptied at the bar's first marker).
    std::vector<SpikeHelp> helps;
};

// The RmlUi layers of the bar, in drawing order: under (dragons and strips), middle (experience and AG), over (orbs,
// buttons and numbers).
inline constexpr std::uint8_t SpikeBarUnder = 1;
inline constexpr std::uint8_t SpikeBarMiddle = 2;
inline constexpr std::uint8_t SpikeBarOver = 3;
// After the friends' icons: the commands and guild buttons pressed, and their helps.
inline constexpr std::uint8_t SpikeBarButtons = 4;
// After the skill icon: the numbers.
inline constexpr std::uint8_t SpikeBarNumbers = 5;

[[nodiscard]] GAME_API SpikeBar& SpikeBarNow();

// A glColor as the ported drawing leaves it before a quad, in floats.
struct SpikeTint
{
    float red = 1.0f;
    float green = 1.0f;
    float blue = 1.0f;
};

// The inventory window (0x5f2340) as its ported drawing computes it (GameInventoryHud.cpp), for the RmlUi window that
// draws in its place at its point of the 2D (marker SpikeInventoryLayer). Filled each frame the switch "inventory" is
// on and the window is open.
struct SpikeInventory
{
    // The corner, on the right canvas (450, or 260 beside the character or party window).
    int x = 0;
    int y = 0;
    // 0x5e2460's twelve backgrounds in their drawing order (8, 7, 2, 3, 4, 0, 1, 5, 6, 9, 10, 11): each one's warning
    // color; the helmet's (2) is not drawn with class 3.
    std::array<SpikeTint, 12> equipment{};
    bool helmet = true;
    // 0x5e3660's 8 × 8 boxes: with an item (InventoryBox2) or empty (Item_box), and the warning color.
    std::array<bool, 64> filled{};
    std::array<SpikeTint, 64> cells{};
    std::string title;
    std::string zenLabel;
    std::string zenAmount;
    std::uint32_t zenColor = 0;
    // The foot's buttons: close, repair (its second picture with the repair mode on) and the personal shop (the second
    // with a shop open).
    bool close = false;
    bool repair = false;
    bool repairOn = false;
    bool shop = false;
    bool shopOpen = false;
    // 0x40e720's "[setitem]" label and its color (grey, or gold with a set option).
    std::string setLabel;
    SpikeTint setColor{};
    // The foot's helps, under the mouse.
    std::vector<SpikeHelp> helps;
};

inline constexpr std::uint8_t SpikeInventoryLayer = 6;

// A text a window records instead of drawing: which line it is, the text, the font (Render::Text::FontKind), the
// colors (0xAABBGGRR) and the glColor it would be drawn with.
struct SpikeLine
{
    std::string field;
    std::string text;
    std::uint8_t font = 0;
    std::uint32_t color = 0;
    std::uint32_t background = 0;
    std::array<float, 4> tint{1.0f, 1.0f, 1.0f, 1.0f};
    // The blend it is drawn with (Render::BlendMode).
    std::uint8_t blend = 0;
    // A text whose place the code computes (a centered dialog row): its x (the center when centered) and y from the
    // window's corner, and the box in pixels it is centered in (SpikeInBox). Placed texts no name claims go to the
    // document's `placed` list.
    std::uint8_t placement = 0;
    int x = 0;
    int y = 0;
    int box = 0;
    // A text drawn by its columns at pixels (SpikeAtPixels): the first column shown; x and y are pixels and box the
    // column count.
    int first = 0;
    // A bubble's line (SpikeBoxed): "x y width rows prefixColumns prefixColor clampY", the pixels and the box
    // ITextDrawer::DrawBoxed takes.
    std::string shape{};
};

// SpikeLine::placement.
inline constexpr std::uint8_t SpikeFromLeft = 1;
inline constexpr std::uint8_t SpikeCentered = 2;
inline constexpr std::uint8_t SpikeInBox = 3;
// 0x467060's mode 1 with a width: `box` pixels from x, a wider text showing from column cx − box (DrawClipped).
inline constexpr std::uint8_t SpikeClipped = 4;
// An EDIT's text as ITextDrawer::DrawColumnsAtPixels draws it: from pixel (x, y), `box` columns from column `first`.
inline constexpr std::uint8_t SpikeAtPixels = 5;
// A bubble's line as ITextDrawer::DrawBoxed draws it (SpikeLine::shape).
inline constexpr std::uint8_t SpikeBoxed = 6;
// A text as ITextDrawer::DrawColumns draws it: from (x, y), `box` columns from column `first` (below 0, background).
inline constexpr std::uint8_t SpikeColumns = 7;
// A text as ITextDrawer::DrawClippedAtLeft draws it: from (x, y), what falls left of 0 cut off (the slides' strip).
inline constexpr std::uint8_t SpikeClippedAtLeft = 8;

// The character window (0x5ee2e0) as its ported drawing computes it (GameCharacterHud.cpp), for the RmlUi window at its
// point of the 2D (marker SpikeCharacterLayer). Filled each frame the switch "character" is on and the window is open.
struct SpikeCharacter
{
    int x = 0;
    int y = 0;
    // The stats' backgrounds: 5, or 6 for the Dark Lord.
    int backs = 0;
    // Every text in drawing order.
    std::vector<SpikeLine> texts;
    // With points to distribute, one button per stat, pressed or not.
    std::vector<bool> pressed;
    std::vector<SpikeHelp> helps;
};

inline constexpr std::uint8_t SpikeCharacterLayer = 7;

// A picture a window records instead of drawing: which one it is, its texture slot, its blend (Render::BlendMode) and
// glColor.
struct SpikeQuad
{
    std::string field;
    std::uint16_t slot = 0;
    std::uint8_t blend = 0;
    std::array<float, 4> tint{1.0f, 1.0f, 1.0f, 1.0f};
};

// A grid box (Ui::WindowDrawing::DrawTheGridBoxes): its corner from the window's, whether an item fills it and the
// warning glColor.
struct SpikeCell
{
    float left = 0.0f;
    float top = 0.0f;
    bool filled = false;
    std::array<float, 4> tint{1.0f, 1.0f, 1.0f, 1.0f};
};

// Any other window, recorded by the shared primitives (Ui::WindowDrawing) and the window's own code while
// SpikeRecording() points at it: its corner, its texts and pictures by name, and its helps. The document draws each
// named thing at its own place.
// A color box (SpriteBatch::ColorQuad) a window records instead of drawing (Ui::WindowDrawing::ColorQuad): its corner
// from the window's, its size, the glColor and the blend, in drawing order.
struct SpikeRect
{
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::array<float, 4> tint{1.0f, 1.0f, 1.0f, 1.0f};
    std::uint8_t blend = 0;
    // A picture's alpha test: off after a color box (SpriteBatch::DisableTextureAndAlphaTest) until a blend is set.
    bool alphaTest = true;
};

// A piece of an ordered window (the center dialogs, whose places their code computes): a picture (its place, tint
// and blend in `rect`, its slot and UVs), a color box (`rect`) or a text (`line`), in the order the port draws them.
inline constexpr std::uint8_t SpikePicturePiece = 1;
inline constexpr std::uint8_t SpikeBoxPiece = 2;
inline constexpr std::uint8_t SpikeTextPiece = 3;
// A picture's shape: scaled from reference units (the plain quad), at pixels (OriginalQuad without scaling) or turned
// around its center (SpriteBatch::RotatedQuad, `angle` degrees).
inline constexpr std::uint8_t SpikeShapePlain = 0;
inline constexpr std::uint8_t SpikeShapePixels = 1;
inline constexpr std::uint8_t SpikeShapeRotated = 2;
// The front end's image (SpriteBatch::Image): `image` is all of it, its place in its own space.
inline constexpr std::uint8_t SpikeShapeUiImage = 3;
struct SpikePiece
{
    std::uint8_t kind = 0;
    SpikeRect rect;
    std::uint16_t slot = 0;
    std::array<float, 4> uv{};
    SpikeLine line;
    std::uint8_t shape = SpikeShapePlain;
    float angle = 0.0f;
    Render::UiImage image{};
    // In a window with its own canvases (SpikeWindow::ownCanvases), the one the piece was drawn on: "left", "center",
    // "right", "projected", "scene" or "stretch", and " grown" for ScreenLayout::Grown's.
    std::string canvas;
};

struct SpikeWindow
{
    int x = 0;
    int y = 0;
    // The batch the scope marked, for the texts drawn without one (Ui::DrawHudLine).
    Render::SpriteBatch* sprites = nullptr;
    // Ordered (SpikeScope's last argument): every picture, color box and text goes to `pieces`, in order.
    bool ordered = false;
    // The front end's stages, whose pieces lie on several canvases: each piece names its own.
    bool ownCanvases = false;
    std::vector<SpikePiece> pieces;
    std::vector<SpikeLine> texts;
    std::vector<SpikeQuad> quads;
    std::vector<SpikeHelp> helps;
    std::vector<SpikeCell> cells;
    std::vector<SpikeRect> rects;
    // Other values the document places by (a bar's width, in dp), by name.
    std::vector<std::pair<std::string, std::string>> values;
};

// The windows recorded this way, each at its own marker.
inline constexpr std::uint8_t SpikeCommandsLayer = 8;
inline constexpr std::uint8_t SpikePartyLayer = 9;
inline constexpr std::uint8_t SpikeGuildLayer = 10;
inline constexpr std::uint8_t SpikeShopLayer = 11;
inline constexpr std::uint8_t SpikeVaultLayer = 12;
inline constexpr std::uint8_t SpikeTradeLayer = 13;
inline constexpr std::uint8_t SpikeChaosLayer = 14;
inline constexpr std::uint8_t SpikeDevilSquareLayer = 15;
inline constexpr std::uint8_t SpikeBloodCastleLayer = 16;
inline constexpr std::uint8_t SpikePersonalShopLayer = 17;
inline constexpr std::uint8_t SpikeTrainerLayer = 18;
inline constexpr std::uint8_t SpikeQuestLayer = 19;
inline constexpr std::uint8_t SpikePetLayer = 20;
inline constexpr std::uint8_t SpikeSecondGuildLayer = 21;
inline constexpr std::uint8_t SpikeEventChipLayer = 22;
inline constexpr std::uint8_t SpikeCastleSeniorLayer = 23;
inline constexpr std::uint8_t SpikeCastleRegistrationLayer = 24;
inline constexpr std::uint8_t SpikeCastleHuntLayer = 25;
inline constexpr std::uint8_t SpikeSiegeWeaponLayer = 26;
inline constexpr std::uint8_t SpikeSiegeGateLayer = 27;
inline constexpr std::uint8_t SpikeDialogLayer = 28;
inline constexpr std::uint8_t SpikeGuildTabsLayer = 29;
inline constexpr std::uint8_t SpikePartyListLayer = 30;
inline constexpr std::uint8_t SpikeMessagesLayer = 31;
inline constexpr std::uint8_t SpikeNoticesLayer = 32;
inline constexpr std::uint8_t SpikeChatLogLayer = 33;
inline constexpr std::uint8_t SpikeChatInputLayer = 34;
inline constexpr std::uint8_t SpikeWorldLabelsLayer = 35;
inline constexpr std::uint8_t SpikeHeroWarningsLayer = 36;
inline constexpr std::uint8_t SpikePartyLifeLayer = 37;
inline constexpr std::uint8_t SpikeHealthBarsLayer = 38;
inline constexpr std::uint8_t SpikeTooltipsLeftLayer = 39;
inline constexpr std::uint8_t SpikeTooltipsCenterLayer = 40;
inline constexpr std::uint8_t SpikeTooltipsRightLayer = 41;
// The old windows: a letter's 3D portrait ends a layer, the windows after it go to the next of these four.
inline constexpr std::uint8_t SpikeOldWindowsLayer = 42;
inline constexpr std::uint8_t SpikeOldWindowsLayers = 4;
// The cursor, drawn twice a frame (0x6376d7 and 0x6376e1): the second time on the next layer.
inline constexpr std::uint8_t SpikeCursorLayer = 46;
// The grids' numbers (0x5f7840), the bar's skill icon and list (0x5a9630) and the friends' icons on the bar (0x4a5120).
inline constexpr std::uint8_t SpikeGridNumbersLayer = 48;
inline constexpr std::uint8_t SpikeBarSkillLayer = 49;
inline constexpr std::uint8_t SpikeBarFriendsLayer = 50;
// The 2D pass's other stages, each an ordered window on its canvas (the move window on the left edge).
inline constexpr std::uint8_t SpikeWorldTextsLayer = 51;
inline constexpr std::uint8_t SpikeHoverLayer = 52;
inline constexpr std::uint8_t SpikeEventTimeLayer = 53;
inline constexpr std::uint8_t SpikeDuelRequestLayer = 54;
inline constexpr std::uint8_t SpikeOverlaysLayer = 55;
inline constexpr std::uint8_t SpikeMoveLayer = 56;
inline constexpr std::uint8_t SpikeSetLabelLayer = 57;
// The HUD's steps that draw only now and then (0x637660), each an ordered window on the canvas it is drawn on: the war
// and soccer scores, the switch holders, the status icons, the macro time, an event's countdown and its castle's time
// and points, the duel score, the slides, the siege's clock, the map's banner, the siege's panel and skill, and
// Crywolf's interface and contract.
inline constexpr std::uint8_t SpikeWarScoreLayer = 58;
inline constexpr std::uint8_t SpikeSwitchHoldersLayer = 59;
inline constexpr std::uint8_t SpikeStatusIconsLayer = 60;
inline constexpr std::uint8_t SpikeMacroTimeLayer = 61;
inline constexpr std::uint8_t SpikeEventCountdownLayer = 62;
inline constexpr std::uint8_t SpikeCastlePointsLayer = 63;
inline constexpr std::uint8_t SpikeDuelScoreLayer = 64;
inline constexpr std::uint8_t SpikeSlidesLayer = 65;
inline constexpr std::uint8_t SpikeBattleClockLayer = 66;
inline constexpr std::uint8_t SpikeMapBannerLayer = 67;
inline constexpr std::uint8_t SpikeSiegePanelLayer = 68;
inline constexpr std::uint8_t SpikeBattleSkillLayer = 69;
inline constexpr std::uint8_t SpikeCrywolfLayer = 70;
inline constexpr std::uint8_t SpikeCrywolfContractLayer = 71;
// The front end (the login, the selection and the loading screen): each 2D stage an ordered window with its own
// canvases (Ui::WindowDrawing::FrontEndSpikeScope), on one of these layers; a 3D picture in the middle of a stage (the
// create window's preview) ends a layer and the rest goes to the next.
inline constexpr std::uint8_t SpikeFrontEndLayer = 72;
inline constexpr std::uint8_t SpikeFrontEndLayers = 6;

[[nodiscard]] GAME_API SpikeWindow& SpikeWindowNow(std::uint8_t layer);
// The window being recorded, or none; and the name the next recorded text or picture takes (Ui::SpikeName).
[[nodiscard]] GAME_API SpikeWindow*& SpikeRecording();
[[nodiscard]] GAME_API std::string& SpikeFieldNow();
[[nodiscard]] GAME_API std::uint8_t& SpikeLayerNow();
// Where the next recorded text goes (SpikeLine's placement, x and y), taken by it.
struct SpikePlacement
{
    std::uint8_t placement = 0;
    int x = 0;
    int y = 0;
    int box = 0;
    int first = 0;
    std::string shape{};
};
[[nodiscard]] GAME_API SpikePlacement& SpikePlacementNow();

// A named value of the window being recorded, if one is.
inline void SpikeValue(std::string_view name, std::string value)
{
    if (SpikeWindow* window = SpikeRecording(); window != nullptr)
        window->values.emplace_back(std::string(name), std::move(value));
}

inline void SpikeName(std::string_view field)
{
    SpikeFieldNow() = std::string(field);
}

// The next recorded text's place, in reference units from the screen's corner (made relative to the window's).
inline void SpikePlace(int x, int y, std::uint8_t placement, int box = 0)
{
    if (SpikeWindow* window = SpikeRecording(); window != nullptr)
        SpikePlacementNow() = SpikePlacement{
            .placement = placement, .x = x - window->x, .y = y - window->y, .box = box, .first = 0, .shape = {}};
}

// Whether the window being recorded is an ordered one: there everything the port draws becomes a piece, named or not.
inline bool SpikeOrdered()
{
    const SpikeWindow* window = SpikeRecording();
    return window != nullptr && window->ordered;
}

// The same, unless the caller already placed the next text.
inline void SpikePlaceUnlessPlaced(int x, int y, std::uint8_t placement, int box = 0)
{
    if (SpikePlacementNow().placement == 0)
        SpikePlace(x, y, placement, box);
}

// The name of the next thing recorded, taken: empty if none was given.
[[nodiscard]] inline std::string SpikeTakeName()
{
    std::string field = std::move(SpikeFieldNow());
    SpikeFieldNow().clear();
    return field;
}

[[nodiscard]] GAME_API SpikeCharacter& SpikeCharacterNow();

[[nodiscard]] GAME_API SpikeInventory& SpikeInventoryNow();

// One instance, in Game: an inline function's static would be one per binary (Game is a shared library with hidden
// inlines), and SceneRuns, in main, would read a copy the ported windows never set.
[[nodiscard]] GAME_API SpikeSeen& SpikeSeenNow();

// MURET_SPIKE_STILL (the comparison's captures): the world under the 2D painted black and the help banner, whose
// message rand() picks at a moment that depends on the frame count, left out, so nothing but the interface changes a
// pixel.
[[nodiscard]] inline bool SpikeStill()
{
    static const bool still = std::getenv("MURET_SPIKE_STILL") != nullptr;
    return still;
}

[[nodiscard]] inline bool SpikeShows(std::string_view document)
{
    static const std::string list = []
    {
        const char* value = std::getenv("MURET_SPIKE_RMLUI");
        return value != nullptr ? std::string(value) : std::string();
    }();
    std::size_t start = 0;
    while (start <= list.size())
    {
        std::size_t end = list.find(',', start);
        if (end == std::string::npos)
            end = list.size();
        if (std::string_view(list).substr(start, end - start) == document)
            return true;
        start = end + 1;
    }
    return false;
}
} // namespace Client::Ui

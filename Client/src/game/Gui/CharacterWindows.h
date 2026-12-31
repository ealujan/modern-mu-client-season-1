#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/CharacterView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

// The character window's season1 document (interface step 6): personaje.rml (stage 18, on the Right canvas), bound to
// a model "character" that holds a Hud::CharacterView. The document takes no input: the game keeps every press, and
// reads the window's corner and its places back from their zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view CharacterModelName = "character";
inline constexpr std::array<std::string_view, 1> CharacterDocuments{"personaje"};

// The words of the kind fields (a paragraph of contracts.md).
inline constexpr std::string_view CharacterContractNotes =
    "- `pkLevel`, the colour of the name, the class and the server, is the hero's PK level: `nivel-0` to `nivel-5`,\n"
    "  and `nivel-otro` for any other.\n"
    "- `stat0Kind` to `stat4Kind` are `base`, or `sumado` when the items add to the stat.\n"
    "- `damageKind` is `normal` or `resaltado`.\n"
    "- `pressed0` to `pressed4`, the look of a stat's button, are `normal` or `apretado`.";

// What the document shows: kinds are words.
struct CharacterFields
{
    std::string pkLevel;
    std::string name;
    std::string className;
    std::string server;
    float classAlpha = 1.0f;
    float serverAlpha = 1.0f;
    bool darkLord = false;
    std::string level;
    std::string experience;
    std::string pointsLine;
    std::string letters;
    std::array<std::string, 5> stats{};
    std::array<std::string, 5> statKinds{};
    std::string damage;
    std::string damageKind;
    std::string defense;
    std::string speed;
    std::string life;
    std::string mana;
    std::string magic;
    std::string skillDamage;
    bool skillDamageLower = false;
    bool pointsShown = false;
    std::string points;
    int pointsLeft = 0;
    std::array<std::string, 5> pressed{};
    bool closeHelpShown = false;
    std::string closeHelpText;
};

// The model "character": each field of a Hud::CharacterView under its name, stats[i] as stat<i> and stat<i>Kind,
// pressed[i] as pressed<i> and closeHelp.shown as closeHelpShown. Kinds are words; the two alphas are exact floats.
// Its zones are the window's places the game asks about (contracts.md).
class GAME_API CharacterModel
{
public:
    CharacterModel();
    // The model keeps pointers to its own variables.
    CharacterModel(const CharacterModel&) = delete;
    CharacterModel& operator=(const CharacterModel&) = delete;
    CharacterModel(CharacterModel&&) = delete;
    CharacterModel& operator=(CharacterModel&&) = delete;
    ~CharacterModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Hud::CharacterView& view);

private:
    Gui::GuiModel m_model{std::string(CharacterModelName)};
    // What the document shows.
    CharacterFields m_shown;
};

class GAME_API CharacterWindows
{
public:
    // The skin's personaje.rml (season1's where it lacks one) bound to a model "character". `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<CharacterWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes it.
    ~CharacterWindows();
    CharacterWindows(const CharacterWindows&) = delete;
    CharacterWindows& operator=(const CharacterWindows&) = delete;
    CharacterWindows(CharacterWindows&&) = delete;
    CharacterWindows& operator=(CharacterWindows&&) = delete;

    // The view's fields (Changed for what differs), the document laid out on `canvas` and updated; the layout from its
    // zones (the original's box for one it lacks or hides), whole units by truncation. None without `personaje`.
    [[nodiscard]] std::optional<Kernel::CharacterLayout> Show(const Hud::CharacterView& view,
                                                              const Render::CanvasTransform& canvas);
    // The window, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    CharacterWindows();

    // Before the layers, which read it.
    CharacterModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui

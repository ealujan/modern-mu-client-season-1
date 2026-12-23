#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Kernel/WindowLayouts.h"
#include "Pets/PetView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The pet window's and the raven label's season1 documents (interface step 6): mascota.rml (the pet button and window,
// on the Right canvas) and mascota-cuervo.rml (the raven's label, on the RightTop one), both bound to a model "pet"
// that holds a Pets::PetView. The documents take no input: the game keeps every press, and reads the window's places
// back from their zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view PetModelName = "pet";
// In the order of Pets::PetLayer.
inline constexpr std::array<std::string_view, 2> PetDocuments{"mascota", "mascota-cuervo"};

// The kinds of the contract's fields (a paragraph of contracts.md).
inline constexpr std::string_view PetContractNotes =
    "- The tabs' kinds, `elegida` and `otra`, are not words of their own: `tab` is the chosen tab's index (0 or 1),\n"
    "  and the other one is `otra`.\n"
    "- `content`, what the window's tab shows, is `nada` (the window is closed), `caballo`, `sin-caballo`, `cuervo`\n"
    "  or `sin-cuervo` (the tab's pet, or its missing text).";

// A line of the column, or one of the raven's commands.
struct PetItem
{
    std::string text;
    int top = 0;
    // The leadership falls short (a line only).
    bool lacking = false;
};

// What the documents show: kinds are words.
struct PetFields
{
    bool characterOpen = false;
    bool windowOpen = false;
    bool buttonHelpShown = false;
    std::string buttonHelpText;
    int tab = 0;
    std::string title;
    std::string horseName;
    bool closeHelpShown = false;
    std::string closeHelpText;
    std::string content;
    std::string name;
    std::string missing;
    std::string level;
    std::vector<PetItem> lines;
    float durabilityTop = 0.0f;
    float durabilityWidth = 0.0f;
    bool commandsShown = false;
    std::string commandsTitle;
    std::vector<PetItem> commands;
    int commandHelp = -1;
    std::string commandHelpText;
    bool ravenShown = false;
    std::string ravenName;
    int ravenNameEnd = 0;
    float ravenLeft = 0.0f;
    float orderLeft = 0.0f;
    float orderU = 0.0f;
    float orderV = 0.0f;
    int gaugeFill = 0;
    bool orderHelpShown = false;
    std::string orderHelpText;
};

// The model "pet": each field of a Pets::PetView under its name, a help as <name>Shown and <name>Text, content as a
// word, lines as records (text, top, lacking) and commands as records (text, top,
// lacking). Its zones are the window's places the game asks about (contracts.md).
class GAME_API PetModel
{
public:
    PetModel();
    // The model keeps pointers to its own variables.
    PetModel(const PetModel&) = delete;
    PetModel& operator=(const PetModel&) = delete;
    PetModel(PetModel&&) = delete;
    PetModel& operator=(PetModel&&) = delete;
    ~PetModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the documents show marked Changed.
    void Fill(const Pets::PetView& view);

private:
    Gui::GuiModel m_model{std::string(PetModelName)};
    // What the documents show, and the records their lists read.
    PetFields m_shown;
    std::vector<Gui::GuiRecord> m_lines;
    std::vector<Gui::GuiRecord> m_commands;
};

class GAME_API PetWindows
{
public:
    // The skin's two documents (season1's where it lacks one) bound to a model "pet". `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<PetWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~PetWindows();
    PetWindows(const PetWindows&) = delete;
    PetWindows& operator=(const PetWindows&) = delete;
    PetWindows(PetWindows&&) = delete;
    PetWindows& operator=(PetWindows&&) = delete;

    // The view's fields (Changed for what differs), the layer's document laid out on `canvas` and updated. For Window,
    // the layout from its zones (the original's box for one it lacks or hides), whole units by truncation; none
    // without `mascota`, and always none for Raven.
    [[nodiscard]] std::optional<Kernel::PetLayout> Show(Pets::PetLayer layer, const Pets::PetView& view,
                                                        const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(Pets::PetLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    PetWindows();

    [[nodiscard]] std::optional<Kernel::PetLayout> LayoutNow() const;

    // Before the layers, which read it.
    PetModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui

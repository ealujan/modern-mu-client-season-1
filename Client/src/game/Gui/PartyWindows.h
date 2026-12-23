#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Party/PartyView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/Text/FontSet.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The party's season1 documents (interface step 6, family 4a): grupo-vida.rml (stage 3, the life bars over the heads),
// grupo.rml (stage 18, the open window) and grupo-lista.rml (stage 18, the list with the window closed), bound to one
// model "party" that holds a Party::PartyView. The documents take no input: the game keeps every press, and reads the
// window's corner and its places back from their zones (Place).
namespace Client::GameGui
{
inline constexpr std::string_view PartyModelName = "party";
// The party's documents, one for each Party::PartyLayer in its order.
inline constexpr std::array<std::string_view, 3> PartyDocuments{"grupo-vida", "grupo", "grupo-lista"};

// The word a document reads in `font` for a font: normal, bold, bigbold, other12 or credits.
[[nodiscard]] GAME_API std::string_view FontNameOf(Render::Text::FontKind font);

// What the documents show of a member, a list row and a bar over a head: the fields as they read them, kinds as words.
struct PartyMemberFields
{
    int slot = 0;
    std::string kind;
    std::string name;
    std::string map;
    std::string cell;
    std::string numbers;
    float life = 0.0f;
    bool kickShown = false;
    bool kickPressed = false;
    bool kickHelpShown = false;
    std::string kickHelpText;

    friend bool operator==(const PartyMemberFields&, const PartyMemberFields&) = default;
};

struct PartyRowFields
{
    float left = 0.0f;
    float top = 0.0f;
    bool backShown = true;
    bool hovered = false;
    int tenths = 0;
    std::string mark;
    std::string name;

    friend bool operator==(const PartyRowFields&, const PartyRowFields&) = default;
};

struct PartyBarFields
{
    float left = 0.0f;
    float top = 0.0f;
    bool hovered = false;
    int tenths = 0;
    std::string text;

    friend bool operator==(const PartyBarFields&, const PartyBarFields&) = default;
};

struct PartyFields
{
    bool lifeShown = false;
    std::string lifeFont;
    std::string lifeTextColor;
    std::string lifeTextBackground;
    std::vector<PartyBarFields> bars;
    std::string title;
    bool emptyParty = false;
    std::array<std::string, 7> emptyLines;
    std::vector<PartyMemberFields> members;
    bool closeHelpShown = false;
    std::string closeHelpText;
    bool listShown = false;
    float listLeft = 0.0f;
    float listEnd = 0.0f;
    float listSides = 0.0f;
    std::vector<PartyRowFields> list;
};

// The model "party": each field of a Party::PartyView under its name (closeHelp.shown is closeHelpShown, emptyLines[i]
// is emptyLine<i>). The members, the list's rows and the bars are lists of records (item.slot, item.kind, item.name...;
// item.left, item.top...), whose floats are exact. A member's kind is `lider` or `normal`, a row's mark `normal`,
// `lejos` or `marcado`. Its zones are the window's places the game asks about (contracts.md).
class GAME_API PartyModel
{
public:
    PartyModel();
    // The model keeps pointers to its own variables.
    PartyModel(const PartyModel&) = delete;
    PartyModel& operator=(const PartyModel&) = delete;
    PartyModel(PartyModel&&) = delete;
    PartyModel& operator=(PartyModel&&) = delete;
    ~PartyModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from `view`, each that differs from what the documents show marked Changed.
    void Fill(Party::PartyLayer layer, const Party::PartyView& view);

private:
    Gui::GuiModel m_model{std::string(PartyModelName)};
    // What the documents show.
    PartyFields m_shown;
    std::vector<Gui::GuiRecord> m_bars;
    std::vector<Gui::GuiRecord> m_members;
    std::vector<Gui::GuiRecord> m_list;
};

class GAME_API PartyWindows
{
public:
    // The skin's three party documents (season1's where it lacks one) bound to one model "party". `host` outlives
    // them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<PartyWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~PartyWindows();
    PartyWindows(const PartyWindows&) = delete;
    PartyWindows& operator=(const PartyWindows&) = delete;
    PartyWindows(PartyWindows&&) = delete;
    PartyWindows& operator=(PartyWindows&&) = delete;

    // The window's fields from `view` laid out on `canvas`: the corner from the zone `party`, the layout from the
    // others (the original's box for a zone it lacks or hides). None without the zone `party`.
    [[nodiscard]] std::optional<Party::PartyPlace> Place(const Party::PartyView& view,
                                                         const Render::CanvasTransform& canvas);
    // The layer's fields from `view` (Changed for what differs), the documents laid out on `canvas` and the layer's
    // updated: its zones answer from now on.
    void Show(Party::PartyLayer layer, const Party::PartyView& view, const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(Party::PartyLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    PartyWindows();

    // Before the layers, which read it.
    PartyModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui

#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Guild/GuildView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The guild's season1 documents (interface step 6, family 4b): guerra.rml (HUD stage 2, the war score on the Hud's
// top), gremio.rml (the guild window with its three tabs), gremio-crear.rml (the guild master's window with its mark
// editor), both at their turns in stage 18, and gremio-cargos.rml (the positions window, at the panels' dialog), bound
// to one model "guild" that holds the Guild::*View of the layer shown. The documents take no input: the game keeps
// every press and reads the windows' corners and places back from their zones (Place).
namespace Client::GameGui
{
inline constexpr std::string_view GuildModelName = "guild";
// The guild's documents, one for each Guild::GuildLayer in its order.
inline constexpr std::array<std::string_view, 4> GuildDocuments{"guerra", "gremio", "gremio-crear", "gremio-cargos"};

// What the documents show of an old button: its size, its label's place from its corner, its look as words and the font
// its label goes out in. A record list of one item: the template `s1-boton` reads it as `button.<name>`.
struct GuildButtonFields
{
    int width = 0;
    int height = 0;
    std::string label;
    int labelLeft = 0;
    int labelTop = 0;
    std::string kind;
    std::string over;
    std::string font{"normal"};

    friend bool operator==(const GuildButtonFields&, const GuildButtonFields&) = default;
};

// A side of the war score or of the soccer's, as a record the document reads as `item.<name>`.
struct GuildWarFields
{
    int slot = 0;
    std::string mark;
    std::string score;
    std::string name;
    std::string kind;

    friend bool operator==(const GuildWarFields&, const GuildWarFields&) = default;
};

// A text the game draws in a box: the text and the first column and width it goes out in (empty: as it is).
struct GuildTextFields
{
    std::string text;
    std::string columns;

    friend bool operator==(const GuildTextFields&, const GuildTextFields&) = default;
};

struct GuildFields
{
    // 2.
    bool warShown = false;
    float warLeft = 0.0f;
    int warTextLeft = 0;
    std::vector<GuildWarFields> war;
    bool soccerShown = false;
    float soccerLeft = 0.0f;
    int soccerTextLeft = 0;
    std::vector<GuildWarFields> soccer;
    // The panels' dialog.
    int positionsX = 0;
    int positionsY = 0;
    bool assistantChosen = false;
    bool battleMasterChosen = false;
    // The blend of the first choice's frame and text, and of the second's and the rest: after a filled frame the batch
    // draws without the alpha test, until a button sets its blend.
    std::string positionsMode0{"alpha"};
    std::string positionsMode1{"alpha"};
    std::array<GuildTextFields, 4> positionsTexts;
    // The font and the colors a text goes out in, as a document reads them: a word and 0xAABBGGRR in hex.
    std::string positionsFont{"normal"};
    std::string positionsTextColor{"ffffffff"};
    std::string positionsTextBackground{"00000000"};
    std::vector<GuildButtonFields> positionsOk;
    std::vector<GuildButtonFields> positionsCancel;
};

// The model "guild": each field of a Guild::*View under its name; the buttons, the list bars and the rows are lists of
// records (contracts.md). Its zones are the windows' places the game asks about.
class GAME_API GuildModel
{
public:
    GuildModel();
    // The model keeps pointers to its own variables.
    GuildModel(const GuildModel&) = delete;
    GuildModel& operator=(const GuildModel&) = delete;
    GuildModel(GuildModel&&) = delete;
    GuildModel& operator=(GuildModel&&) = delete;
    ~GuildModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from `views`, each that differs from what the documents show marked Changed.
    void Fill(Guild::GuildLayer layer, const Guild::GuildViews& views);

private:
    Gui::GuiModel m_model{std::string(GuildModelName)};
    // What the documents show, and the records they read.
    GuildFields m_shown;
    std::vector<Gui::GuiRecord> m_war;
    std::vector<Gui::GuiRecord> m_soccer;
    std::vector<Gui::GuiRecord> m_positionsOk;
    std::vector<Gui::GuiRecord> m_positionsCancel;
};

class GAME_API GuildWindows
{
public:
    // The skin's four guild documents (season1's where it lacks one) bound to one model "guild". `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GuildWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~GuildWindows();
    GuildWindows(const GuildWindows&) = delete;
    GuildWindows& operator=(const GuildWindows&) = delete;
    GuildWindows(GuildWindows&&) = delete;
    GuildWindows& operator=(GuildWindows&&) = delete;

    // The layer laid out on `canvas` with its view: the corner from its wrapper's zone, the places from the others (the
    // original's box for a zone it lacks or hides). None without the wrapper, and for the war score, which has none.
    [[nodiscard]] std::optional<Guild::GuildPlace> Place(Guild::GuildLayer layer, const Guild::GuildViews& views,
                                                         const Render::CanvasTransform& canvas);
    // The layer's fields from `views`, the documents laid out on `canvas` and the layer's updated.
    void Show(Guild::GuildLayer layer, const Guild::GuildViews& views, const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(Guild::GuildLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    GuildWindows();

    // Before the layers, which read it.
    GuildModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui

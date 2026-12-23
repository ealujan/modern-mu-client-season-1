#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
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

// What the guild's documents must know that no field says (paragraphs of contracts.md): the band of a chosen row, and
// which colours are data.
inline constexpr std::string_view GuildContractNotes =
    "- A row whose `kind` is `elegida` is the chosen one, and its band is not the same in every window: the guild's\n"
    "  rows (`FillTheRowBand`) draw it with the band at 0.5, while the lists that name their rows by `RowKindOf` (the\n"
    "  old lists of the other windows, whose bar is `s1-barra-vieja`) draw their `elegida` with the band at 0.3.\n"
    "- A text's colour in these documents (`textColor`, a header's `color`, `createTextColor`, "
    "`positionsTextColor`...)\n"
    "  is data: the colour the original's DC held when it drew that text, not a closed set of kinds. A skin recolours "
    "a\n"
    "  kind of text with `mu-tint`; the kinds that are a closed set (a row's `elegida`, a button's look) are words.";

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

// A list's box, arrows, track and thumb as the template `s1-barra-lista` reads them (`item.<name>`): the places and
// sizes are the exact floats the game worked out.
struct GuildBarFields
{
    int boxLeft = 0;
    int boxTop = 0;
    int boxWidth = 0;
    int boxHeight = 0;
    float arrowX = 0.0f;
    float upY = 0.0f;
    float downY = 0.0f;
    bool upPressed = false;
    bool downPressed = false;
    float trackX1 = 0.0f;
    float trackX2 = 0.0f;
    float trackTop = 0.0f;
    float track = 0.0f;
    float thumbX = 0.0f;
    float thumbWidth = 0.0f;
    float thumbTop = 0.0f;
    float thumbHeight = 0.0f;
    float tipY = 0.0f;

    friend bool operator==(const GuildBarFields&, const GuildBarFields&) = default;
};

// A header over a list, where the game puts it, in the font and colors the DC holds then.
struct GuildHeaderFields
{
    std::string text;
    int left = 0;
    int top = 0;
    std::string font{"normal"};
    std::string color{"ffffffff"};
    std::string background{"00000000"};

    friend bool operator==(const GuildHeaderFields&, const GuildHeaderFields&) = default;
};

// A row of the notice, the members or the unions: where the game puts it (`left`, `top`), the band's exact width, its
// kind (`elegida` or empty) and its texts. The members' `rank` is `maestro`, `asistente`, `maestro-de-batalla` or
// empty.
struct GuildRowFields
{
    int left = 0;
    int top = 0;
    float bandWidth = 0.0f;
    std::string kind;
    // The blend its texts draw in: the batch's, which a band before them leaves without the alpha test.
    std::string mode{"alpha"};
    std::string text;
    std::string rank;
    std::string rankText;
    std::string rankColumns;
    std::string server;
    int serverLeft = 0;
    std::string mark;
    std::string number;
    int numberLeft = 0;

    friend bool operator==(const GuildRowFields&, const GuildRowFields&) = default;
};

// A line of the union tab without a union, from the corner.
struct GuildLineFields
{
    int top = 0;
    std::string text;
    std::string kind;

    friend bool operator==(const GuildLineFields&, const GuildLineFields&) = default;
};

// A color's square of the mark editor, as a record the document reads as `item.<name>`: the texture the game painted it
// in and the place of its frame from the editor's grid or palette (the game's step: 15 and 20 units).
struct GuildSwatchFields
{
    std::string mark;
    int left = 0;
    int top = 0;

    friend bool operator==(const GuildSwatchFields&, const GuildSwatchFields&) = default;
};

struct GuildFields
{
    // The guild window, 18.
    int windowX = 0;
    int windowY = 0;
    // The blend of what the batch draws without the alpha test, for the templates.
    std::string modeNoTest{"alpha-notest"};
    std::string windowTitle;
    bool inGuild = false;
    std::string guildLine;
    std::array<std::string, 3> noGuildLines;
    bool closeHelpShown = false;
    std::string closeHelpText;
    int tab = 0;
    std::array<GuildTextFields, 3> tabLabels;
    // The font and colors the tab's texts go out in.
    std::string textFont{"bold"};
    std::string textColor{"ffffffff"};
    std::string textBackground{"00000000"};
    std::string markSource;
    std::array<GuildTextFields, 4> info;
    GuildTextFields noticeTitle;
    std::vector<GuildBarFields> noticeBar;
    std::vector<GuildHeaderFields> noticeHeaders;
    std::vector<GuildRowFields> notice;
    // The blend the notice's frame draws in: the batch's after the rows (without blend), or after the list's head.
    std::string noticeFrameMode{"alpha-notest"};
    std::vector<GuildButtonFields> leaveButton;
    bool membersShown = false;
    std::vector<GuildBarFields> membersBar;
    std::vector<GuildHeaderFields> membersHeaders;
    std::vector<GuildRowFields> members;
    bool masterButtonsShown = false;
    std::vector<GuildButtonFields> assignButton;
    std::vector<GuildButtonFields> dismissButton;
    std::vector<GuildButtonFields> kickButton;
    bool noUnion = false;
    std::vector<GuildLineFields> noUnionLines;
    std::vector<GuildBarFields> unionsBar;
    std::vector<GuildHeaderFields> unionsHeaders;
    std::vector<GuildRowFields> unions;
    bool unionButtonsShown = false;
    bool unionKickShown = false;
    std::vector<GuildButtonFields> unionLeaveButton;
    std::vector<GuildButtonFields> unionKickButton;

    // 18, the guild master's window: the corner, the page, its title and the question or the guild's line, the four
    // buttons and the close button with its help. The close button draws in the blend the button before it left.
    int createX = 0;
    int createY = 0;
    int createPage = 0;
    std::string createTitle;
    bool createHasGuild = false;
    std::string createQuestion;
    GuildTextFields createGuildLine;
    std::vector<GuildButtonFields> createButton;
    std::vector<GuildButtonFields> createMarkButton;
    std::vector<GuildButtonFields> createBackButton;
    std::vector<GuildButtonFields> createNextButton;
    std::string createCloseMode{"alpha"};
    bool createCloseHelpShown = false;
    std::string createCloseHelpText;
    // Pages 1 and 2: "name", the field as the game drew it and the mark editor, in the blend the batch holds there.
    std::string createNameLabel;
    bool createFieldShown = false;
    std::string createFieldText;
    bool createFieldMasked = false;
    bool createFieldMultiline = false;
    int createFieldFirstColumn = 0;
    int createFieldCaretRow = 0;
    int createFieldCaretColumn = -1;
    int createFieldSelectionStart = 0;
    int createFieldSelectionEnd = 0;
    bool createFieldBlackUnder = false;
    int createFieldRowHeight = 0;
    int createFieldVisibleLines = 0;
    int createFieldLineCount = 0;
    std::string createEditorMode{"alpha"};
    std::vector<GuildSwatchFields> createCells;
    std::vector<GuildSwatchFields> createPalette;
    std::vector<GuildSwatchFields> createChosen;
    std::string createFirstRow;
    std::string createSecondRow;
    // Page 3: "name : <name>" with the colors the DC holds, and the new mark.
    GuildTextFields createName;
    std::string createTextColor{"ffffffff"};
    std::string createTextBackground{"00000000"};
    std::string createNewMark;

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
    ~GuildModel();

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from `views`, each that differs from what the documents show marked Changed.
    void Fill(Guild::GuildLayer layer, const Guild::GuildViews& views);
    // Only what a window is asked its place with (its corner, its tab or page): its texts and its rows stay the last
    // shown, so that the documents do not take them out and write them again in every frame.
    void Move(Guild::GuildLayer layer, const Guild::GuildViews& views);

    // The lists of records the documents read.
    struct Lists;

private:
    Gui::GuiModel m_model{std::string(GuildModelName)};
    // What the documents show, and the lists of records they read.
    GuildFields m_shown;
    std::unique_ptr<Lists> m_lists;
};

class GAME_API GuildWindows
{
public:
    // The skin's four guild documents (season1's where it lacks one) bound to one model "guild". `host` and `log`
    // outlive them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GuildWindows>, std::string> Open(Gui::GuiHost& host,
                                                                                         Core::Log& log);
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

    [[nodiscard]] std::optional<Guild::GuildPlace> PlaceThePositions(const Guild::GuildViews& views,
                                                                     const Render::CanvasTransform& canvas);
    [[nodiscard]] std::optional<Guild::GuildPlace> PlaceTheCreate(const Guild::GuildViews& views,
                                                                  const Render::CanvasTransform& canvas);
    [[nodiscard]] std::optional<Guild::GuildPlace> PlaceTheWindow(const Guild::GuildViews& views,
                                                                  const Render::CanvasTransform& canvas);

    // Before the layers, which read it.
    GuildModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
    Core::Log* m_log = nullptr;
    // Whether a skin's resized grid or palette was already warned about.
    bool m_gridWarned = false;
    bool m_paletteWarned = false;
};
} // namespace Client::GameGui

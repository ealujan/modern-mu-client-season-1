#pragma once

#include "Guild/GuildState.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/EditView.h"
#include "Ui/OldControlViews.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The guild's windows as plain data (interface step 6, social Task 5): what the guild window with its three tabs, the
// guild master's window, the positions window and the war score read of the game, in their order and with their
// rand(), for the guild's documents to show. Texts in UTF-8, as the game composes them; a row's or a button's look is a
// kind. A mark is the texture slot the game painted it in (Guild::GuildMarkTextures), uploaded in the fill.
namespace Client::Guild
{
// A text the game draws in a box (0x5542f0): `boxed` says it goes out in `width` columns from `column` (a centered
// one has the column the game measured, the others the measure of the text against the box) and not as it is.
struct GuildText
{
    std::string text;
    bool boxed = false;
    std::int32_t column = 0;
    std::int32_t width = 0;
};

// One of the guild's old lists as 0x47a810 draws it: its frame and bar, the headers over it and the font and colors the
// headers go out in (what the DC holds when the list is drawn).
struct GuildListHeader
{
    std::string text;
    std::int32_t left = 0;
    std::int32_t top = 0;
};

struct GuildListView
{
    Ui::OldListFrame frame;
    std::vector<GuildListHeader> headers;
    Render::Text::FontKind headerFont = Render::Text::FontKind::Normal;
    Render::Text::TextColors headerColors{};
};

struct GuildNoticeRowView
{
    std::int32_t top = 0;
    // "elegida" or empty (0x46c2c0's band, alpha 0.5).
    std::string kind;
    std::string text;
};

struct GuildMemberRowView
{
    std::int32_t top = 0;
    std::string kind;
    std::string name;
    // "maestro" (0x80), "asistente" (0x40), "maestro-de-batalla" (0x20) or empty: the rank's color and text.
    std::string rank;
    GuildText rankText;
    // The server + 1, or empty.
    std::string server;
};

struct GuildUnionRowView
{
    std::int32_t top = 0;
    std::string kind;
    Render::TextureSlot markSource{};
    std::string name;
    std::string number;
    std::int32_t numberLeft = 0;
};

struct GuildTabView
{
    GuildText label;
};

struct GuildNoUnionLine
{
    std::string text;
    // The last six, in white on 0xff0000cc.
    bool highlighted = false;
};

struct GuildWindowView
{
    // The corner.
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::string title;
    bool inGuild = false;
    // "%s ( Score:%d )", or without a guild the three lines 185 to 187.
    std::string guildLine;
    std::array<std::string, 3> noGuildLines;
    // The close button's help, with the mouse over it.
    bool closeHelpShown = false;
    std::string closeHelp;
    std::int32_t tab = 0;
    // The tabs, in white for the current one and at 0.6 for the others.
    std::array<GuildTabView, 3> tabs;
    // The font and colors the tab's texts go out in (what the tabs leave in the DC).
    Render::Text::FontKind textFont = Render::Text::FontKind::Bold;
    Render::Text::TextColors textColors{};

    // Tab 0.
    Render::TextureSlot markSource{};
    // The guild, the score, the members and the notice's writer, then the notice's title.
    std::array<GuildText, 4> info;
    GuildText noticeTitle;
    GuildListView noticeFrame;
    std::vector<GuildNoticeRowView> notice;
    Ui::OldButtonView leave;

    // Tab 1: the rows, and the master's three buttons.
    GuildListView membersFrame;
    bool membersShown = false;
    std::vector<GuildMemberRowView> members;
    bool masterButtonsShown = false;
    std::array<Ui::OldButtonView, GuildMemberButtonCount> masterButtons;

    // Tab 2: without a union, the lines 1257 to 1267; with one, the rows and the master's two buttons. `unionsBottom`
    // is the union list's base y, which hangs from the notice list's height (Q-C1293).
    bool noUnion = false;
    std::array<GuildNoUnionLine, 11> noUnionLines;
    GuildListView unionsFrame;
    std::vector<GuildUnionRowView> unions;
    std::int32_t unionsBottom = 0;
    bool unionButtonsShown = false;
    bool unionKickShown = false;
    Ui::OldButtonView unionLeave;
    Ui::OldButtonView unionKick;
};

// The guild master's window (0x654900), page 0 to 3.
struct SecondGuildView
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t page = 0;
    std::string title;
    // Page 0: the question (181) without a guild, or the guild's name and score, and the two buttons.
    bool hasGuild = false;
    std::string question;
    GuildText guildLine;
    Ui::OldButtonView create;
    Ui::OldButtonView mark;
    bool closeHelpShown = false;
    std::string closeHelp;
    // Pages 1 and 2: "name" in bold, the field (page 1), the new mark's editor.
    std::string nameLabel;
    Ui::EditView nameField;
    bool nameFieldShown = false;
    bool nameFieldFocused = false;
    // Page 3: the font and colors "name : <name>" goes out in (the title's, with the background at 0).
    Render::Text::TextColors textColors{};
    // Page 2: the hero's guild line, centered in the same place (Q-C1288).
    // The editor's 64 cells, the 16 of the palette and the chosen color, as the textures the game painted them in.
    std::array<Render::TextureSlot, 64> cellSources{};
    std::array<Render::TextureSlot, 16> paletteSources{};
    Render::TextureSlot chosenSource{};
    std::string firstRow;
    std::string secondRow;
    // Page 3: "name : <name>" and the new mark.
    GuildText name;
    Render::TextureSlot newMarkSource{};
    Ui::OldButtonView back;
    Ui::OldButtonView next;
};

// The positions window (0x64f1c0).
struct GuildPositionsView
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    // The two boxes, the chosen one filled.
    bool assistantChosen = false;
    bool battleMasterChosen = false;
    // The assistant's, the battle master's, the question with the name and the hint.
    std::array<GuildText, 4> texts;
    // The question, the two choices' texts and the hint, in the font and colors the DC holds then.
    Render::Text::FontKind textFont = Render::Text::FontKind::Normal;
    Render::Text::TextColors textColors{};
    Ui::OldButtonView ok;
    Ui::OldButtonView cancel;
};

// The war score (0x5a76b0, and the soccer's 0x5a7a01 after it).
struct GuildWarSide
{
    Render::TextureSlot markSource{};
    std::string score;
    std::string name;
    // "equipo" (in blue) or "otro" (in red).
    std::string kind;
};

struct WarScoreView
{
    bool shown = false;
    // _ftol of the world's width · 0.5 − 20, and the exact float it is painted at.
    std::int32_t left = 0;
    float exactLeft = 0.0f;
    std::array<GuildWarSide, 2> sides;
    // The soccer's, after it, in the same two places: the first one red and the second one blue.
    bool secondScore = false;
    std::array<GuildWarSide, 2> soccer;
    std::int32_t soccerLeft = 0;
    float soccerExactLeft = 0.0f;
};

enum class GuildLayer : std::uint8_t
{
    // guerra.rml, HUD stage 2.
    War,
    // gremio.rml, at its turn in 18.
    Window,
    // gremio-crear.rml, at its turn in 18.
    Create,
    // gremio-cargos.rml, at the panels' dialog.
    Positions,
};

struct GuildPlace
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    GuildLayout window;
    SecondGuildLayout create;
    GuildPositionsLayout positions;
};

// The views of one frame, one of them filled for the layer shown.
struct GuildViews
{
    const GuildWindowView* window = nullptr;
    const SecondGuildView* create = nullptr;
    const GuildPositionsView* positions = nullptr;
    const WarScoreView* war = nullptr;
};

// What the HUD asks of the guild's documents. Without them (empty functions in GuildState::ports, or no place), the
// corner is today's and the layout the default.
struct GuildPorts
{
    // The layer laid out with its view: its corner and its places.
    std::function<std::optional<GuildPlace>(GuildLayer layer, const GuildViews& views)> place;
    // The layer's view, at its point of the frame, drawn by its document. False: no document drew it (the temporary
    // drawing does).
    std::function<bool(GuildLayer layer, const GuildViews& views)> show;
};
} // namespace Client::Guild

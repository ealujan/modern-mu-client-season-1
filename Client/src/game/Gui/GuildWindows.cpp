#include "Gui/GuildWindows.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiTextures.h"
#include "Gui/PartyWindows.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Guild/GuildState.h"
#include "Guild/GuildView.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Ui/EditView.h"
#include "Ui/OldControlViews.h"
#include "Render/Text/FontSet.h"

#include <array>
#include <cstdint>
#include <vector>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
using Guild::GuildLayer;
using Guild::GuildViews;

// The places the game asks about: each window's corner and size, and what its steps read from the corner.
constexpr std::string_view PositionsZone = "positions";
constexpr std::string_view AssistantZone = "assistant";
constexpr std::string_view BattleMasterZone = "battleMaster";
constexpr std::string_view OkZone = "ok";
constexpr std::string_view CancelZone = "cancel";
constexpr std::string_view GuildZone = "guild";
constexpr std::string_view CloseZone = "close";
constexpr std::string_view TabZone = "tab";
constexpr std::string_view MembersZone = "members";
constexpr std::string_view NoticeZone = "notice";
constexpr std::string_view UnionsZone = "unions";
constexpr std::string_view MemberButtonZone = "memberButton";
constexpr std::string_view LeaveZone = "leave";
constexpr std::string_view UnionLeaveZone = "unionLeave";
constexpr std::string_view UnionKickZone = "unionKick";
constexpr std::string_view GuildMasterZone = "guildMaster";
constexpr std::string_view CreateZone = "create";
constexpr std::string_view MarkZone = "mark";
constexpr std::string_view NextZone = "next";
constexpr std::string_view BackZone = "back";
constexpr std::string_view NameFieldZone = "nameField";
constexpr std::string_view GridZone = "grid";
constexpr std::string_view PaletteZone = "palette";
constexpr std::array<std::string_view, 23> Zones{
    PositionsZone, AssistantZone,  BattleMasterZone, OkZone,          CancelZone, GuildZone,
    CloseZone,     TabZone,        MembersZone,      NoticeZone,      UnionsZone, MemberButtonZone,
    LeaveZone,     UnionLeaveZone, UnionKickZone,    GuildMasterZone, CreateZone, MarkZone,
    NextZone,      BackZone,       NameFieldZone,    GridZone,        PaletteZone};

constexpr std::size_t PositionsTexts = 4;
// 0x6535c0 and 0x653750: the mark editor's grid steps 15 units and its palette 20.
constexpr int EditorGridStep = 15;
constexpr int EditorPaletteStep = 20;

// 0x461890: the arrows stand 12 units in from the list's edges. 0x46c2c0: the server's number is 0x1e from the right.
constexpr double ListArrowInset = 12.0;
constexpr std::int32_t MemberServerRight = 0x1e;
// 0x651400: tab 2 without a union starts 0x62 below the corner and each line adds a step to the one before.
constexpr std::int32_t NoUnionFirstTop = 0x62;
constexpr std::array<std::int32_t, 11> NoUnionSteps{8, 0xf, 0xf, 0xf, 0xf, 0x19, 0xf, 0xf, 0x14, 0xf, 0xf};

struct EachBarField
{
    template <typename Bar, typename Visit> void operator()(Bar& shown, const GuildBarFields& view, Visit& visit) const
    {
        visit("boxLeft", shown.boxLeft, view.boxLeft);
        visit("boxTop", shown.boxTop, view.boxTop);
        visit("boxWidth", shown.boxWidth, view.boxWidth);
        visit("boxHeight", shown.boxHeight, view.boxHeight);
        visit("arrowX", shown.arrowX, view.arrowX);
        visit("upY", shown.upY, view.upY);
        visit("downY", shown.downY, view.downY);
        visit("upPressed", shown.upPressed, view.upPressed);
        visit("downPressed", shown.downPressed, view.downPressed);
        visit("trackX1", shown.trackX1, view.trackX1);
        visit("trackX2", shown.trackX2, view.trackX2);
        visit("trackTop", shown.trackTop, view.trackTop);
        visit("track", shown.track, view.track);
        visit("thumbX", shown.thumbX, view.thumbX);
        visit("thumbWidth", shown.thumbWidth, view.thumbWidth);
        visit("thumbTop", shown.thumbTop, view.thumbTop);
        visit("thumbHeight", shown.thumbHeight, view.thumbHeight);
        visit("tipY", shown.tipY, view.tipY);
    }
};

struct EachHeaderField
{
    template <typename Header, typename Visit>
    void operator()(Header& shown, const GuildHeaderFields& view, Visit& visit) const
    {
        visit("text", shown.text, view.text);
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("font", shown.font, view.font);
        visit("color", shown.color, view.color);
        visit("background", shown.background, view.background);
    }
};

struct EachRowField
{
    template <typename Row, typename Visit> void operator()(Row& shown, const GuildRowFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("bandWidth", shown.bandWidth, view.bandWidth);
        visit("kind", shown.kind, view.kind);
        visit("mode", shown.mode, view.mode);
        visit("text", shown.text, view.text);
        visit("rank", shown.rank, view.rank);
        visit("rankText", shown.rankText, view.rankText);
        visit("rankColumns", shown.rankColumns, view.rankColumns);
        visit("server", shown.server, view.server);
        visit("serverLeft", shown.serverLeft, view.serverLeft);
        visit("mark", shown.mark, view.mark);
        visit("number", shown.number, view.number);
        visit("numberLeft", shown.numberLeft, view.numberLeft);
    }
};

struct EachLineField
{
    template <typename Line, typename Visit>
    void operator()(Line& shown, const GuildLineFields& view, Visit& visit) const
    {
        visit("top", shown.top, view.top);
        visit("text", shown.text, view.text);
        visit("kind", shown.kind, view.kind);
    }
};

struct EachButtonField
{
    template <typename Button, typename Visit>
    void operator()(Button& shown, const GuildButtonFields& view, Visit& visit) const
    {
        visit("width", shown.width, view.width);
        visit("height", shown.height, view.height);
        visit("label", shown.label, view.label);
        visit("labelLeft", shown.labelLeft, view.labelLeft);
        visit("labelTop", shown.labelTop, view.labelTop);
        visit("kind", shown.kind, view.kind);
        visit("over", shown.over, view.over);
        visit("font", shown.font, view.font);
    }
};

struct EachWarField
{
    template <typename Side, typename Visit>
    void operator()(Side& shown, const GuildWarFields& view, Visit& visit) const
    {
        visit("slot", shown.slot, view.slot);
        visit("mark", shown.mark, view.mark);
        visit("score", shown.score, view.score);
        visit("name", shown.name, view.name);
        visit("kind", shown.kind, view.kind);
    }
};

struct EachSwatchField
{
    template <typename Swatch, typename Visit>
    void operator()(Swatch& shown, const GuildSwatchFields& view, Visit& visit) const
    {
        visit("mark", shown.mark, view.mark);
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
    }
};

// A record list of `shown`, in `records`.
template <typename Item, typename Each>
FieldList<Item, Each> ListOf(std::vector<Item>& shown, std::vector<Gui::GuiRecord>& records)
{
    return FieldList<Item, Each>{.shown = shown, .records = records, .each = {}};
}
} // namespace

// The lists of records the documents read.
struct GuildModel::Lists
{
    std::vector<Gui::GuiRecord> war;
    std::vector<Gui::GuiRecord> soccer;
    std::vector<Gui::GuiRecord> createButton;
    std::vector<Gui::GuiRecord> createMarkButton;
    std::vector<Gui::GuiRecord> createBackButton;
    std::vector<Gui::GuiRecord> createNextButton;
    std::vector<Gui::GuiRecord> createCells;
    std::vector<Gui::GuiRecord> createPalette;
    std::vector<Gui::GuiRecord> createChosen;
    std::vector<Gui::GuiRecord> positionsOk;
    std::vector<Gui::GuiRecord> positionsCancel;
    std::vector<Gui::GuiRecord> noticeBar;
    std::vector<Gui::GuiRecord> noticeHeaders;
    std::vector<Gui::GuiRecord> notice;
    std::vector<Gui::GuiRecord> leaveButton;
    std::vector<Gui::GuiRecord> membersBar;
    std::vector<Gui::GuiRecord> membersHeaders;
    std::vector<Gui::GuiRecord> members;
    std::vector<Gui::GuiRecord> assignButton;
    std::vector<Gui::GuiRecord> dismissButton;
    std::vector<Gui::GuiRecord> kickButton;
    std::vector<Gui::GuiRecord> noUnionLines;
    std::vector<Gui::GuiRecord> unionsBar;
    std::vector<Gui::GuiRecord> unionsHeaders;
    std::vector<Gui::GuiRecord> unions;
    std::vector<Gui::GuiRecord> unionLeaveButton;
    std::vector<Gui::GuiRecord> unionKickButton;
};

namespace
{
using Lists = GuildModel::Lists;

template <typename Visit>
void EachTextRun(std::string_view name, GuildTextFields& shown, const GuildTextFields& view, Visit& visit)
{
    visit(name, shown.text, view.text);
    visit(std::string(name) + "Columns", shown.columns, view.columns);
}

// 2.
template <typename Visit>
void EachWarScoreField(GuildFields& shown, const GuildFields& view, Lists& lists, Visit& visit)
{
    visit("warShown", shown.warShown, view.warShown);
    visit("warLeft", shown.warLeft, view.warLeft);
    visit("warTextLeft", shown.warTextLeft, view.warTextLeft);
    visit("war", ListOf<GuildWarFields, EachWarField>(shown.war, lists.war), view.war);
    visit("soccerShown", shown.soccerShown, view.soccerShown);
    visit("soccerLeft", shown.soccerLeft, view.soccerLeft);
    visit("soccerTextLeft", shown.soccerTextLeft, view.soccerTextLeft);
    visit("soccer", ListOf<GuildWarFields, EachWarField>(shown.soccer, lists.soccer), view.soccer);
}

// 18, the guild master's window.
template <typename Visit> void EachCreateField(GuildFields& shown, const GuildFields& view, Lists& lists, Visit& visit)
{
    visit("createX", shown.createX, view.createX);
    visit("createY", shown.createY, view.createY);
    visit("createPage", shown.createPage, view.createPage);
    visit("createTitle", shown.createTitle, view.createTitle);
    visit("createHasGuild", shown.createHasGuild, view.createHasGuild);
    visit("createQuestion", shown.createQuestion, view.createQuestion);
    EachTextRun("createGuildLine", shown.createGuildLine, view.createGuildLine, visit);
    visit("createButton", ListOf<GuildButtonFields, EachButtonField>(shown.createButton, lists.createButton),
          view.createButton);
    visit("createMarkButton",
          ListOf<GuildButtonFields, EachButtonField>(shown.createMarkButton, lists.createMarkButton),
          view.createMarkButton);
    visit("createBackButton",
          ListOf<GuildButtonFields, EachButtonField>(shown.createBackButton, lists.createBackButton),
          view.createBackButton);
    visit("createNextButton",
          ListOf<GuildButtonFields, EachButtonField>(shown.createNextButton, lists.createNextButton),
          view.createNextButton);
    visit("createCloseMode", shown.createCloseMode, view.createCloseMode);
    visit("createCloseHelpShown", shown.createCloseHelpShown, view.createCloseHelpShown);
    visit("createCloseHelpText", shown.createCloseHelpText, view.createCloseHelpText);
    visit("createNameLabel", shown.createNameLabel, view.createNameLabel);
    visit("createFieldShown", shown.createFieldShown, view.createFieldShown);
    visit("createFieldText", shown.createFieldText, view.createFieldText);
    visit("createFieldMasked", shown.createFieldMasked, view.createFieldMasked);
    visit("createFieldMultiline", shown.createFieldMultiline, view.createFieldMultiline);
    visit("createFieldFirstColumn", shown.createFieldFirstColumn, view.createFieldFirstColumn);
    visit("createFieldCaretRow", shown.createFieldCaretRow, view.createFieldCaretRow);
    visit("createFieldCaretColumn", shown.createFieldCaretColumn, view.createFieldCaretColumn);
    visit("createFieldSelectionStart", shown.createFieldSelectionStart, view.createFieldSelectionStart);
    visit("createFieldSelectionEnd", shown.createFieldSelectionEnd, view.createFieldSelectionEnd);
    visit("createFieldBlackUnder", shown.createFieldBlackUnder, view.createFieldBlackUnder);
    visit("createFieldRowHeight", shown.createFieldRowHeight, view.createFieldRowHeight);
    visit("createFieldVisibleLines", shown.createFieldVisibleLines, view.createFieldVisibleLines);
    visit("createFieldLineCount", shown.createFieldLineCount, view.createFieldLineCount);
    visit("createEditorMode", shown.createEditorMode, view.createEditorMode);
    visit("createCells", ListOf<GuildSwatchFields, EachSwatchField>(shown.createCells, lists.createCells),
          view.createCells);
    visit("createPalette", ListOf<GuildSwatchFields, EachSwatchField>(shown.createPalette, lists.createPalette),
          view.createPalette);
    visit("createChosen", ListOf<GuildSwatchFields, EachSwatchField>(shown.createChosen, lists.createChosen),
          view.createChosen);
    visit("createFirstRow", shown.createFirstRow, view.createFirstRow);
    visit("createSecondRow", shown.createSecondRow, view.createSecondRow);
    EachTextRun("createName", shown.createName, view.createName, visit);
    visit("createTextColor", shown.createTextColor, view.createTextColor);
    visit("createTextBackground", shown.createTextBackground, view.createTextBackground);
    visit("createNewMark", shown.createNewMark, view.createNewMark);
}

// The panels' dialog.
template <typename Visit>
void EachPositionsField(GuildFields& shown, const GuildFields& view, Lists& lists, Visit& visit)
{
    visit("positionsX", shown.positionsX, view.positionsX);
    visit("positionsY", shown.positionsY, view.positionsY);
    visit("assistantChosen", shown.assistantChosen, view.assistantChosen);
    visit("battleMasterChosen", shown.battleMasterChosen, view.battleMasterChosen);
    visit("positionsMode0", shown.positionsMode0, view.positionsMode0);
    visit("positionsMode1", shown.positionsMode1, view.positionsMode1);
    for (std::size_t index = 0; index < PositionsTexts; ++index)
        EachTextRun(std::format("positionsText{}", index), shown.positionsTexts[index], view.positionsTexts[index],
                    visit);
    visit("positionsFont", shown.positionsFont, view.positionsFont);
    visit("positionsTextColor", shown.positionsTextColor, view.positionsTextColor);
    visit("positionsTextBackground", shown.positionsTextBackground, view.positionsTextBackground);
    visit("positionsOk", ListOf<GuildButtonFields, EachButtonField>(shown.positionsOk, lists.positionsOk),
          view.positionsOk);
    visit("positionsCancel", ListOf<GuildButtonFields, EachButtonField>(shown.positionsCancel, lists.positionsCancel),
          view.positionsCancel);
}

// 18, the guild window: its frame and tabs.
template <typename Visit> void EachWindowFrameField(GuildFields& shown, const GuildFields& view, Visit& visit)
{
    visit("windowX", shown.windowX, view.windowX);
    visit("windowY", shown.windowY, view.windowY);
    visit("modeNoTest", shown.modeNoTest, view.modeNoTest);
    visit("windowTitle", shown.windowTitle, view.windowTitle);
    visit("inGuild", shown.inGuild, view.inGuild);
    visit("guildLine", shown.guildLine, view.guildLine);
    for (std::size_t index = 0; index < shown.noGuildLines.size(); ++index)
        visit(std::format("noGuildLine{}", index), shown.noGuildLines[index], view.noGuildLines[index]);
    visit("closeHelpShown", shown.closeHelpShown, view.closeHelpShown);
    visit("closeHelpText", shown.closeHelpText, view.closeHelpText);
    visit("tab", shown.tab, view.tab);
    for (std::size_t index = 0; index < shown.tabLabels.size(); ++index)
        EachTextRun(std::format("tabLabel{}", index), shown.tabLabels[index], view.tabLabels[index], visit);
    visit("textFont", shown.textFont, view.textFont);
    visit("textColor", shown.textColor, view.textColor);
    visit("textBackground", shown.textBackground, view.textBackground);
}

// 18, the guild window: the three tabs.
template <typename Visit>
void EachWindowTabsField(GuildFields& shown, const GuildFields& view, Lists& lists, Visit& visit)
{
    visit("markSource", shown.markSource, view.markSource);
    for (std::size_t index = 0; index < shown.info.size(); ++index)
        EachTextRun(std::format("info{}", index), shown.info[index], view.info[index], visit);
    EachTextRun("noticeTitle", shown.noticeTitle, view.noticeTitle, visit);
    visit("noticeBar", ListOf<GuildBarFields, EachBarField>(shown.noticeBar, lists.noticeBar), view.noticeBar);
    visit("noticeHeaders", ListOf<GuildHeaderFields, EachHeaderField>(shown.noticeHeaders, lists.noticeHeaders),
          view.noticeHeaders);
    visit("notice", ListOf<GuildRowFields, EachRowField>(shown.notice, lists.notice), view.notice);
    visit("noticeFrameMode", shown.noticeFrameMode, view.noticeFrameMode);
    visit("leaveButton", ListOf<GuildButtonFields, EachButtonField>(shown.leaveButton, lists.leaveButton),
          view.leaveButton);
    visit("membersShown", shown.membersShown, view.membersShown);
    visit("membersBar", ListOf<GuildBarFields, EachBarField>(shown.membersBar, lists.membersBar), view.membersBar);
    visit("membersHeaders", ListOf<GuildHeaderFields, EachHeaderField>(shown.membersHeaders, lists.membersHeaders),
          view.membersHeaders);
    visit("members", ListOf<GuildRowFields, EachRowField>(shown.members, lists.members), view.members);
    visit("masterButtonsShown", shown.masterButtonsShown, view.masterButtonsShown);
    visit("assignButton", ListOf<GuildButtonFields, EachButtonField>(shown.assignButton, lists.assignButton),
          view.assignButton);
    visit("dismissButton", ListOf<GuildButtonFields, EachButtonField>(shown.dismissButton, lists.dismissButton),
          view.dismissButton);
    visit("kickButton", ListOf<GuildButtonFields, EachButtonField>(shown.kickButton, lists.kickButton),
          view.kickButton);
    visit("noUnion", shown.noUnion, view.noUnion);
    visit("noUnionLines", ListOf<GuildLineFields, EachLineField>(shown.noUnionLines, lists.noUnionLines),
          view.noUnionLines);
    visit("unionsBar", ListOf<GuildBarFields, EachBarField>(shown.unionsBar, lists.unionsBar), view.unionsBar);
    visit("unionsHeaders", ListOf<GuildHeaderFields, EachHeaderField>(shown.unionsHeaders, lists.unionsHeaders),
          view.unionsHeaders);
    visit("unions", ListOf<GuildRowFields, EachRowField>(shown.unions, lists.unions), view.unions);
    visit("unionButtonsShown", shown.unionButtonsShown, view.unionButtonsShown);
    visit("unionKickShown", shown.unionKickShown, view.unionKickShown);
    visit("unionLeaveButton",
          ListOf<GuildButtonFields, EachButtonField>(shown.unionLeaveButton, lists.unionLeaveButton),
          view.unionLeaveButton);
    visit("unionKickButton", ListOf<GuildButtonFields, EachButtonField>(shown.unionKickButton, lists.unionKickButton),
          view.unionKickButton);
}

template <typename Visit>
void EachField(GuildLayer layer, GuildFields& shown, const GuildFields& view, Lists& lists, Visit& visit)
{
    switch (layer)
    {
    case GuildLayer::War:
        EachWarScoreField(shown, view, lists, visit);
        return;
    case GuildLayer::Window:
        EachWindowFrameField(shown, view, visit);
        EachWindowTabsField(shown, view, lists, visit);
        return;
    case GuildLayer::Positions:
        EachPositionsField(shown, view, lists, visit);
        return;
    case GuildLayer::Create:
        EachCreateField(shown, view, lists, visit);
        return;
    }
}

constexpr std::array<GuildLayer, 4> Layers{GuildLayer::War, GuildLayer::Window, GuildLayer::Create,
                                           GuildLayer::Positions};

std::size_t IndexOf(GuildLayer layer)
{
    return static_cast<std::size_t>(layer);
}

// A color as the eight hex digits the documents read: 0xAABBGGRR.
std::string HexOf(Render::PackedColor color)
{
    return std::format("{:08x}", Render::BitsOf(color));
}

GuildTextFields TextFieldsOf(const Guild::GuildText& run)
{
    return GuildTextFields{.text = run.text,
                           .columns = run.boxed ? std::format("{} {}", run.column, run.width) : std::string()};
}

GuildButtonFields ButtonFieldsOf(const Ui::OldButtonView& button, std::string_view font)
{
    return GuildButtonFields{.width = button.width,
                             .height = button.height,
                             .label = button.label,
                             .labelLeft = button.labelLeft - button.left,
                             .labelTop = button.labelTop - button.top,
                             .kind = button.kind,
                             .over = button.mouseOver ? "si" : "no",
                             .font = std::string(font)};
}

std::vector<GuildWarFields> SidesOf(const std::array<Guild::GuildWarSide, 2>& sides)
{
    std::vector<GuildWarFields> fields;
    int slot = 0;
    for (const Guild::GuildWarSide& side : sides)
    {
        fields.push_back({.slot = slot++,
                          .mark = Gui::GameSource(side.markSource),
                          .score = side.score,
                          .name = side.name,
                          .kind = side.kind});
    }
    return fields;
}

void FillTheWar(GuildFields& fields, const Guild::WarScoreView& view)
{
    fields.warShown = view.shown;
    fields.warLeft = view.exactLeft;
    fields.warTextLeft = view.left;
    if (view.shown)
        fields.war = SidesOf(view.sides);
    else
        fields.war.clear();
    fields.soccerShown = view.secondScore;
    fields.soccerLeft = view.soccerExactLeft;
    fields.soccerTextLeft = view.soccerLeft;
    if (view.secondScore)
        fields.soccer = SidesOf(view.soccer);
    else
        fields.soccer.clear();
}

void FillThePositions(GuildFields& fields, const Guild::GuildPositionsView& view)
{
    fields.positionsX = view.x;
    fields.positionsY = view.y;
    fields.assistantChosen = view.assistantChosen;
    fields.battleMasterChosen = view.battleMasterChosen;
    fields.positionsMode0 = view.assistantChosen ? "alpha-notest" : "alpha";
    fields.positionsMode1 = view.assistantChosen || view.battleMasterChosen ? "alpha-notest" : "alpha";
    for (std::size_t index = 0; index < PositionsTexts; ++index)
        fields.positionsTexts[index] = TextFieldsOf(view.texts[index]);
    const std::string_view font = FontNameOf(view.textFont);
    fields.positionsFont = std::string(font);
    fields.positionsTextColor = HexOf(view.textColors.text);
    fields.positionsTextBackground = HexOf(view.textColors.background);
    fields.positionsOk = {ButtonFieldsOf(view.ok, font)};
    fields.positionsCancel = {ButtonFieldsOf(view.cancel, font)};
}

// The list's places as 0x461890 left them, the sums as the x87 does them.
GuildBarFields BarFieldsOf(const Ui::OldListFrame& frame)
{
    using Math::F32;
    const double right = static_cast<double>(static_cast<float>(frame.left)) + static_cast<double>(frame.width);
    const std::int32_t bottom = frame.top + frame.height;
    GuildBarFields bar;
    bar.boxLeft = frame.left - 1;
    bar.boxTop = frame.top - 1;
    bar.boxWidth = frame.width + 1;
    bar.boxHeight = frame.height + 2;
    bar.arrowX = F32(right - ListArrowInset);
    bar.upY = F32(static_cast<double>(frame.top) - 1.0);
    bar.downY = F32(static_cast<double>(bottom) - ListArrowInset);
    bar.upPressed = frame.upPressed;
    bar.downPressed = frame.downPressed;
    bar.trackX1 = F32(right - static_cast<double>(frame.thumbWidth) + 1.0);
    bar.trackX2 = F32(right);
    bar.trackTop = frame.trackTop;
    bar.track = F32(static_cast<double>(frame.trackBottom) - static_cast<double>(frame.trackTop));
    bar.thumbX = F32(right - static_cast<double>(frame.thumbWidth) + 2.0);
    bar.thumbWidth = F32(static_cast<double>(frame.thumbWidth) - 2.0);
    bar.thumbTop = frame.thumbTop;
    bar.thumbHeight = frame.thumbHeight;
    bar.tipY = F32(static_cast<double>(frame.placedThumbHeight) + static_cast<double>(frame.thumbTop) - 1.0);
    return bar;
}

float BandWidthOf(const Ui::OldListFrame& frame)
{
    return Math::F32(static_cast<double>(frame.width) - static_cast<double>(frame.thumbWidth) + 1.0);
}

std::vector<GuildHeaderFields> HeadersOf(const Guild::GuildListView& list)
{
    std::vector<GuildHeaderFields> headers;
    for (const Guild::GuildListHeader& header : list.headers)
        headers.push_back({.text = header.text,
                           .left = header.left,
                           .top = header.top,
                           .font = std::string(FontNameOf(list.headerFont)),
                           .color = HexOf(list.headerColors.text),
                           .background = HexOf(list.headerColors.background)});
    return headers;
}

void FillTheNotice(GuildFields& fields, const Guild::GuildWindowView& view)
{
    const Ui::OldListFrame& frame = view.noticeFrame.frame;
    fields.noticeBar = {BarFieldsOf(frame)};
    fields.noticeHeaders = HeadersOf(view.noticeFrame);
    fields.notice.clear();
    for (const Guild::GuildNoticeRowView& row : view.notice)
    {
        GuildRowFields& line = fields.notice.emplace_back();
        line.left = frame.left;
        line.top = row.top;
        line.bandWidth = BandWidthOf(frame);
        line.kind = row.kind;
        line.mode = row.kind.empty() ? "alpha" : "alpha-notest";
        line.text = row.text;
    }
    fields.noticeFrameMode = view.notice.empty() ? "alpha-notest" : "opaque";
    fields.leaveButton = {ButtonFieldsOf(view.leave, FontNameOf(Render::Text::FontKind::Normal))};
}

void FillTheMembers(GuildFields& fields, const Guild::GuildWindowView& view)
{
    const Ui::OldListFrame& frame = view.membersFrame.frame;
    fields.membersShown = view.membersShown;
    fields.members.clear();
    fields.membersBar.clear();
    fields.membersHeaders.clear();
    if (view.membersShown)
    {
        fields.membersBar = {BarFieldsOf(frame)};
        fields.membersHeaders = HeadersOf(view.membersFrame);
        for (const Guild::GuildMemberRowView& row : view.members)
        {
            const GuildTextFields rank = TextFieldsOf(row.rankText);
            GuildRowFields& line = fields.members.emplace_back();
            line.left = frame.left;
            line.top = row.top;
            line.bandWidth = BandWidthOf(frame);
            line.kind = row.kind;
            line.mode = row.kind.empty() && row.rank.empty() ? "alpha" : "alpha-notest";
            line.text = row.name;
            line.rank = row.rank;
            line.rankText = rank.text;
            line.rankColumns = rank.columns;
            line.server = row.server;
            line.serverLeft = frame.left + frame.width - MemberServerRight;
        }
    }
    fields.masterButtonsShown = view.masterButtonsShown;
    const std::string_view font = FontNameOf(view.membersShown ? Render::Text::FontKind::Normal : view.textFont);
    fields.assignButton = {ButtonFieldsOf(view.masterButtons[Guild::GuildAssignButton], font)};
    fields.dismissButton = {ButtonFieldsOf(view.masterButtons[Guild::GuildDismissButton], font)};
    fields.kickButton = {ButtonFieldsOf(view.masterButtons[Guild::GuildKickButton], font)};
}

void FillTheUnions(GuildFields& fields, const Guild::GuildWindowView& view)
{
    const Ui::OldListFrame& frame = view.unionsFrame.frame;
    fields.noUnion = view.noUnion;
    fields.noUnionLines.clear();
    fields.unionsBar.clear();
    fields.unionsHeaders.clear();
    fields.unions.clear();
    if (view.noUnion)
    {
        int top = NoUnionFirstTop;
        for (std::size_t line = 0; line < view.noUnionLines.size(); ++line)
        {
            top += NoUnionSteps[line];
            fields.noUnionLines.push_back(
                {.top = top, .text = view.noUnionLines[line].text, .kind = view.noUnionLines[line].kind});
        }
    }
    else
    {
        fields.unionsBar = {BarFieldsOf(frame)};
        fields.unionsHeaders = HeadersOf(view.unionsFrame);
        for (const Guild::GuildUnionRowView& row : view.unions)
        {
            GuildRowFields& line = fields.unions.emplace_back();
            line.left = frame.left;
            line.top = row.top;
            line.bandWidth = BandWidthOf(frame);
            line.kind = row.kind;
            line.mode = row.kind.empty() ? "alpha" : "alpha-notest";
            line.text = row.name;
            line.mark = Gui::GameSource(row.markSource);
            line.number = row.number;
            line.numberLeft = row.numberLeft;
        }
    }
    fields.unionButtonsShown = view.unionButtonsShown;
    fields.unionKickShown = view.unionKickShown;
    const std::string_view font = FontNameOf(Render::Text::FontKind::Normal);
    fields.unionLeaveButton = {ButtonFieldsOf(view.unionLeave, font)};
    fields.unionKickButton = {ButtonFieldsOf(view.unionKick, font)};
}

void FillTheWindow(GuildFields& fields, const Guild::GuildWindowView& view)
{
    fields.windowX = view.x;
    fields.windowY = view.y;
    fields.windowTitle = view.title;
    fields.inGuild = view.inGuild;
    fields.guildLine = view.guildLine;
    for (std::size_t index = 0; index < fields.noGuildLines.size(); ++index)
        fields.noGuildLines[index] = view.noGuildLines[index];
    fields.closeHelpShown = view.closeHelpShown;
    fields.closeHelpText = view.closeHelp;
    fields.tab = view.tab;
    for (std::size_t index = 0; index < fields.tabLabels.size(); ++index)
        fields.tabLabels[index] = TextFieldsOf(view.tabs[index].label);
    fields.textFont = std::string(FontNameOf(view.textFont));
    fields.textColor = HexOf(view.textColors.text);
    fields.textBackground = HexOf(view.textColors.background);
    fields.markSource = Gui::GameSource(view.markSource);
    for (std::size_t index = 0; index < fields.info.size(); ++index)
        fields.info[index] = TextFieldsOf(view.info[index]);
    fields.noticeTitle = TextFieldsOf(view.noticeTitle);
    FillTheNotice(fields, view);
    FillTheMembers(fields, view);
    FillTheUnions(fields, view);
}

// The editor's squares in rows of 8, each frame `step` units from the one before.
std::vector<GuildSwatchFields> SwatchesOf(const auto& sources, int step)
{
    constexpr std::size_t PerRow = 8;
    std::vector<GuildSwatchFields> swatches;
    swatches.reserve(sources.size());
    for (std::size_t index = 0; index < sources.size(); ++index)
        swatches.push_back({.mark = Gui::GameSource(sources[index]),
                            .left = static_cast<int>(index % PerRow) * step,
                            .top = static_cast<int>(index / PerRow) * step});
    return swatches;
}

void FillTheCreateField(GuildFields& fields, const Guild::SecondGuildView& view)
{
    const Ui::EditView& edit = view.nameField;
    fields.createFieldShown = view.nameFieldShown;
    fields.createFieldText = edit.text;
    fields.createFieldMasked = edit.masked;
    fields.createFieldMultiline = edit.multiline;
    fields.createFieldFirstColumn = edit.firstColumn;
    fields.createFieldCaretRow = edit.caretRow;
    fields.createFieldCaretColumn = edit.caretColumn;
    fields.createFieldSelectionStart = edit.selectionStart;
    fields.createFieldSelectionEnd = edit.selectionEnd;
    fields.createFieldBlackUnder = edit.blackUnder;
    fields.createFieldRowHeight = edit.rowHeight;
    fields.createFieldVisibleLines = edit.visibleLines;
    fields.createFieldLineCount = edit.lineCount;
}

void FillTheCreate(GuildFields& fields, const Guild::SecondGuildView& view)
{
    fields.createX = view.x;
    fields.createY = view.y;
    fields.createPage = view.page;
    fields.createTitle = view.title;
    fields.createHasGuild = view.hasGuild;
    fields.createQuestion = view.question;
    fields.createGuildLine = TextFieldsOf(view.guildLine);
    fields.createButton = {ButtonFieldsOf(view.create, FontNameOf(Render::Text::FontKind::Bold))};
    fields.createMarkButton = {ButtonFieldsOf(view.mark, FontNameOf(Render::Text::FontKind::Bold))};
    fields.createBackButton = {ButtonFieldsOf(view.back, FontNameOf(Render::Text::FontKind::Normal))};
    fields.createNextButton = {ButtonFieldsOf(view.next, FontNameOf(Render::Text::FontKind::Normal))};
    // The close quad follows the mark button, which leaves the batch in the opaque blend unless it is disabled.
    fields.createCloseMode = view.mark.kind == "deshabilitado" ? "alpha" : "opaque";
    fields.createCloseHelpShown = view.closeHelpShown;
    fields.createCloseHelpText = view.closeHelp;
    fields.createNameLabel = view.nameLabel;
    FillTheCreateField(fields, view);
    // The field's quad leaves the batch without the alpha test, which the editor's squares then draw in.
    fields.createEditorMode = view.page == 1 && view.nameFieldShown ? "alpha-notest" : "alpha";
    fields.createCells = SwatchesOf(view.cellSources, EditorGridStep);
    fields.createPalette = SwatchesOf(view.paletteSources, EditorPaletteStep);
    fields.createChosen = SwatchesOf(std::array{view.chosenSource}, 0);
    fields.createFirstRow = view.firstRow;
    fields.createSecondRow = view.secondRow;
    fields.createName = TextFieldsOf(view.name);
    fields.createTextColor = HexOf(view.textColors.text);
    fields.createTextBackground = HexOf(view.textColors.background);
    fields.createNewMark = Gui::GameSource(view.newMarkSource);
}

GuildFields FieldsOf(GuildLayer layer, const GuildViews& views)
{
    GuildFields fields;
    if (layer == GuildLayer::War && views.war != nullptr)
        FillTheWar(fields, *views.war);
    else if (layer == GuildLayer::Positions && views.positions != nullptr)
        FillThePositions(fields, *views.positions);
    else if (layer == GuildLayer::Window && views.window != nullptr)
        FillTheWindow(fields, *views.window);
    else if (layer == GuildLayer::Create && views.create != nullptr)
        FillTheCreate(fields, *views.create);
    return fields;
}
} // namespace

GuildModel::GuildModel() : m_lists(std::make_unique<Lists>())
{
    FieldBinder bind(m_model);
    for (const GuildLayer layer : Layers)
        EachField(layer, m_shown, m_shown, *m_lists, bind);
    for (const std::string_view zone : Zones)
        m_model.Zone(std::string(zone));
}

GuildModel::~GuildModel() = default;

Gui::GuiModel& GuildModel::Model()
{
    return m_model;
}

void GuildModel::Fill(GuildLayer layer, const GuildViews& views)
{
    FieldFiller fill(m_model);
    EachField(layer, m_shown, FieldsOf(layer, views), *m_lists, fill);
}

void GuildModel::Move(GuildLayer layer, const GuildViews& views)
{
    GuildFields moved = m_shown;
    if (layer == GuildLayer::Window && views.window != nullptr)
    {
        moved.windowX = views.window->x;
        moved.windowY = views.window->y;
        moved.inGuild = views.window->inGuild;
        moved.tab = views.window->tab;
    }
    else if (layer == GuildLayer::Create && views.create != nullptr)
    {
        moved.createX = views.create->x;
        moved.createY = views.create->y;
        moved.createPage = views.create->page;
    }
    else if (layer == GuildLayer::Positions && views.positions != nullptr)
    {
        moved.positionsX = views.positions->x;
        moved.positionsY = views.positions->y;
    }
    FieldFiller fill(m_model);
    EachField(layer, m_shown, moved, *m_lists, fill);
}

Core::Expected<std::unique_ptr<GuildWindows>, std::string> GuildWindows::Open(Gui::GuiHost& host, Core::Log& log)
{
    std::unique_ptr<GuildWindows> windows(new GuildWindows());
    windows->m_log = &log;
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), GuildDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

GuildWindows::GuildWindows() = default;

GuildWindows::~GuildWindows() = default;

namespace
{
// The zone's box from the corner, or `fallback`: a zone a skin lacks or hides keeps the original's place.
Kernel::LayoutBox ZoneFrom(const DocumentLayers& layers, GuildLayer layer, std::string_view zone, int index,
                           std::int32_t x, std::int32_t y, const Kernel::LayoutBox& fallback)
{
    if (const std::optional<Gui::GuiBox> box = layers.ZoneBox(IndexOf(layer), zone, index))
        return LayoutBoxOf(*box, x, y);
    return fallback;
}

// A skin moves the mark editor's grid and palette but does not resize their cells (8 × 8 of 15, 2 × 8 of 20): another
// size is warned about once and ignored.
void KeepTheCellsSize(Core::Log* log, bool& warned, std::string_view zone, Kernel::LayoutBox& placed,
                      const Kernel::LayoutBox& original)
{
    if (placed.width == original.width && placed.height == original.height)
        return;
    if (!warned && log != nullptr)
        log->Warning("guild: the zone \"{}\" is {} x {}, but its cells keep the original's size, {} x {}", zone,
                     placed.width, placed.height, original.width, original.height);
    warned = true;
    placed.width = original.width;
    placed.height = original.height;
}
} // namespace

std::optional<Guild::GuildPlace> GuildWindows::Place(GuildLayer layer, const GuildViews& views,
                                                     const Render::CanvasTransform& canvas)
{
    if (layer == GuildLayer::Positions)
        return PlaceThePositions(views, canvas);
    if (layer == GuildLayer::Window)
        return PlaceTheWindow(views, canvas);
    if (layer == GuildLayer::Create)
        return PlaceTheCreate(views, canvas);
    return std::nullopt;
}

std::optional<Guild::GuildPlace> GuildWindows::PlaceThePositions(const GuildViews& views,
                                                                 const Render::CanvasTransform& canvas)
{
    constexpr GuildLayer layer = GuildLayer::Positions;
    m_model.Move(layer, views);
    m_layers->Show(IndexOf(layer), canvas);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(IndexOf(layer), PositionsZone);
    if (!window.has_value())
        return std::nullopt;
    Guild::GuildPlace place;
    const Kernel::LayoutBox corner = LayoutBoxOf(*window, 0, 0);
    place.x = corner.left;
    place.y = corner.top;
    // The art stands at the corner the model gives: if the document's is not the game's, show it again from there, so
    // that the places read below are from the corner they are given from.
    if (views.positions != nullptr && (views.positions->x != place.x || views.positions->y != place.y))
    {
        Guild::GuildPositionsView moved = *views.positions;
        moved.x = place.x;
        moved.y = place.y;
        m_model.Move(layer, GuildViews{.positions = &moved});
        m_layers->Show(IndexOf(layer), canvas);
    }
    Guild::GuildPositionsLayout& layout = place.positions;
    layout.width = corner.width;
    layout.height = corner.height;
    layout.assistant = ZoneFrom(*m_layers, layer, AssistantZone, -1, place.x, place.y, layout.assistant);
    layout.battleMaster = ZoneFrom(*m_layers, layer, BattleMasterZone, -1, place.x, place.y, layout.battleMaster);
    layout.ok = ZoneFrom(*m_layers, layer, OkZone, -1, place.x, place.y, layout.ok);
    layout.cancel = ZoneFrom(*m_layers, layer, CancelZone, -1, place.x, place.y, layout.cancel);
    return place;
}

std::optional<Guild::GuildPlace> GuildWindows::PlaceTheCreate(const GuildViews& views,
                                                              const Render::CanvasTransform& canvas)
{
    constexpr GuildLayer layer = GuildLayer::Create;
    m_model.Move(layer, views);
    m_layers->Show(IndexOf(layer), canvas);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(IndexOf(layer), GuildMasterZone);
    if (!window.has_value())
        return std::nullopt;
    Guild::GuildPlace place;
    const Kernel::LayoutBox corner = LayoutBoxOf(*window, 0, 0);
    place.x = corner.left;
    place.y = corner.top;
    if (views.create != nullptr && (views.create->x != place.x || views.create->y != place.y))
    {
        Guild::SecondGuildView moved = *views.create;
        moved.x = place.x;
        moved.y = place.y;
        m_model.Move(layer, GuildViews{.create = &moved});
        m_layers->Show(IndexOf(layer), canvas);
    }
    Guild::SecondGuildLayout& layout = place.create;
    layout.width = corner.width;
    layout.height = corner.height;
    layout.close = ZoneFrom(*m_layers, layer, CloseZone, -1, place.x, place.y, layout.close);
    const Kernel::LayoutBox originalGrid = layout.grid;
    const Kernel::LayoutBox originalPalette = layout.palette;
    layout.grid = ZoneFrom(*m_layers, layer, GridZone, -1, place.x, place.y, layout.grid);
    layout.palette = ZoneFrom(*m_layers, layer, PaletteZone, -1, place.x, place.y, layout.palette);
    KeepTheCellsSize(m_log, m_gridWarned, GridZone, layout.grid, originalGrid);
    KeepTheCellsSize(m_log, m_paletteWarned, PaletteZone, layout.palette, originalPalette);
    layout.create = ZoneFrom(*m_layers, layer, CreateZone, -1, place.x, place.y, layout.create);
    layout.mark = ZoneFrom(*m_layers, layer, MarkZone, -1, place.x, place.y, layout.mark);
    layout.next = ZoneFrom(*m_layers, layer, NextZone, -1, place.x, place.y, layout.next);
    layout.back = ZoneFrom(*m_layers, layer, BackZone, -1, place.x, place.y, layout.back);
    layout.nameField = ZoneFrom(*m_layers, layer, NameFieldZone, -1, place.x, place.y, layout.nameField);
    return place;
}

std::optional<Guild::GuildPlace> GuildWindows::PlaceTheWindow(const GuildViews& views,
                                                              const Render::CanvasTransform& canvas)
{
    constexpr GuildLayer layer = GuildLayer::Window;
    m_model.Move(layer, views);
    m_layers->Show(IndexOf(layer), canvas);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(IndexOf(layer), GuildZone);
    if (!window.has_value())
        return std::nullopt;
    Guild::GuildPlace place;
    const Kernel::LayoutBox corner = LayoutBoxOf(*window, 0, 0);
    place.x = corner.left;
    place.y = corner.top;
    if (views.window != nullptr && (views.window->x != place.x || views.window->y != place.y))
    {
        Guild::GuildWindowView moved = *views.window;
        moved.x = place.x;
        moved.y = place.y;
        m_model.Move(layer, GuildViews{.window = &moved});
        m_layers->Show(IndexOf(layer), canvas);
    }
    Guild::GuildLayout& layout = place.window;
    layout.width = corner.width;
    layout.height = corner.height;
    layout.close = ZoneFrom(*m_layers, layer, CloseZone, -1, place.x, place.y, layout.close);
    for (std::size_t tab = 0; tab < layout.tabs.size(); ++tab)
        layout.tabs[tab] =
            ZoneFrom(*m_layers, layer, TabZone, static_cast<int>(tab), place.x, place.y, layout.tabs[tab]);
    layout.memberList = ZoneFrom(*m_layers, layer, MembersZone, -1, place.x, place.y, layout.memberList);
    layout.noticeList = ZoneFrom(*m_layers, layer, NoticeZone, -1, place.x, place.y, layout.noticeList);
    layout.unionList = ZoneFrom(*m_layers, layer, UnionsZone, -1, place.x, place.y, layout.unionList);
    for (std::size_t button = 0; button < layout.memberButtons.size(); ++button)
        layout.memberButtons[button] = ZoneFrom(*m_layers, layer, MemberButtonZone, static_cast<int>(button), place.x,
                                                place.y, layout.memberButtons[button]);
    layout.tabButtons[0] = ZoneFrom(*m_layers, layer, LeaveZone, -1, place.x, place.y, layout.tabButtons[0]);
    layout.tabButtons[1] = ZoneFrom(*m_layers, layer, UnionLeaveZone, -1, place.x, place.y, layout.tabButtons[1]);
    layout.tabButtons[2] = ZoneFrom(*m_layers, layer, UnionKickZone, -1, place.x, place.y, layout.tabButtons[2]);
    return place;
}

void GuildWindows::Show(GuildLayer layer, const GuildViews& views, const Render::CanvasTransform& canvas)
{
    m_model.Fill(layer, views);
    m_layers->Show(IndexOf(layer), canvas);
}

void GuildWindows::Draw(GuildLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(IndexOf(layer), canvas, list);
}
} // namespace Client::GameGui

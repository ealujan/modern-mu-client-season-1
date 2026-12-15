#include "Guild/GuildWindowTabs.h"

#include "Core/Windows1252.h"
#include "Guild/GuildView.h"
#include "Guild/GuildViewFill.h"

#include "Core/Expected.h"
#include "Math/X87.h"
#include "Models/LogicalAccess.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/IGuildMarks.h"
#include "Guild/GuildState.h"
#include "Render/Frame/ITextDrawer.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/CharacterClass.h"
#include "Ui/GameUiState.h"
#include "Ui/KitColors.h"
#include "Kernel/GuildDirectory.h"
#include "Tables/TextIndex.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Guild
{
namespace
{
constexpr std::int32_t NoticeTab = 0;
constexpr std::int32_t MembersTab = 1;
constexpr std::int32_t UnionTab = 2;
constexpr std::uint8_t MasterStatus = 0x80;
constexpr std::uint8_t AssistantStatus = 0x40;
constexpr std::uint8_t BattleMasterStatus = 0x20;

// 0x64fdf0: the frames (0x471520), the 48 mark (0x621b60(0x22, …)) and the rows every 0xd in boxes of 140 · rx
// (0x6b8ca8) and 136 · rx (0x6baa88).
constexpr float MarkBoxSide = 53.0f;
constexpr float MarkSide = 48.0f;
constexpr float InfoBoxWidth = 140.0f;
constexpr float InfoBoxHeight = 62.0f;
constexpr float NoticeBoxHeight = 95.0f;
constexpr double InfoTextBox = 140.0;
constexpr double NoticeTitleBox = 136.0;
constexpr std::int32_t InfoStep = 0xd;
constexpr std::size_t GuildText = 1332;
constexpr std::size_t ScoreText = 1256;
constexpr std::size_t MasterMembersText = 1362;
constexpr std::size_t MembersText = 1310;
constexpr std::size_t NoticeNameText = 1321;
constexpr std::size_t NoNoticeNameText = 1361;
constexpr std::size_t NoticeTitleText = 1323;
constexpr std::size_t MasterLeaveText = Tables::Texts::RemoveText;
constexpr std::size_t LeaveText = Tables::Texts::WithdrawText;
// 0x650047..0x650098: class 4 (+0xb & 7) adds the leadership (+0x20) / 10 to the level (+0xe) / 10, up to 0x50.
constexpr Kernel::CharacterClass LeadingClass = Kernel::CharacterClass::DarkLord;
constexpr std::int32_t LevelsPerMember = 10;
constexpr std::int32_t MostMembers = 0x50;
// 0x6502a1: the notice list, 0x88 × 0x50.
// 0x64f3e0..0x64f5c9: the texts of the master's buttons and of +0x6d4 (0x45b170).
constexpr std::array<std::size_t, GuildMemberButtonCount> MemberButtonTexts{1307, 1308, 1309};
constexpr std::size_t UnionKickButtonText = 1422;
// 0x651400: without a union, texts 1257 to 1267 at x + 0x19, with what each one adds to y before it is drawn; from
// 1262, in white on 0xff0000cc.
constexpr std::size_t FirstNoUnionText = 1257;
constexpr std::array<std::int32_t, 11> NoUnionSteps{8, 0xf, 0xf, 0xf, 0xf, 0x19, 0xf, 0xf, 0x14, 0xf, 0xf};
constexpr std::size_t FirstColoredText = 5;
constexpr Render::PackedColor NoUnionColor = Ui::KitColors::White;
constexpr Render::PackedColor NoUnionBackground{0xff0000ccu};
constexpr std::size_t UnionMasterButtonText = 1324;
constexpr std::size_t UnionButtonText = 1325;
// 0x46be20, 0x46cb20 and 0x46daa0: the box of palette 7 with alpha 0.4 and the headers at y − h − 0xc.
constexpr std::int32_t ListBoxPalette = 7;
constexpr float ListBoxAlpha = 0.4f;
constexpr std::int32_t HeaderAbove = 0xc;
constexpr std::array<std::size_t, 3> MemberHeaders{1389, 1307, 1022};
constexpr std::array<std::int32_t, 3> MemberHeaderLefts{0xe, 0x41, 0x6a};
constexpr std::array<std::size_t, 2> UnionHeaders{182, 1330};
constexpr std::array<std::int32_t, 2> UnionHeaderLefts{0xf, 0x71};
// 0x46c2c0, 0x46d050 and 0x46dfa0: the chosen one's band (glColor4f(1, 1, 1, 0.5)), 13 high from the row's y − 3, and
// the text colors.
constexpr std::int32_t RowAbove = 3;
constexpr float RowHeight = 13.0f;
constexpr float ChosenAlpha = 0.5f;
constexpr Render::PackedColor ChosenTextColor = Ui::KitColors::Black;
constexpr Render::PackedColor RowTextColor = Ui::KitColors::Pearl;
// 0x46d07e..0x46d131: the rank's color (glColor4ub, alpha 0x7f) and its text (1300 to 1302) centered in 0x46 from
// x + 8 + 0x2d; the server + 1 in 0xff00c4ff at x + width − 0x1e.
struct StatusLook
{
    std::uint8_t status = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    std::size_t text = 0;
};
constexpr std::array<StatusLook, 3> StatusLooks{
    {{MasterStatus, 0x64, 0x32, 1300}, {AssistantStatus, 0x96, 0x50, 1301}, {BattleMasterStatus, 0xc8, 0x64, 1302}}};
constexpr float StatusAlpha = 127.0f / 255.0f;
constexpr std::int32_t MemberNameLeft = 8;
constexpr std::int32_t StatusLeft = 0x2d;
constexpr std::int32_t StatusBox = 0x46;
constexpr std::int32_t ServerRight = 0x1e;
constexpr std::uint8_t NoServer = 0xff;
constexpr Render::PackedColor ServerColor{0xff00c4ffu};
// 0x46c386 and 0x46e06c: the notice text and the union mark at x + 4; the 8 × 8 mark with table entry 1999
// (0x78a5986), the name 0xc further right and the number with mode 4 (right of x + 4 + 0x8a).
constexpr std::int32_t RowLeft = 4;
constexpr float UnionMarkSide = 8.0f;
constexpr std::int32_t UnionNameLeft = 0xc;
constexpr std::int32_t UnionNumberRight = 0x8a;

constexpr Render::Color White{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = 1.0f};

using Math::F32;
using Math::Truncate;

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// The first time, the text of 0x45b170 (MuRet copies it on the first draw, like window 2).
Core::Expected<void, std::string> LabelTheButton(Ui::GameHudContext& context, Ui::OldButton& button, std::size_t text)
{
    if (button.label)
        return {};
    auto label = TextOf(context, text, "0x64f3e0");
    if (!label.HasValue())
        return Core::Unexpected(std::move(label).Error());
    button.label = std::string(label.Value());
    return {};
}

// The button's vtable + 0x30: the new text.
Core::Expected<void, std::string> RelabelTheButton(Ui::GameHudContext& context, Ui::OldButton& button, std::size_t text,
                                                   std::string_view where)
{
    auto label = TextOf(context, text, where);
    if (!label.HasValue())
        return Core::Unexpected(std::move(label).Error());
    button.label = std::string(label.Value());
    return {};
}

// The start of 0x46be20, 0x46cb20 and 0x46daa0 (the vtable + 0x7c): the bar (0x461890, the one write it does) and the
// headers at y - h - 0xc, with whatever font and colors are set.
Core::Expected<void, std::string> FillTheListHead(Ui::GameHudContext& context, Ui::OldList& list, std::size_t size,
                                                  std::span<const std::size_t> headers,
                                                  std::span<const std::int32_t> lefts, GuildListView& view)
{
    const Ui::OldWindowBase& base = list.base;
    view.frame = Ui::FrameOfTheList(list, size, OldViewOf(context));
    view.headerFont = context.hud.dcFont;
    view.headerColors = context.hud.textColors;
    for (std::size_t header = 0; header < headers.size(); ++header)
    {
        auto text = TextOf(context, headers[header], "0x46cb20");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        view.headers.push_back(GuildListHeader{.text = Core::DecodeWindows1252(text.Value()),
                                               .left = base.x + lefts[header],
                                               .top = base.y - base.height - HeaderAbove});
    }
    return {};
}

// The start of 0x46c2c0, 0x46d050 and 0x46dfa0 after the rank's color: the chosen one (+0x68 equal to scroll + row +
// 1) with the text in black; the others in 0xffc8dce6. The text background at 0.
std::string FillTheRowBand(Ui::GameHudContext& context, const Ui::OldList& list, std::int32_t row)
{
    const bool chosen = list.selection == list.scroll + row + 1;
    context.hud.textColors.text = chosen ? ChosenTextColor : RowTextColor;
    context.hud.textColors.background = Render::PackedColor{};
    return chosen ? "elegida" : std::string();
}

// 0x46c2c0, the notice row.
GuildNoticeRowView FillTheNoticeRow(Ui::GameHudContext& context, const GuildWindowState& window, std::int32_t row,
                                    std::size_t at)
{
    const Ui::OldList& list = window.noticeList;
    GuildNoticeRowView shown;
    shown.top = Ui::ListRowY(list, window.notice.size(), row);
    shown.kind = FillTheRowBand(context, list, row);
    shown.text = Core::DecodeWindows1252(window.notice[at].text);
    return shown;
}

// 0x46d050, the members row.
Core::Expected<GuildMemberRowView, std::string>
FillTheMemberRow(Ui::GameHudContext& context, const GuildWindowState& window, std::int32_t row, std::size_t at)
{
    const Ui::OldList& list = window.memberList;
    const Kernel::GuildMemberSlot& member = window.members[at].slot;
    GuildMemberRowView shown;
    shown.top = Ui::ListRowY(list, window.members.size(), row);
    std::optional<StatusLook> look;
    for (const StatusLook& candidate : StatusLooks)
    {
        if (candidate.status == member.status)
            look = candidate;
    }
    if (look)
        shown.rank = look->status == MasterStatus      ? "maestro"
                     : look->status == AssistantStatus ? "asistente"
                                                       : "maestro-de-batalla";
    shown.kind = FillTheRowBand(context, list, row);
    shown.name = Core::DecodeWindows1252(Kernel::GuildTextOf(member.name));
    if (look)
    {
        // 0x46d300: 0x465950(x, y, text, 0x46, 0, 2, 0, 0x280), centered in a 0x46 box without scaling.
        auto text = TextOf(context, look->text, "0x46d2ca");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        shown.rankText = CenteredRun(context, text.Value(), StatusBox);
    }
    if (member.server != NoServer)
    {
        context.hud.textColors.background = Render::PackedColor{};
        context.hud.textColors.text = ServerColor;
        shown.server = Crt::Sprintf("%d", static_cast<std::int32_t>(member.server) + 1);
    }
    return shown;
}

// 0x46dfa0, the union row: the element's mark goes through table entry 1999 (0x78a5986), which then takes the hero's
// guild's, or zeros without a guild (Q-C1294).
Core::Expected<GuildUnionRowView, std::string> FillTheUnionRow(Ui::GameHudContext& context, GuildState& guild,
                                                               std::int32_t row, std::size_t at)
{
    const GuildWindowState& window = guild.window;
    const Ui::OldList& list = window.unionList;
    const GuildUnionRow& element = window.unions[at];
    GuildUnionRowView shown;
    shown.top = Ui::ListRowY(list, window.unions.size(), row);
    shown.kind = FillTheRowBand(context, list, row);
    const std::int32_t left = list.base.x + RowLeft;
    if (context.guildMarks == nullptr)
        return Core::Unexpected(std::string("0x46e09f: la marca de la alianza (0x5f16a0) sin la tabla de las marcas"));
    auto& creating = guild.table[static_cast<std::size_t>(Kernel::CreatingGuildIndex)].mark;
    creating = element.mark;
    // 0x46e09f: 0x5f16a0(1999, 1) and the quad right away. MuRet draws the batch later, so each row uploads its own to
    // its slot (P-C289): with the one of (1999, 1), they would all see the last one's.
    auto slot = context.guildMarks->UploadToTheUnionRow(guild, Kernel::CreatingGuildIndex, true, row);
    if (!slot.HasValue())
        return Core::Unexpected(std::move(slot).Error());
    shown.markSource = slot.Value();
    const auto index = static_cast<std::int16_t>(context.world.Hero().word1f2);
    if (index < 0)
        creating = {};
    else if (static_cast<std::size_t>(index) >= Kernel::GuildTableSize)
        return Core::Unexpected(std::format("0x46e101: el gremio {} del héroe cae fuera de la tabla", index));
    else
        creating = guild.table[static_cast<std::size_t>(index)].mark;
    shown.name = Core::DecodeWindows1252(Kernel::GuildTextOf(element.name));
    // 0x46e1bd: 0x465950 in mode 4 (0x467146): x = _ftol(x − cx / rx), and the text from there.
    const std::string number = Crt::Sprintf("%d", static_cast<std::int32_t>(element.byte0));
    const auto measured = static_cast<double>(context.text.Measure(context.hud.dcFont, number).width);
    shown.numberLeft = Truncate(static_cast<double>(left + UnionNumberRight) -
                                measured / Ui::OldDraw::RatioX(context.sprites.Screen()));
    shown.number = number;
    return shown;
}

// 0x47a810 (or 0x480520 and 0x481bf0) with the instance's head and row, without a tail (0x4724e0, 0x472110 and
// 0x472580: a ret). The head's bar, then the normal font and the rows up to the ones it shows or to the end. A row's
// first error stops.
template <typename Row>
Core::Expected<void, std::string> FillTheList(Ui::GameHudContext& context, Ui::OldList& list, std::size_t size,
                                              std::span<const std::size_t> headers, std::span<const std::int32_t> lefts,
                                              GuildListView& view, Row fillRow)
{
    if (auto head = FillTheListHead(context, list, size, headers, lefts, view); !head.HasValue())
        return head;
    std::size_t at = Ui::FirstShownInTheList(list);
    context.hud.dcFont = Render::Text::FontKind::Normal;
    for (std::int32_t row = 0; row < list.rows && at < size; ++row, ++at)
    {
        if (auto filled = fillRow(row, at); !filled.HasValue())
            return filled;
    }
    return {};
}

// 0x650047..0x6500dd: the master's member limit, with the own record open.
std::int32_t MostMembersOf(Ui::GameHudContext& context)
{
    const Models::LogicalAccess own(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    const Kernel::OwnCharacterRecord& record = context.world.OwnCharacter();
    const std::int32_t levels = static_cast<std::int32_t>(record.level) / LevelsPerMember;
    if (Kernel::BaseClassOf(record.characterClass) != LeadingClass)
        return levels;
    const std::int32_t most = static_cast<std::int32_t>(record.leadership) / LevelsPerMember + levels;
    return most > MostMembers ? MostMembers : most;
}

Core::Expected<std::string, std::string> MembersLineOf(Ui::GameHudContext& context, const GuildState& guild)
{
    if (context.world.Hero().guildStatus == MasterStatus)
    {
        auto format = TextOf(context, MasterMembersText, "0x6500e8");
        if (!format.HasValue())
            return Core::Unexpected(std::move(format).Error());
        const std::int32_t most = MostMembersOf(context);
        return Crt::Sprintf(format.Value(), guild.memberCount, most);
    }
    auto format = TextOf(context, MembersText, "0x650331");
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    return Crt::Sprintf(format.Value(), guild.memberCount);
}

Core::Expected<std::string_view, std::string> NoticeWriterOf(Ui::GameHudContext& context,
                                                             const GuildWindowState& window)
{
    const std::string_view writer = Kernel::GuildTextOf(window.name88);
    if (!writer.empty())
        return writer;
    return TextOf(context, NoNoticeNameText, "0x65021c");
}

// 0x650298..0x6502c2: the size (the vtable + 8), the place (0x45a9d0) and the draw of the notice list.
Core::Expected<void, std::string> FillTheNoticeList(Ui::GameHudContext& context, GuildWindowState& window,
                                                    std::int32_t x, std::int32_t y, GuildWindowView& view)
{
    Ui::OldList& list = window.noticeList;
    const Kernel::LayoutBox& place = window.layout.noticeList;
    list.base.width = place.width;
    list.base.height = place.height;
    list.base.x = x + place.left;
    list.base.y = y + place.top;
    return FillTheList(context, list, window.notice.size(), {}, {}, view.noticeFrame,
                       [&](std::int32_t row, std::size_t at) -> Core::Expected<void, std::string>
                       {
                           view.notice.push_back(FillTheNoticeRow(context, window, row, at));
                           return {};
                       });
}

// 0x64fdf0.
Core::Expected<void, std::string> FillTheNoticeTab(Ui::GameHudContext& context, GuildState& guild,
                                                   GuildWindowView& view)
{
    GuildWindowState& window = guild.window;
    const std::int32_t x = window.base.x;
    const std::int32_t y = window.base.y;
    const Kernel::ActorState& hero = context.world.Hero();
    // 0x64fe4a: the own mark.
    if (context.guildMarks == nullptr)
        return Core::Unexpected(std::string("0x64fe4a: la marca del gremio (0x5f16a0) sin la tabla de las marcas"));
    auto slot = context.guildMarks->Upload(guild, static_cast<std::int16_t>(context.world.Hero().word1f2), true);
    if (!slot.HasValue())
        return Core::Unexpected(std::move(slot).Error());
    view.markSource = slot.Value();
    const std::int32_t box = BoxOfWidth(context, InfoTextBox);
    auto guildText = TextOf(context, GuildText, "0x64fec8");
    if (!guildText.HasValue())
        return Core::Unexpected(std::move(guildText).Error());
    view.info[0] = ColumnRun(context, Crt::Sprintf("%s :", guildText.Value()), box);
    auto score = TextOf(context, ScoreText, "0x64ff0c");
    if (!score.HasValue())
        return Core::Unexpected(std::move(score).Error());
    view.info[1] = ColumnRun(context, Crt::Sprintf(score.Value(), guild.score), box);
    auto members = MembersLineOf(context, guild);
    if (!members.HasValue())
        return Core::Unexpected(std::move(members).Error());
    view.info[2] = ColumnRun(context, members.Value(), box);
    auto noticeName = TextOf(context, NoticeNameText, "0x650222");
    if (!noticeName.HasValue())
        return Core::Unexpected(std::move(noticeName).Error());
    auto writer = NoticeWriterOf(context, window);
    if (!writer.HasValue())
        return Core::Unexpected(std::move(writer).Error());
    view.info[3] = ColumnRun(context, Crt::Sprintf("%s : %s", noticeName.Value(), writer.Value()), box);
    auto title = TextOf(context, NoticeTitleText, "0x650277");
    if (!title.HasValue())
        return Core::Unexpected(std::move(title).Error());
    view.noticeTitle = ColumnRun(context, title.Value(), BoxOfWidth(context, NoticeTitleBox));
    if (auto drawn = FillTheNoticeList(context, window, x, y, view); !drawn.HasValue())
        return drawn;
    Ui::OldButton& leave = window.tabButtons[GuildLeaveButton];
    if (auto labeled = RelabelTheButton(context, leave, hero.guildStatus == MasterStatus ? MasterLeaveText : LeaveText,
                                        "0x6502f8");
        !labeled.HasValue())
        return labeled;
    view.leave = ViewOfTheGuildButton(context, leave);
    return {};
}

// 0x6507d0.
Core::Expected<void, std::string> FillTheMembersTab(Ui::GameHudContext& context, GuildState& guild,
                                                    GuildWindowView& view)
{
    GuildWindowState& window = guild.window;
    view.membersShown = guild.memberCount > 0;
    if (view.membersShown)
    {
        if (auto filled = FillTheList(context, window.memberList, window.members.size(), MemberHeaders,
                                      MemberHeaderLefts, view.membersFrame,
                                      [&](std::int32_t row, std::size_t at) -> Core::Expected<void, std::string>
                                      {
                                          auto shown = FillTheMemberRow(context, window, row, at);
                                          if (!shown.HasValue())
                                              return Core::Unexpected(std::move(shown).Error());
                                          view.members.push_back(std::move(shown).Value());
                                          return {};
                                      });
            !filled.HasValue())
            return filled;
    }
    if (context.world.Hero().guildStatus != MasterStatus)
        return {};
    view.masterButtonsShown = true;
    for (std::size_t button = 0; button < window.memberButtons.size(); ++button)
    {
        if (auto labeled = LabelTheButton(context, window.memberButtons[button], MemberButtonTexts[button]);
            !labeled.HasValue())
            return labeled;
        view.masterButtons[button] = ViewOfTheGuildButton(context, window.memberButtons[button]);
    }
    return {};
}

Core::Expected<void, std::string> FillTheNoUnion(Ui::GameHudContext& context, GuildWindowView& view)
{
    view.noUnion = true;
    for (std::size_t line = 0; line < NoUnionSteps.size(); ++line)
    {
        if (line == FirstColoredText)
        {
            context.hud.textColors.text = NoUnionColor;
            context.hud.textColors.background = NoUnionBackground;
        }
        auto text = TextOf(context, FirstNoUnionText + line, "0x651443");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        Ui::WindowDrawing::KeepTheMeasure(context, text.Value(), 0);
        view.noUnionLines[line] =
            GuildNoUnionLine{.text = Core::DecodeWindows1252(text.Value()), .highlighted = line >= FirstColoredText};
    }
    // 0x651540: the text in white again (the background stays at 0xff0000cc).
    context.hud.textColors.text = NoUnionColor;
    return {};
}

Core::Expected<void, std::string> FillTheUnionButtons(Ui::GameHudContext& context, GuildWindowState& window,
                                                      bool unionMaster, GuildWindowView& view)
{
    Ui::OldButton& leave = window.tabButtons[GuildUnionLeaveButton];
    Ui::OldButton& kick = window.tabButtons[GuildUnionKickButton];
    view.unionButtonsShown = true;
    if (unionMaster)
    {
        if (auto labeled = RelabelTheButton(context, leave, UnionMasterButtonText, "0x6515ed"); !labeled.HasValue())
            return labeled;
        kick.base.state = Ui::ShownWindow;
        if (auto labeled = LabelTheButton(context, kick, UnionKickButtonText); !labeled.HasValue())
            return labeled;
        view.unionKickShown = true;
        view.unionKick = ViewOfTheGuildButton(context, kick);
        view.unionLeave = ViewOfTheGuildButton(context, leave);
        return {};
    }
    if (auto labeled = RelabelTheButton(context, leave, UnionButtonText, "0x651621"); !labeled.HasValue())
        return labeled;
    kick.base.state = Ui::DisabledWindow;
    view.unionLeave = ViewOfTheGuildButton(context, leave);
    return {};
}

// 0x651400.
Core::Expected<void, std::string> FillTheUnionTab(Ui::GameHudContext& context, GuildState& guild, GuildWindowView& view)
{
    GuildWindowState& window = guild.window;
    const Kernel::ActorState& hero = context.world.Hero();
    const auto index = static_cast<std::int16_t>(hero.word1f2);
    const auto name = Kernel::GuildNameAt(guild, index);
    const auto alliance = Kernel::UnionNameAt(guild, index);
    if (!name || !alliance)
        return Core::Unexpected(std::format("0x651428: el gremio {} del héroe cae fuera de la tabla", index));
    if (alliance->empty())
        return FillTheNoUnion(context, view);
    // 0x651559..0x651580: the size, the place (with the notice list's height, +0x224: Q-C1293) and the draw.
    Ui::OldList& list = window.unionList;
    const Kernel::LayoutBox& place = window.layout.unionList;
    list.base.width = place.width;
    list.base.height = place.height;
    list.base.x = window.base.x + place.left;
    list.base.y = window.base.y + place.top + window.noticeList.base.height;
    view.unionsBottom = list.base.y;
    if (auto filled = FillTheList(context, list, window.unions.size(), UnionHeaders, UnionHeaderLefts, view.unionsFrame,
                                  [&](std::int32_t row, std::size_t at) -> Core::Expected<void, std::string>
                                  {
                                      auto shown = FillTheUnionRow(context, guild, row, at);
                                      if (!shown.HasValue())
                                          return Core::Unexpected(std::move(shown).Error());
                                      view.unions.push_back(std::move(shown).Value());
                                      return {};
                                  });
        !filled.HasValue())
        return filled;
    if (hero.guildStatus != MasterStatus)
        return {};
    return FillTheUnionButtons(context, window, *name == *alliance, view);
}
} // namespace

Core::Expected<void, std::string> FillTheGuildTab(Ui::GameHudContext& context, GuildState& guild, GuildWindowView& view)
{
    view.textFont = context.hud.dcFont;
    view.textColors = context.hud.textColors;
    switch (view.tab)
    {
    case NoticeTab:
        return FillTheNoticeTab(context, guild, view);
    case MembersTab:
        return FillTheMembersTab(context, guild, view);
    case UnionTab:
        return FillTheUnionTab(context, guild, view);
    default:
        return {};
    }
}
} // namespace Client::Guild

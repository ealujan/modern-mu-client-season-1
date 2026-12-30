#pragma once

#include "Audio/SoundId.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Guild/GuildDrawing.h"
#include "Guild/GuildMarks.h"
#include "Guild/GuildState.h"
#include "Guild/GuildWindow.h"
#include "Guild/SecondGuildWindow.h"
#include "Kernel/ActorState.h"
#include "Kernel/BattleScores.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/MouseState.h"
#include "Protocol/Outgoing.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Ui/Widget.h"
#include "support/RecordedBytes.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/Fnv1a.h"
#include "support/GameHudContexts.h"
#include "support/InventoryScenes.h"
#include "support/RecordedBytes.h"
#include "support/RecordingSink.h"
#include "Data/Textures/TextureSet.h"
#include "Render/TextureSlot.h"
#include "Core/Expected.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <span>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

// The guild's scenes (interface step 6, social Task 5): a HUD frame's world with the states of the guild window, the
// guild master's window, the positions window and the war score (data/guild/), drawn by the HUD's functions at their
// points of the frame. The texts are drawn by the fake letters, so that a text is a textured quad named by its pixels.
namespace Client::Tests
{
// The part of a scene the builders use: the world and its guild.
struct GuildWorldOf
{
    Kernel::WorldState& world;
    Guild::GuildState& Guild() const
    {
        return world.States().guild;
    }
};

struct GuildScene
{
    static constexpr std::uint32_t Seed = 0x2468ace1u;

    explicit GuildScene(const Tables::GameData& tables) : data(tables) {}

    Kernel::WorldState world;
    Crt::CrtRandom random{Seed};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer text{cache, sprites, log};
    Guild::GuildMarkTextures marks{store};
    Ui::Point mouse{};
    bool leftDown = false;
    bool pendingClick = false;
    const Tables::GameData& data;

    Guild::GuildState& Guild()
    {
        return world.States().guild;
    }
};

inline Ui::GameHudContext GuildContextOf(GuildScene& scene)
{
    Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.text);
    context.texts = &*scene.data.text;
    context.mouse = scene.mouse;
    context.leftDown = scene.leftDown;
    context.guildMarks = &scene.marks;
    return context;
}

template <std::size_t Size> inline void PutGuildText(std::array<char, Size>& target, std::string_view text)
{
    target = {};
    for (std::size_t at = 0; at < text.size() && at + 1 < Size; ++at)
        target[at] = text[at];
}

constexpr std::int16_t HeroGuild = 3;
constexpr std::uint8_t MemberStatus = 0x00;
constexpr std::uint8_t MasterStatus = 0x80;

// The hero in guild 3 ("Talas", 17 points, a mark of its own), with `members` of them in the 52's list: the first the
// master, then an assistant and a battle master, one with accents; the notice's writer is "Ceibo".
template <class SceneT>
inline void JoinTheGuild(SceneT& scene, std::uint8_t status, std::string_view alliance, int members)
{
    Kernel::ActorState& hero = scene.world.Hero();
    hero.guildStatus = status;
    hero.word1f2 = static_cast<std::uint16_t>(HeroGuild);
    Guild::GuildState& guild = scene.Guild();
    Kernel::GuildTableEntry& entry = guild.table[static_cast<std::size_t>(HeroGuild)];
    PutGuildText(entry.guildName, "Talas");
    PutGuildText(entry.unionName, alliance);
    for (std::size_t nibble = 0; nibble < entry.mark.size(); ++nibble)
        entry.mark[nibble] = static_cast<std::uint8_t>((nibble * 5 + 3) % 16);
    guild.score = 17;
    guild.memberCount = 0;
    PutGuildText(guild.window.name88, "Ceibo");
    scene.world.OwnCharacter().level = 120;
    for (int member = 0; member < members; ++member)
    {
        Kernel::GuildMemberSlot& slot = guild.members[static_cast<std::size_t>(member)];
        PutGuildText(slot.name, member == 3 ? std::string_view("\xD1"
                                                               "and\xFA")
                                            : std::string_view(std::format("Socio{:02}", member)));
        slot.number = static_cast<std::uint8_t>(member);
        slot.server = member % 4 == 0 ? std::uint8_t{0xff} : static_cast<std::uint8_t>(member % 4);
        slot.status = member == 0   ? MasterStatus
                      : member == 1 ? std::uint8_t{0x40}
                      : member == 2 ? std::uint8_t{0x20}
                                    : MemberStatus;
        ++guild.memberCount;
        Guild::AddTheGuildMember(scene.world, guild, slot);
    }
}

// The notice of five rows, one with an accent.
template <class SceneT> inline void TheNoticeOfFiveRows(SceneT& scene)
{
    constexpr std::array<std::string_view, 5> Rows{"Aviso del gremio", "Reunion en Devias", "Traer pociones",
                                                   "Gran evento m\xE9s", "Gracias a todos"};
    auto& window = scene.Guild().window;
    for (const std::string_view row : Rows)
        window.notice.push_back(Guild::GuildNoticeRow{.toggled = 0, .text = std::string(row)});
}

// The three guilds of the union list (the E9), each with a mark of one colour.
template <class SceneT> inline void ThreeUnionGuilds(SceneT& scene)
{
    constexpr std::array<std::string_view, 3> Names{"Teros", "Ceibos", "Hornero"};
    for (std::size_t at = 0; at < Names.size(); ++at)
    {
        std::array<std::uint8_t, Kernel::GuildMarkNibbles> mark{};
        mark.fill(static_cast<std::uint8_t>(at + 4));
        Guild::AddTheUnion(scene.Guild().window, mark, Names[at], static_cast<std::uint8_t>(at + 1));
    }
}

// What tab 0's draw leaves of the notice list: 0x88 × 0x50 (0xe2 above the window's).
inline void TheNoticeListAsTabZeroLeavesIt(GuildScene& scene)
{
    Ui::OldList& list = scene.Guild().window.noticeList;
    list.base.width = 0x88;
    list.base.height = 0x50;
}

// The window's corner is (450, 0): the leave button of tab 0 is at (520, 362), 50 × 18; the three master buttons of tab
// 1 at (468, 350), (520, 350) and (572, 350); the close button at (475, 395).
inline void TheGuildTab(GuildScene& scene, std::int32_t tab)
{
    scene.Guild().window.tab = tab;
}

inline void NoGuild(GuildScene& scene)
{
    scene.world.Hero().guildStatus = 0xff;
    scene.world.Hero().word1f2 = 0xffff;
}

inline void NoGuildCloseHelp(GuildScene& scene)
{
    NoGuild(scene);
    scene.mouse = Ui::Point{480, 400};
}

inline void TheNoticeTab(GuildScene& scene)
{
    JoinTheGuild(scene, MemberStatus, "", 25);
    TheNoticeOfFiveRows(scene);
    TheGuildTab(scene, 0);
}

inline void TheNoticeTabAsMaster(GuildScene& scene)
{
    JoinTheGuild(scene, MasterStatus, "", 25);
    TheNoticeOfFiveRows(scene);
    TheGuildTab(scene, 0);
}

inline void TheLeaveHover(GuildScene& scene)
{
    TheNoticeTab(scene);
    scene.mouse = Ui::Point{530, 370};
}

inline void TheLeavePressed(GuildScene& scene)
{
    TheLeaveHover(scene);
    scene.Guild().window.tabButtons[Guild::GuildLeaveButton].pressed = 1;
}

inline void TheNoticeCloseHelp(GuildScene& scene)
{
    TheNoticeTab(scene);
    scene.mouse = Ui::Point{480, 400};
}

inline void TheNoticeWithoutRows(GuildScene& scene)
{
    JoinTheGuild(scene, MemberStatus, "", 3);
    PutGuildText(scene.Guild().window.name88, "");
    TheGuildTab(scene, 0);
}

inline void TheMembersTab(GuildScene& scene)
{
    JoinTheGuild(scene, MemberStatus, "", 25);
    TheGuildTab(scene, 1);
}

inline void TheMembersTabWithoutMembers(GuildScene& scene)
{
    JoinTheGuild(scene, MemberStatus, "", 0);
    TheGuildTab(scene, 1);
}

// Scrolled to the end with the last row chosen.
inline void TheMembersAtTheEnd(GuildScene& scene)
{
    TheMembersTab(scene);
    Ui::OldList& list = scene.Guild().window.memberList;
    const std::size_t size = scene.Guild().window.members.size();
    Ui::ScrollTheList(list, size, 10000);
    Ui::SelectInTheList(list, size, list.scroll + 5);
}

inline void TheMembersAtTheEndWithTheKeys(GuildScene& scene)
{
    TheMembersAtTheEnd(scene);
    scene.world.GameUi().focusedList = Guild::GuildMemberListId;
}

inline void TheMasterMembersTab(GuildScene& scene)
{
    JoinTheGuild(scene, MasterStatus, "", 25);
    TheGuildTab(scene, 1);
    Ui::SelectInTheList(scene.Guild().window.memberList, scene.Guild().window.members.size(), 2);
}

inline void TheKickHover(GuildScene& scene)
{
    TheMasterMembersTab(scene);
    scene.mouse = Ui::Point{580, 355};
}

inline void TheKickPressed(GuildScene& scene)
{
    TheKickHover(scene);
    scene.Guild().window.memberButtons[Guild::GuildKickButton].pressed = 1;
}

inline void TheAssignHover(GuildScene& scene)
{
    TheMasterMembersTab(scene);
    scene.mouse = Ui::Point{480, 355};
}

inline void TheUnionTabWithoutAUnion(GuildScene& scene)
{
    JoinTheGuild(scene, MasterStatus, "", 5);
    TheGuildTab(scene, 2);
}

// The union tab drawn before tab 0 ever was: the union list hangs from the notice list's 100.
inline void TheUnionBeforeTabZero(GuildScene& scene)
{
    JoinTheGuild(scene, MemberStatus, "Alianza", 5);
    ThreeUnionGuilds(scene);
    TheGuildTab(scene, 2);
}

inline void TheUnionAfterTabZero(GuildScene& scene)
{
    TheUnionBeforeTabZero(scene);
    TheNoticeListAsTabZeroLeavesIt(scene);
}

inline void TheUnionMasterOfAnother(GuildScene& scene)
{
    JoinTheGuild(scene, MasterStatus, "Alianza", 5);
    ThreeUnionGuilds(scene);
    TheNoticeListAsTabZeroLeavesIt(scene);
    TheGuildTab(scene, 2);
    Ui::SelectInTheList(scene.Guild().window.unionList, scene.Guild().window.unions.size(), 2);
}

inline void TheUnionMasterOfIt(GuildScene& scene)
{
    JoinTheGuild(scene, MasterStatus, "Talas", 5);
    ThreeUnionGuilds(scene);
    TheNoticeListAsTabZeroLeavesIt(scene);
    TheGuildTab(scene, 2);
    Ui::SelectInTheList(scene.Guild().window.unionList, scene.Guild().window.unions.size(), 1);
}

inline void TheUnionKickHover(GuildScene& scene)
{
    TheUnionMasterOfIt(scene);
    scene.mouse = Ui::Point{530, 232};
}

inline void TheUnionKickPressed(GuildScene& scene)
{
    TheUnionKickHover(scene);
    scene.Guild().window.tabButtons[Guild::GuildUnionKickButton].pressed = 1;
}

inline void TheUnionLeaveHover(GuildScene& scene)
{
    TheUnionMasterOfAnother(scene);
    scene.mouse = Ui::Point{530, 355};
}

// The guild master's window.
inline void ThePageQuestionWithoutAGuild(GuildScene& scene)
{
    NoGuild(scene);
    scene.Guild().createStep = 0;
}

inline void ThePageQuestionWithAGuild(GuildScene& scene)
{
    JoinTheGuild(scene, MasterStatus, "", 0);
    scene.Guild().createStep = 0;
}

inline void TheQuestionCloseHelp(GuildScene& scene)
{
    ThePageQuestionWithoutAGuild(scene);
    scene.mouse = Ui::Point{480, 400};
}

inline void TheQuestionCreateHover(GuildScene& scene)
{
    ThePageQuestionWithoutAGuild(scene);
    scene.mouse = Ui::Point{510, 130};
}

inline void TheNamePage(GuildScene& scene)
{
    NoGuild(scene);
    scene.Guild().createKind = 1;
    scene.Guild().createStep = 1;
    PutGuildText(scene.Guild().table[static_cast<std::size_t>(Kernel::CreatingGuildIndex)].guildName, "");
}

// "Ñandú" typed in the field, the caret in its first half-second of the blink or its second.
inline void TheNameTyped(GuildScene& scene, std::int32_t draws)
{
    TheNamePage(scene);
    Ui::OldEdit& edit = scene.world.ChatInput().dialogEdit;
    // UTF-8, as the keys give it (the field encodes it to Windows-1252): raw 0xD1 and 0xFA bytes are not text to it.
    Ui::TypeInTheEdit(edit, "\xC3\x91"
                            "and\xC3\xBA");
    edit.draws = draws;
}

inline void TheNameTypedCaretOn(GuildScene& scene)
{
    TheNameTyped(scene, 0);
}

inline void TheNameTypedCaretOff(GuildScene& scene)
{
    TheNameTyped(scene, 12);
}

// A mark of four colors (the cells in the order of the grid) and color 0 chosen.
inline void TheMarkOfFourColors(GuildScene& scene)
{
    auto& mark = scene.Guild().table[static_cast<std::size_t>(Kernel::CreatingGuildIndex)].mark;
    for (std::size_t cell = 0; cell < mark.size(); ++cell)
        mark[cell] = static_cast<std::uint8_t>((cell / 16) + 4);
    scene.Guild().markColor = 0;
}

inline void TheMarkPageOfAGuild(GuildScene& scene)
{
    JoinTheGuild(scene, MasterStatus, "", 0);
    scene.Guild().createKind = 2;
    scene.Guild().createStep = 2;
    TheMarkOfFourColors(scene);
}

inline void TheNamePageWithTheMark(GuildScene& scene)
{
    TheNameTypedCaretOn(scene);
    TheMarkOfFourColors(scene);
}

inline void TheNextHover(GuildScene& scene)
{
    TheMarkPageOfAGuild(scene);
    scene.mouse = Ui::Point{560, 375};
}

inline void TheNextPressed(GuildScene& scene)
{
    TheNextHover(scene);
    scene.Guild().secondWindow.buttons[Guild::SecondGuildNextButton].pressed = 1;
}

inline void TheConfirmPage(GuildScene& scene)
{
    NoGuild(scene);
    scene.Guild().createKind = 1;
    scene.Guild().createStep = 3;
    PutGuildText(scene.Guild().table[static_cast<std::size_t>(Kernel::CreatingGuildIndex)].guildName, "Ceibo");
    TheMarkOfFourColors(scene);
}

// The positions window: the master chose a member (its rank is in the dialog), pressed the position button, and the
// panels' dialog took the window's draw. Its box stands at (214, 55).
inline Core::Expected<void, std::string> OpenThePositionsWindow(GuildScene& scene)
{
    Guild::GuildState& guild = scene.Guild();
    guild.window.tab = 1;
    const Ui::OldButton& assign = guild.window.memberButtons[Guild::GuildAssignButton];
    const std::int32_t mouseX = assign.base.x + assign.base.width / 2;
    const std::int32_t mouseY = assign.base.y + assign.base.height / 2;
    const auto step = [&]()
    {
        return Guild::StepTheGuildWindow(Guild::GuildWindowStepContext{.world = scene.world,
                                                                       .guild = guild,
                                                                       .chat = scene.world.States().chat,
                                                                       .mouseX = mouseX,
                                                                       .mouseY = mouseY,
                                                                       .screen = {640, 480},
                                                                       .send = [](Protocol::Outgoing) {},
                                                                       .keyEdge = [](std::uint8_t) { return false; },
                                                                       .keyDown = [](std::uint8_t) { return false; },
                                                                       .now = 5000,
                                                                       .measure = &scene.text,
                                                                       .texts = &*scene.data.text});
    };
    Kernel::MouseState& mouse = scene.world.Mouse();
    mouse.pendingClick = true;
    mouse.leftHeld = true;
    if (auto pressed = step(); !pressed.HasValue())
        return pressed;
    mouse.pendingClick = false;
    mouse.leftHeld = false;
    mouse.releasedClick = true;
    auto released = step();
    mouse.releasedClick = false;
    return released;
}

inline void ThePositionsOfAnAssistant(GuildScene& scene)
{
    JoinTheGuild(scene, MasterStatus, "", 5);
    Ui::SelectInTheList(scene.Guild().window.memberList, scene.Guild().window.members.size(), 1);
    EXPECT_TRUE(OpenThePositionsWindow(scene).HasValue());
}

inline void ThePositionsOfABattleMaster(GuildScene& scene)
{
    ThePositionsOfAnAssistant(scene);
    scene.Guild().positions.choice = Guild::BattleMasterChoice;
}

inline void ThePositionsOkHover(GuildScene& scene)
{
    ThePositionsOfAnAssistant(scene);
    scene.mouse = Ui::Point{280, 180};
}

inline void ThePositionsCancelPressed(GuildScene& scene)
{
    ThePositionsOfAnAssistant(scene);
    scene.mouse = Ui::Point{330, 180};
    scene.Guild().positions.buttons[Guild::GuildPositionsCancelButton].pressed = 1;
}

// The war: our guild 3 against "Teros" (entry 5), 7 points to 4.
inline void TheWarAs(GuildScene& scene, std::uint8_t team, std::string_view rival)
{
    JoinTheGuild(scene, MemberStatus, "", 0);
    Guild::GuildState& guild = scene.Guild();
    PutGuildText(guild.table[5].guildName, "Teros");
    for (std::size_t nibble = 0; nibble < guild.table[5].mark.size(); ++nibble)
        guild.table[5].mark[nibble] = static_cast<std::uint8_t>((nibble * 3 + 1) % 16);
    guild.warOn = 1;
    guild.warTeam = team;
    PutGuildText(guild.rival, rival);
    scene.world.States().events.battleScores = Kernel::BattleScores{.ours = 7, .theirs = 4};
}

inline void TheWarAsTheBlueTeam(GuildScene& scene)
{
    TheWarAs(scene, 1, "Teros");
}

inline void TheWarAsTheRedTeam(GuildScene& scene)
{
    TheWarAs(scene, 0, "Teros");
}

inline void TheWarWithAnUnknownRival(GuildScene& scene)
{
    TheWarAs(scene, 1, "Nadie");
}

inline void TheWarWithTheInventory(GuildScene& scene)
{
    TheWarAsTheBlueTeam(scene);
    scene.world.Panels().inventory = 1;
}

inline void NoWar(GuildScene& scene)
{
    TheWarAsTheBlueTeam(scene);
    scene.Guild().warOn = 0;
}

inline void TheSecondScore(GuildScene& scene)
{
    JoinTheGuild(scene, MemberStatus, "", 0);
    Guild::GuildState& guild = scene.Guild();
    PutGuildText(guild.table[5].guildName, "Teros");
    PutGuildText(guild.table[6].guildName, "Ceibos");
    auto& soccer = scene.world.GuildBattle().soccer;
    soccer.active = true;
    PutGuildText(soccer.firstName, "Teros");
    PutGuildText(soccer.secondName, "Ceibos");
    scene.world.States().events.battleScores = Kernel::BattleScores{.ours = 2, .theirs = 9};
}

inline void TheWarAndTheSecondScore(GuildScene& scene)
{
    TheSecondScore(scene);
    scene.Guild().warOn = 1;
    scene.Guild().warTeam = 1;
    PutGuildText(scene.Guild().rival, "Teros");
}

enum class GuildPiece : std::uint8_t
{
    Window,
    Second,
    Positions,
    War,
};

struct GuildCase
{
    std::string_view name;
    GuildPiece piece = GuildPiece::Window;
    void (*setUp)(GuildScene& scene) = nullptr;
};

template <std::int32_t Tab> inline void TheTab(GuildScene& scene)
{
    TheGuildTab(scene, Tab);
}

inline constexpr std::array<GuildCase, 47> GuildStates{{
    {"no-guild", GuildPiece::Window, NoGuild},
    {"no-guild-close-help", GuildPiece::Window, NoGuildCloseHelp},
    {"notice-member", GuildPiece::Window, TheNoticeTab},
    {"notice-master", GuildPiece::Window, TheNoticeTabAsMaster},
    {"notice-no-rows", GuildPiece::Window, TheNoticeWithoutRows},
    {"notice-leave-hover", GuildPiece::Window, TheLeaveHover},
    {"notice-leave-pressed", GuildPiece::Window, TheLeavePressed},
    {"notice-close-help", GuildPiece::Window, TheNoticeCloseHelp},
    {"members", GuildPiece::Window, TheMembersTab},
    {"members-empty", GuildPiece::Window, TheMembersTabWithoutMembers},
    {"members-end", GuildPiece::Window, TheMembersAtTheEnd},
    {"members-end-keys", GuildPiece::Window, TheMembersAtTheEndWithTheKeys},
    {"members-master", GuildPiece::Window, TheMasterMembersTab},
    {"members-master-kick-hover", GuildPiece::Window, TheKickHover},
    {"members-master-kick-pressed", GuildPiece::Window, TheKickPressed},
    {"members-master-assign-hover", GuildPiece::Window, TheAssignHover},
    {"union-none", GuildPiece::Window, TheUnionTabWithoutAUnion},
    {"union-before-tab-0", GuildPiece::Window, TheUnionBeforeTabZero},
    {"union-after-tab-0", GuildPiece::Window, TheUnionAfterTabZero},
    {"union-master-of-another", GuildPiece::Window, TheUnionMasterOfAnother},
    {"union-master-of-it", GuildPiece::Window, TheUnionMasterOfIt},
    {"union-kick-hover", GuildPiece::Window, TheUnionKickHover},
    {"union-kick-pressed", GuildPiece::Window, TheUnionKickPressed},
    {"union-leave-hover", GuildPiece::Window, TheUnionLeaveHover},
    {"page-question-no-guild", GuildPiece::Second, ThePageQuestionWithoutAGuild},
    {"page-question-guild", GuildPiece::Second, ThePageQuestionWithAGuild},
    {"page-question-close-help", GuildPiece::Second, TheQuestionCloseHelp},
    {"page-question-create-hover", GuildPiece::Second, TheQuestionCreateHover},
    {"page-name-empty", GuildPiece::Second, TheNamePage},
    {"page-name-typed-caret-on", GuildPiece::Second, TheNameTypedCaretOn},
    {"page-name-typed-caret-off", GuildPiece::Second, TheNameTypedCaretOff},
    {"page-name-four-colors", GuildPiece::Second, TheNamePageWithTheMark},
    {"page-mark", GuildPiece::Second, TheMarkPageOfAGuild},
    {"page-mark-next-hover", GuildPiece::Second, TheNextHover},
    {"page-mark-next-pressed", GuildPiece::Second, TheNextPressed},
    {"page-confirm", GuildPiece::Second, TheConfirmPage},
    {"positions-assistant", GuildPiece::Positions, ThePositionsOfAnAssistant},
    {"positions-battle-master", GuildPiece::Positions, ThePositionsOfABattleMaster},
    {"positions-ok-hover", GuildPiece::Positions, ThePositionsOkHover},
    {"positions-cancel-pressed", GuildPiece::Positions, ThePositionsCancelPressed},
    {"war-blue", GuildPiece::War, TheWarAsTheBlueTeam},
    {"war-red", GuildPiece::War, TheWarAsTheRedTeam},
    {"war-unknown-rival", GuildPiece::War, TheWarWithAnUnknownRival},
    {"war-with-inventory", GuildPiece::War, TheWarWithTheInventory},
    {"no-war", GuildPiece::War, NoWar},
    {"second-score", GuildPiece::War, TheSecondScore},
    {"war-and-second-score", GuildPiece::War, TheWarAndTheSecondScore},
}};

// The two screens every state is recorded on.
inline constexpr std::array<Core::PixelSize, 2> GuildScreens{{{1024, 768}, {1920, 1080}}};

inline std::string_view PieceName(GuildPiece piece)
{
    switch (piece)
    {
    case GuildPiece::Window:
        return "window";
    case GuildPiece::Second:
        return "second";
    case GuildPiece::Positions:
        return "positions";
    case GuildPiece::War:
        return "war";
    }
    return "?";
}

// The canvas the HUD draws the piece on: the windows' stage is the Right's, the panels' dialog's the Hud's and the
// war score's the Stretch's (it moves to the top by itself).
inline Render::Canvas CanvasOfPiece(GuildPiece piece)
{
    switch (piece)
    {
    case GuildPiece::Window:
    case GuildPiece::Second:
        return Render::Canvas::Right;
    case GuildPiece::Positions:
        return Render::Canvas::Hud;
    case GuildPiece::War:
        return Render::Canvas::Stretch;
    }
    return Render::Canvas::Hud;
}

// The state's piece, drawn by the HUD's function as the HUD calls it at its point of the frame.
inline void DrawTheGuildPiece(GuildScene& scene, const GuildCase& state)
{
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = GuildContextOf(scene);
    const Ui::HudCanvasScope canvas(context, CanvasOfPiece(state.piece));
    Guild::GuildState& guild = scene.Guild();
    switch (state.piece)
    {
    case GuildPiece::Window:
        ASSERT_TRUE(Guild::DrawTheGuildWindow(context, guild).HasValue());
        return;
    case GuildPiece::Second:
        ASSERT_TRUE(Guild::DrawTheSecondGuildWindow(context, guild).HasValue());
        return;
    case GuildPiece::Positions:
        ASSERT_TRUE(Guild::DrawThePanelDialog(context, scene.world.Panels().delegated.panelDialog, guild).HasValue());
        return;
    case GuildPiece::War:
        ASSERT_TRUE(
            Guild::DrawTheWarScore(context, panels, guild, scene.world.States().events.battleScores).HasValue());
        return;
    }
}

// The name of what a slot draws: the game's art by its file, a text by its pixels, a guild mark, a color's square or an
// alliance row's mark by its slot and its pixels.
inline std::string GuildTextureName(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot)
{
    constexpr std::uint16_t FirstPainted = Render::FirstGuildMarkTextureSlot.value;
    constexpr std::uint16_t EndPainted = Render::FirstGuiImageTextureSlot.value;
    if (!slot.has_value() || slot->value < FirstPainted || slot->value >= EndPainted)
        return InventoryTextureName(store, slot);
    const std::optional<Data::Textures::LoadedTexture> painted = store.Find(*slot);
    if (!painted.has_value())
        return std::format("slot {} not in the store", slot->value);
    return std::format("painted {} {:016x}", slot->value, Fnv1a64(std::as_bytes(std::span(painted->texture.pixels))));
}

// What the controls of the guild's windows hold after a draw: the three lists (base, scroll, choice and bar), the
// buttons' bases, states, labels and presses, the positions window's corner and choice, and the name field.
inline std::string ControlsOf(GuildScene& scene)
{
    const Guild::GuildState& guild = scene.Guild();
    const auto base = [](const Ui::OldWindowBase& window)
    { return std::format("{},{},{}x{}/{}", window.x, window.y, window.width, window.height, window.state); };
    const auto list = [&](const Ui::OldList& item)
    {
        return std::format("{} s{} c{} bar {:08x},{:08x},{:08x},{:08x}", base(item.base), item.scroll, item.selection,
                           std::bit_cast<std::uint32_t>(item.barTop), std::bit_cast<std::uint32_t>(item.barBottom),
                           std::bit_cast<std::uint32_t>(item.thumbY), std::bit_cast<std::uint32_t>(item.thumbHeight));
    };
    const auto button = [&](const Ui::OldButton& item)
    { return std::format("{} p{} '{}'", base(item.base), item.pressed, RecordedBytes(item.label.value_or("-"))); };
    std::string text = std::format("members[{}] notice[{}] union[{}]", list(guild.window.memberList),
                                   list(guild.window.noticeList), list(guild.window.unionList));
    for (const Ui::OldButton& item : guild.window.memberButtons)
        text += std::format(" mb[{}]", button(item));
    for (const Ui::OldButton& item : guild.window.tabButtons)
        text += std::format(" tb[{}]", button(item));
    for (const Ui::OldButton& item : guild.secondWindow.buttons)
        text += std::format(" sb[{}]", button(item));
    for (const Ui::OldButton& item : guild.positions.buttons)
        text += std::format(" pb[{}]", button(item));
    const Ui::OldEdit& field = scene.world.ChatInput().dialogEdit;
    text += std::format(" positions={},{} choice={} field[{} draws={} caret={:08x} filter={} focus={} list={}]",
                        guild.positions.x, guild.positions.y, guild.positions.choice, base(field.base), field.draws,
                        std::bit_cast<std::uint32_t>(field.caretHeight), field.filter,
                        static_cast<int>(scene.world.ChatInput().focus), scene.world.GameUi().focusedList);
    return text;
}

// The marks, color squares and alliance marks uploaded, in order, with the pixels each slot ended with.
inline std::string UploadsOf(const GuildScene& scene)
{
    std::vector<std::uint16_t> order;
    std::uint64_t hash = Fnv1aOffsetBasis;
    const auto mix = [&hash](std::uint64_t value)
    {
        for (int shift = 0; shift < 64; shift += 8)
            hash = (hash ^ ((value >> shift) & 0xffu)) * Fnv1aPrime;
    };
    for (const std::uint16_t slot : scene.store.loaded)
    {
        if (slot < Render::FirstGuildMarkTextureSlot.value || slot >= Render::FirstGuiImageTextureSlot.value)
            continue;
        order.push_back(slot);
        mix(slot);
    }
    std::vector<std::uint16_t> distinct = order;
    std::ranges::sort(distinct);
    distinct.erase(std::unique(distinct.begin(), distinct.end()), distinct.end());
    for (const std::uint16_t slot : distinct)
    {
        if (const auto painted = scene.store.Find(Render::TextureSlot{slot}))
            mix(Fnv1a64(std::as_bytes(std::span(painted->texture.pixels))));
    }
    return std::format("{}:{:016x}", order.size(), hash);
}
} // namespace Client::Tests

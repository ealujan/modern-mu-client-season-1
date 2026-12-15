#include "Core/PixelSize.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowBase.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/KitColors.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"
#include "support/FriendScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <cstdint>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// The old windows' views (social Task 7): the windows and the bar's icons fill views, and what they draw from them must
// equal the drawing recorded before the split (data/friends/quads.txt and handoff.txt), with the rand(), the DC and
// the controls it leaves (data/friends/after.txt).
namespace
{
using Client::Tests::DrawnVertex;
using Client::Tests::FriendCase;
using Client::Tests::FriendScene;
using Client::Tests::RecordedCase;

std::filesystem::path FriendsData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "friends" / name;
}

constexpr std::string_view QuadsHeader =
    "social Task 7, Step 1: the quads of each state of support/FriendScenes.h (the friends window and its tabs, the\n"
    "add-a-friend box, the message boxes, the chats, the letters, the window list and the bar's friends icons) at\n"
    "1024 x 768 and 1920 x 1080 on the Hud canvas, as the ported drawing at 0d2971ba made them. A window with a\n"
    "portrait is split where the portrait is drawn, each part with the batch's hand-off at its end.";

constexpr std::string_view HandOffHeader =
    "social Task 7, Step 1: the batch's state after each case of quads.txt, as the ported drawing left it.";

constexpr std::string_view AfterHeader =
    "social Task 7, Step 1: per state and size, what the ported drawing at 0d2971ba left besides its quads: the "
    "rand()\n"
    "state after it, the DC's text colors and font, and the old windows' controls (bases, states, scrolls, choices,\n"
    "bars, EDITs with their draw counts and carets, buttons and their presses, the window list's blinks).";

class OldWindowViewsTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // The vertices and the hand-off of `state` on `screen`, split where a portrait is drawn.
    std::vector<RecordedCase> Drawn(const FriendCase& state, Client::Core::PixelSize screen)
    {
        FriendScene scene(m_data, screen);
        state.setUp(scene);
        Client::Tests::DrawTheFriendPiece(scene, state);
        const std::vector<DrawnVertex> all =
            Client::Tests::VerticesOf(scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                      { return Client::Tests::FriendTextureName(scene.store, slot); });
        std::vector<RecordedCase> parts;
        std::size_t from = 0;
        const std::string name = std::format("{} {}", state.name, Client::Tests::PieceName(state.piece));
        for (const Client::Tests::PortraitCut& cut : scene.cuts)
        {
            const std::size_t to = std::min(cut.vertices, all.size());
            parts.push_back(
                RecordedCase{.name = std::format("{} part {}", name, parts.size()),
                             .screen = screen,
                             .vertices = std::vector<DrawnVertex>(all.begin() + static_cast<std::ptrdiff_t>(from),
                                                                  all.begin() + static_cast<std::ptrdiff_t>(to)),
                             .handOff = cut.handOff});
            from = to;
        }
        parts.push_back(RecordedCase{
            .name = scene.cuts.empty() ? name : std::format("{} part {}", name, parts.size()),
            .screen = screen,
            .vertices = std::vector<DrawnVertex>(all.begin() + static_cast<std::ptrdiff_t>(from), all.end()),
            .handOff = Client::Tests::HandOffOf(scene.sprites)});
        return parts;
    }

    // What the piece leaves besides what it draws.
    std::string AfterOf(const FriendCase& state, Client::Core::PixelSize screen)
    {
        FriendScene scene(m_data, screen);
        state.setUp(scene);
        Client::Tests::DrawTheFriendPiece(scene, state);
        return std::format("{} {} {}x{} rand={:08x} text={:08x} background={:08x} font={} cuts={} |{}", state.name,
                           Client::Tests::PieceName(state.piece), screen.width, screen.height, scene.random.State(),
                           Client::Render::BitsOf(scene.colors.text), Client::Render::BitsOf(scene.colors.background),
                           static_cast<int>(scene.dcFont), scene.cuts.size(), Client::Tests::ControlsOf(scene));
    }

    // What the walk shows of the scene's windows, in the order it shows them, and what it left in the scene.
    std::vector<Client::Ui::OldWindowView> Walked(FriendScene& scene)
    {
        std::vector<Client::Ui::OldWindowView> shown;
        Client::Tests::WithTheFriendDraw(
            scene,
            [&](const Client::Ui::OldWindowDrawContext& context, const Client::Ui::OldWindowDrawView& view)
            {
                const auto walked = Client::Ui::WalkTheOldWindows(scene.Manager(), context, view,
                                                                  [&shown](const Client::Ui::OldWindowView& window)
                                                                  { shown.push_back(window); });
                EXPECT_TRUE(walked.HasValue());
            });
        return shown;
    }

    Client::Tables::GameData m_data;
};

// Every state at both sizes draws the quads and leaves the batch as recorded before the split.
TEST_F(OldWindowViewsTest, TheSplitDrawsTheSameWindows)
{
    std::vector<RecordedCase> drawn;
    for (const FriendCase& state : Client::Tests::FriendStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::FriendScreens)
        {
            for (RecordedCase& part : Drawn(state, screen))
                drawn.push_back(std::move(part));
        }
    }
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteRecordedCases(FriendsData("quads.txt"), drawn, QuadsHeader);
        std::vector<RecordedCase> leaves = drawn;
        for (RecordedCase& recorded : leaves)
            recorded.vertices.clear();
        Client::Tests::WriteRecordedCases(FriendsData("handoff.txt"), leaves, HandOffHeader);
        Client::Tests::FailBecauseRecorded(FriendsData("quads.txt"));
        return;
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(FriendsData("quads.txt"));
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(FriendsData("handoff.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
}

// Every state at both sizes leaves the rand(), the DC and the controls as the ported drawing did.
TEST_F(OldWindowViewsTest, TheFillsLeaveTheRandTheDcAndTheControlsAsTheyWere)
{
    std::vector<std::string> lines;
    for (const FriendCase& state : Client::Tests::FriendStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::FriendScreens)
            lines.push_back(AfterOf(state, screen));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(FriendsData("after.txt"), lines, AfterHeader))
        ADD_FAILURE() << differ;
}

// The walk shows the windows it draws and skips the hidden and the minimized ones; it ends with manager.drawn at 1.
TEST_F(OldWindowViewsTest, TheWalkShowsTheWindowsInTheirOrder)
{
    FriendScene scene(m_data, {1920, 1080});
    const std::int32_t box = Client::Tests::OpenAnOldWindow(scene, 5, 100, 100, "primera");
    ASSERT_EQ(scene.Manager().drawn, 0);
    EXPECT_EQ(Walked(scene).size(), 1u);
    EXPECT_EQ(scene.Manager().drawn, 1);

    scene.Manager().drawn = 0;
    Client::Tests::TheOldWindow(scene, box).base.state = Client::Ui::HiddenWindow;
    EXPECT_TRUE(Walked(scene).empty());
    EXPECT_EQ(scene.Manager().drawn, 1);

    scene.Manager().drawn = 0;
    Client::Tests::TheOldWindow(scene, box).base.state = Client::Ui::MinimizedWindow;
    EXPECT_TRUE(Walked(scene).empty());
    EXPECT_EQ(scene.Manager().drawn, 1);
}

// A message box shows its two rows, the second under the first's measured height, and one or two buttons; the top
// window of the manager is not dim only with the friends window open.
TEST_F(OldWindowViewsTest, TheMessageBoxFillsItsRowsAndItsButtons)
{
    FriendScene scene(m_data, {1920, 1080});
    Client::Tests::TheMessageBox(scene, 5, true, false);
    const std::vector<Client::Ui::OldWindowView> two = Walked(scene);
    ASSERT_EQ(two.size(), 1u);
    const auto* box = std::get_if<Client::Ui::MessageBoxView>(&two[0].content);
    ASSERT_NE(box, nullptr);
    EXPECT_EQ(box->buttonCount, 2);
    EXPECT_EQ(box->buttons[0].kind, "encima");
    EXPECT_EQ(box->buttons[1].kind, "normal");
    EXPECT_FALSE(box->lines[0].text.empty());
    ASSERT_FALSE(box->lines[1].text.empty());
    EXPECT_GT(box->lines[1].top, box->lines[0].top);
    EXPECT_EQ(box->lines[0].font, Client::Render::Text::FontKind::Normal);
    EXPECT_TRUE(two[0].frame.dim);

    FriendScene single(m_data, {1920, 1080});
    Client::Tests::TheMessageBox(single, 8, false, false);
    const std::vector<Client::Ui::OldWindowView> oneShown = Walked(single);
    const auto* one = std::get_if<Client::Ui::MessageBoxView>(&oneShown.front().content);
    ASSERT_NE(one, nullptr);
    EXPECT_EQ(one->buttonCount, 1);
}

// The texts come composed in UTF-8: the friend called "\xD1" "and\xFA" is "Ñandú", not the game's bytes.
TEST_F(OldWindowViewsTest, TextsComeComposedInUtf8)
{
    FriendScene scene(m_data, {1920, 1080});
    static_cast<void>(Client::Tests::OpenAnOldWindow(
        scene, 5, 120, 100, std::string("Borrar a ") + std::string(Client::Tests::Nandu) + " de tu lista?"));
    const std::vector<Client::Ui::OldWindowView> shown = Walked(scene);
    const auto* box = std::get_if<Client::Ui::MessageBoxView>(&shown.front().content);
    ASSERT_NE(box, nullptr);
    const std::string both = box->lines[0].text + "|" + box->lines[1].text;
    EXPECT_NE(both.find("\xC3\x91"
                        "and\xC3\xBA"),
              std::string::npos)
        << both;
}

// The add-a-friend box shows its two buttons and its field, with "Ñandú" in UTF-8 and the caret after it, and counts
// the EDIT's draw once for each pass, as 0x468320 did.
TEST_F(OldWindowViewsTest, TheAddFriendBoxFillsItsFieldAndCountsTheDraw)
{
    FriendScene scene(m_data, {1920, 1080});
    const std::int32_t id = Client::Tests::TheAddBox(scene, Client::Tests::Nandu);
    const std::int32_t before = Client::Tests::TheOldWindow(scene, id).add.edit.draws;

    const std::vector<Client::Ui::OldWindowView> shown = Walked(scene);

    const Client::Ui::OldWindowView* box = nullptr;
    for (const Client::Ui::OldWindowView& window : shown)
        box = window.kind == Client::Ui::OldWindowKind::AddFriendBox ? &window : box;
    ASSERT_NE(box, nullptr);
    const auto* add = std::get_if<Client::Ui::AddFriendBoxView>(&box->content);
    ASSERT_NE(add, nullptr);
    EXPECT_TRUE(add->field.shown);
    EXPECT_TRUE(add->field.focused);
    EXPECT_EQ(add->field.edit.text, "\xC3\x91"
                                    "and\xC3\xBA");
    EXPECT_EQ(Client::Tests::TheOldWindow(scene, id).add.edit.draws, before + 1);
    EXPECT_EQ(add->buttons[0].shown, true);
    EXPECT_NE(add->buttons[0].width, 0);
}

// The friends window shows the tab on view; the friends tab has a row for each friend in view, with "Ñandú" in UTF-8, a
// place per row, the headers' titles with the hovered one lit, and the state's checkbox as the manager holds it.
TEST_F(OldWindowViewsTest, TheFriendsWindowFillsItsFriendsTab)
{
    FriendScene scene(m_data, {1920, 1080});
    Client::Tests::TheFriendsTabWith(scene, 12, true, 1);

    const std::vector<Client::Ui::OldWindowView> shown = Walked(scene);

    ASSERT_EQ(shown.size(), 1u);
    const auto* window = std::get_if<Client::Ui::FriendsWindowView>(&shown[0].content);
    ASSERT_NE(window, nullptr);
    EXPECT_EQ(window->current, 0);
    EXPECT_TRUE(window->stateCheckbox.checked);
    const auto* tab = std::get_if<Client::Ui::FriendsTabView>(&window->tab);
    ASSERT_NE(tab, nullptr);
    ASSERT_FALSE(tab->rows.empty());
    bool accent = false;
    for (const Client::Ui::FriendRowView& row : tab->rows)
        accent = accent || row.name.text == "\xC3\x91"
                                            "and\xC3\xBA";
    EXPECT_TRUE(accent);
    EXPECT_FALSE(tab->rows[0].place.text.empty());
    EXPECT_EQ(tab->buttons.size(), 4u);
    // The hovered header (+0xb4) is the one in white.
    EXPECT_NE(window->titles[1].colors.text, window->titles[2].colors.text);
    EXPECT_EQ(window->titles[1].colors.text, Client::Ui::KitColors::White);
}

// The windows tab shows its 30 rows from the first in view, the chosen one with its band; the letters tab shows its
// letters with their kind and the accents in the sender and the subject.
TEST_F(OldWindowViewsTest, TheWindowsAndTheLettersTabsFillTheirRows)
{
    FriendScene windows(m_data, {1920, 1080});
    Client::Tests::TheWindowsTab(windows);
    const std::vector<Client::Ui::OldWindowView> windowsViewShown = Walked(windows);
    const auto* windowsView = std::get_if<Client::Ui::FriendsWindowView>(&windowsViewShown.front().content);
    ASSERT_NE(windowsView, nullptr);
    const auto* windowsTab = std::get_if<Client::Ui::WindowsTabView>(&windowsView->tab);
    ASSERT_NE(windowsTab, nullptr);
    ASSERT_FALSE(windowsTab->rows.empty());
    EXPECT_EQ(windowsTab->rows[0].title.text, "Ventana 00");
    EXPECT_EQ(windowsTab->rows[3].band.kind, "elegida");

    FriendScene letters(m_data, {1920, 1080});
    Client::Tests::TheLettersTab(letters);
    const std::vector<Client::Ui::OldWindowView> lettersViewShown = Walked(letters);
    const auto* lettersView = std::get_if<Client::Ui::FriendsWindowView>(&lettersViewShown.front().content);
    ASSERT_NE(lettersView, nullptr);
    const auto* lettersTab = std::get_if<Client::Ui::LettersTabView>(&lettersView->tab);
    ASSERT_NE(lettersTab, nullptr);
    ASSERT_GE(lettersTab->rows.size(), 4u);
    EXPECT_EQ(lettersTab->rows[2].sender.text.text, "\xC3\x91"
                                                    "and\xC3\xBA");
    EXPECT_EQ(lettersTab->rows[3].subject.text.text, "Man\xC3\xA1");
    EXPECT_NE(lettersTab->rows[0].read, lettersTab->rows[1].read);
    EXPECT_EQ(lettersTab->rows[1].band.kind, "elegida");
    EXPECT_EQ(lettersTab->marks.separatorLefts.size(), 3u);
}
// The chat shows its lines as the game wrapped them (a line with no speaker is "sistema"), the members only with more
// than two (or with the invite list), the invite list and its line with the invite mode, and its field with "hola".
TEST_F(OldWindowViewsTest, TheChatFillsItsLinesItsMembersAndItsField)
{
    FriendScene plain(m_data, {1920, 1080});
    Client::Tests::TheChatWithTwoMembers(plain);
    const std::vector<Client::Ui::OldWindowView> twoShown = Walked(plain);
    const auto* two = std::get_if<Client::Ui::ChatWindowView>(&twoShown.front().content);
    ASSERT_NE(two, nullptr);
    ASSERT_FALSE(two->lines.empty());
    EXPECT_FALSE(two->members.has_value());
    EXPECT_FALSE(two->membersSeparator.has_value());
    EXPECT_FALSE(two->sendShown);
    EXPECT_TRUE(two->field.shown);
    EXPECT_EQ(two->field.edit.text, "hola");
    bool system = false;
    bool member = false;
    for (const Client::Ui::ChatLineView& line : two->lines)
    {
        system = system || (line.kind == "sistema" && line.name.text.empty());
        member = member || (line.kind == "miembro" && !line.name.text.empty());
    }
    EXPECT_TRUE(system);
    EXPECT_TRUE(member);

    FriendScene invites(m_data, {1920, 1080});
    Client::Tests::TheChatWithInvites(invites);
    const std::vector<Client::Ui::OldWindowView> invitingShown = Walked(invites);
    const auto* inviting = std::get_if<Client::Ui::ChatWindowView>(&invitingShown.back().content);
    ASSERT_NE(inviting, nullptr);
    EXPECT_TRUE(inviting->members.has_value());
    EXPECT_TRUE(inviting->invites.has_value());
    EXPECT_TRUE(inviting->invitesSeparator.has_value());
    EXPECT_TRUE(inviting->sendShown);
    EXPECT_EQ(inviting->inviteButton.kind, "encima");
}

// Two chats at once show their own lines and members, each in its turn.
TEST_F(OldWindowViewsTest, TwoChatsFillTheirOwnLines)
{
    FriendScene scene(m_data, {1920, 1080});
    Client::Tests::TwoChats(scene);
    const std::vector<Client::Ui::OldWindowView> shown = Walked(scene);
    ASSERT_EQ(shown.size(), 2u);
    const auto* first = std::get_if<Client::Ui::ChatWindowView>(&shown[0].content);
    const auto* second = std::get_if<Client::Ui::ChatWindowView>(&shown[1].content);
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    EXPECT_NE(shown[0].frame.left, shown[1].frame.left);
    EXPECT_EQ(first->field.edit.text, "hola");
    EXPECT_TRUE(second->field.edit.text.empty());
    EXPECT_NE(first->lines.size(), second->lines.size());
}
// The reading window shows the body's rows from the list's first, the sender, the date and the time of the letter in
// the header (with "Maná" in the body and "Tordo" as the sender), its five buttons and the portrait's box where the
// game put it; the buttons' line stops at the portrait.
TEST_F(OldWindowViewsTest, TheReadingWindowFillsItsBodyHeaderAndButtons)
{
    FriendScene scene(m_data, {1920, 1080});
    Client::Tests::TheLetterReadHoverButton(scene);
    const std::vector<Client::Ui::OldWindowView> shown = Walked(scene);
    ASSERT_FALSE(shown.empty());
    const auto* read = std::get_if<Client::Ui::LetterReadView>(&shown.back().content);
    ASSERT_NE(read, nullptr);
    EXPECT_FALSE(read->body.empty());
    EXPECT_NE(read->header.text.find("Tordo"), std::string::npos) << read->header.text;
    EXPECT_NE(read->header.text.find("21:30"), std::string::npos) << read->header.text;
    EXPECT_EQ(read->buttons.size(), 5u);
    EXPECT_EQ(read->buttons[1].kind, "encima");
    EXPECT_TRUE(read->portraitSide);
    EXPECT_TRUE(read->portrait.shown);
    EXPECT_LT(read->buttonsWidth, read->width);
    EXPECT_GT(read->portrait.width, 0);
}

// The writing window shows its three fields (with the body's bar and its rows from the first in view), the labels
// right-aligned in the 1000's width and as many buttons as it draws: two without the portrait.
TEST_F(OldWindowViewsTest, TheWritingWindowFillsItsLabelsFieldsAndBar)
{
    FriendScene scene(m_data, {1920, 1080});
    Client::Tests::TheLetterWrittenScrolled(scene);
    const std::vector<Client::Ui::OldWindowView> shown = Walked(scene);
    ASSERT_FALSE(shown.empty());
    const auto* write = std::get_if<Client::Ui::LetterWriteView>(&shown.back().content);
    ASSERT_NE(write, nullptr);
    EXPECT_TRUE(write->toLabel.drawn);
    EXPECT_EQ(write->toLabel.width, write->subjectLabel.width);
    EXPECT_EQ(write->to.edit.text, "Tordo");
    EXPECT_EQ(write->subject.edit.text, "Man\xC3\xA1");
    EXPECT_TRUE(write->body.edit.multiline);
    ASSERT_TRUE(write->body.bar.has_value());
    EXPECT_GT(write->body.bar->thumbHeight, 0.0f);
    EXPECT_TRUE(write->body.focused);
    EXPECT_FALSE(write->to.focused);
    EXPECT_EQ(write->buttons.size(), write->portrait.shown ? 4u : 2u);
    EXPECT_EQ(write->body.edit.text.rfind("Fila 4", 0), 0u) << write->body.edit.text;
}
} // namespace

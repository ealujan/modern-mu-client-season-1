#include "Core/Environment.h"
#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Ui/OldEditFocus.h"
#include "Ui/OldWindows.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/FriendDocuments.h"
#include "support/FriendScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <array>
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iostream>
#include <map>
#include <optional>
#include <ranges>
#include <ratio>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's old window documents against the ported drawing (social Task 8): each window, drawn by the walk with the
// documents as `show`, gives the quads the ported drawing gave, with the colors, the art and the blends, and leaves the
// batch as it did, as recorded before the drawing was deleted (data/friends/quads.txt and handoff.txt).
namespace Client::GameGui
{
namespace
{
using Tests::FriendCase;
using Tests::RecordedCase;

std::filesystem::path FriendsData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "friends" / name;
}

std::string Key(Core::PixelSize screen, std::string_view name)
{
    return std::format("{}x{} {}", screen.width, screen.height, name);
}

// The repository's skins with the frame template's title bar two units taller.
class TallerTitleBars final : public Gui::ISkinFiles
{
public:
    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        std::optional<std::string> read = m_files.Read(path);
        if (read && path.ends_with("marco-viejo.rml"))
        {
            const std::size_t at = read->find("style=\"height: 15dp;\"");
            EXPECT_NE(at, std::string::npos);
            if (at != std::string::npos)
                read->replace(at, 21, "style=\"height: 17dp;\"");
        }
        return read;
    }

    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return m_files.Stamp(path);
    }

    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

private:
    Gui::FolderSkinFiles m_files{Tests::RepoDataDir().parent_path() / "Interface"};
};

// The repository's skins with one rule of amigos.rcss changed: a skin recolours the window list by its kinds.
class RecolouredList final : public Gui::ISkinFiles
{
public:
    RecolouredList(std::string_view from, std::string_view to) : m_from(from), m_to(to) {}

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        std::optional<std::string> read = m_files.Read(path);
        if (read && path.ends_with("amigos.rcss"))
        {
            const std::size_t at = read->find(m_from);
            EXPECT_NE(at, std::string::npos) << m_from;
            if (at != std::string::npos)
                read->replace(at, m_from.size(), m_to);
        }
        return read;
    }

    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return m_files.Stamp(path);
    }

    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

private:
    std::string m_from;
    std::string m_to;
    Gui::FolderSkinFiles m_files{Tests::RepoDataDir().parent_path() / "Interface"};
};

class Season1FriendsTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::FriendArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(FriendsData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_quads.empty());
    }

    // The recorded pieces of a state, split where a portrait is drawn: "<state> windows", then " part N" for each.
    std::vector<const RecordedCase*> RecordedOf(const FriendCase& state, Core::PixelSize screen, std::size_t parts)
    {
        const std::string name = std::format("{} {}", state.name, Tests::PieceName(state.piece));
        std::vector<const RecordedCase*> recorded;
        for (std::size_t part = 0; part < parts; ++part)
        {
            const auto found = m_quads.find(Key(screen, parts == 1 ? name : std::format("{} part {}", name, part)));
            EXPECT_NE(found, m_quads.end());
            if (found != m_quads.end())
                recorded.push_back(&found->second);
        }
        return recorded;
    }

    // Every window state on `screen` for which `wanted` says so, against the recording.
    template <typename Wanted> void ExpectTheWindowsOn(Core::PixelSize screen, const Wanted& wanted)
    {
        std::size_t compared = 0;
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Windows || !wanted(state))
                continue;
            SCOPED_TRACE(Key(screen, state.name));
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            Tests::FriendDocuments documents(screen);
            ASSERT_TRUE(documents.Opened());
            const Tests::FriendDocuments::Drawn drawn = documents.DrawTheWindows(scene, *m_art);
            const std::vector<const RecordedCase*> recorded = RecordedOf(state, screen, drawn.cuts.size() + 1);
            ASSERT_EQ(recorded.size(), drawn.cuts.size() + 1);
            std::size_t from = 0;
            for (std::size_t part = 0; part < recorded.size(); ++part)
            {
                const std::size_t to = part < drawn.cutAt.size() ? drawn.cutAt[part] : drawn.vertices.size();
                const std::vector<Tests::DrawnVertex> piece(drawn.vertices.begin() + static_cast<std::ptrdiff_t>(from),
                                                            drawn.vertices.begin() + static_cast<std::ptrdiff_t>(to));
                Tests::ExpectTheSameVertices(piece, recorded[part]->vertices);
                const Tests::BatchHandOff left =
                    part < drawn.cuts.size() ? drawn.cuts[part].handOff : Tests::HandOffOf(scene.sprites);
                EXPECT_EQ(left, recorded[part]->handOff) << "part " << part;
                from = to;
            }
            Tests::ExpectNoWarning(documents.documents.sink);
            ++compared;
        }
        EXPECT_GT(compared, 0U);
    }

    // The vertices the documents draw for the window state `name` on `screen`.
    std::vector<Tests::DrawnVertex> DocumentsDraw(Core::PixelSize screen, std::string_view name)
    {
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Windows || state.name != name)
                continue;
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            Tests::FriendDocuments documents(screen);
            EXPECT_TRUE(documents.Opened());
            return documents.DrawTheWindows(scene, *m_art).vertices;
        }
        ADD_FAILURE() << name;
        return {};
    }

    // The leftmost x of the vertices that draw art (not texts).
    static float LeftOf(const std::vector<Tests::DrawnVertex>& vertices)
    {
        float left = 1.0e9f;
        for (const Tests::DrawnVertex& vertex : vertices)
            left = std::min(left, std::bit_cast<float>(vertex.bits[0]));
        return left;
    }

    // The names of the texts (the textures that are not art) the vertices draw.
    static std::set<std::string> TextsOf(const std::vector<Tests::DrawnVertex>& vertices)
    {
        std::set<std::string> texts;
        for (const Tests::DrawnVertex& vertex : vertices)
        {
            if (!vertex.texture.empty() && !vertex.texture.ends_with(".tga") && !vertex.texture.ends_with(".jpg"))
                texts.insert(vertex.texture);
        }
        return texts;
    }

    // The vertices the documents draw for the window state `name`, with `files` as the skins when given.
    std::vector<Tests::DrawnVertex> DocumentsDrawWith(std::string_view name, const Gui::ISkinFiles* files,
                                                      Tests::FriendDocuments::Drawn* whole = nullptr)
    {
        const Core::PixelSize screen{1024, 768};
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Windows || state.name != name)
                continue;
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            Tests::FriendDocuments documents(screen, files);
            EXPECT_TRUE(documents.Opened());
            Tests::FriendDocuments::Drawn drawn = documents.DrawTheWindows(scene, *m_art);
            if (whole != nullptr)
                *whole = drawn;
            return drawn.vertices;
        }
        ADD_FAILURE() << name;
        return {};
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
};

// Every state, every kind by its document, in its turn.
bool EveryState(const FriendCase& /*state*/)
{
    return true;
}
} // namespace

// The bar's friends icons, 144 states (six variants over 24 frames of the blink), against the recording.
TEST_F(Season1FriendsTest, TheIconsDrawAsThePortedOnes)
{
    std::size_t compared = 0;
    for (const Core::PixelSize screen : Tests::FriendScreens)
    {
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Icons)
                continue;
            SCOPED_TRACE(Key(screen, state.name));
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            Tests::FriendDocuments documents(screen);
            ASSERT_TRUE(documents.Opened());
            const std::vector<Tests::DrawnVertex> drawn = documents.DrawTheIcons(scene, *m_art, state.frames);
            const auto recorded = m_quads.find(Key(screen, std::format("{} icons", state.name)));
            ASSERT_NE(recorded, m_quads.end());
            Tests::ExpectTheSameVertices(drawn, recorded->second.vertices);
            Tests::ExpectNoWarning(documents.documents.sink);
            ++compared;
        }
    }
    EXPECT_EQ(compared, 288U);
}

TEST_F(Season1FriendsTest, EachWindowDrawsAsThePortedOne)
{
    ExpectTheWindowsOn({1024, 768}, EveryState);
    ExpectTheWindowsOn({1920, 1080}, EveryState);
}

// Two chats open at once draw each its own texts: the texts of the pair are the recorded ones, and more than one
// chat's.
TEST_F(Season1FriendsTest, TwoChatsDrawTheirOwnTexts)
{
    for (const Core::PixelSize screen : Tests::FriendScreens)
    {
        ExpectTheWindowsOn(screen, [](const FriendCase& state) { return state.name == "chats-two"; });
        const std::set<std::string> two = TextsOf(DocumentsDraw(screen, "chats-two"));
        const std::set<std::string> one = TextsOf(DocumentsDraw(screen, "chat-two-members"));
        EXPECT_GT(two.size(), one.size());
    }
}

// A window the player dragged or resized draws where the game moved it: the recorded vertices, and not where it began.
TEST_F(Season1FriendsTest, ADraggedWindowDrawsWhereTheGameMovedIt)
{
    for (const Core::PixelSize screen : Tests::FriendScreens)
    {
        ExpectTheWindowsOn(screen,
                           [](const FriendCase& state)
                           {
                               return state.name == "friends-dragged" || state.name == "friends-resized" ||
                                      state.name == "letter-read-dragged" || state.name == "letter-write-dragged";
                           });
        EXPECT_NE(LeftOf(DocumentsDraw(screen, "friends-dragged")), LeftOf(DocumentsDraw(screen, "friends-12")));
        EXPECT_NE(LeftOf(DocumentsDraw(screen, "letter-read-dragged")), LeftOf(DocumentsDraw(screen, "letter-read")));
        EXPECT_NE(LeftOf(DocumentsDraw(screen, "letter-write-dragged")), LeftOf(DocumentsDraw(screen, "letter-write")));
    }
}

// Every kind's frame is the one template (marco-viejo.rml): a title bar two units taller changes the box, the friends
// window, the add box, the chat, both letters and the window list, and moves nothing else of them.
TEST_F(Season1FriendsTest, TheFrameTemplateIsEveryWindowsFrame)
{
    const TallerTitleBars taller;
    for (const std::string_view name : {"box-modal-notice", "friends-12", "add-box-typed", "chat-two-members",
                                        "letter-read", "letter-write", "window-list-three-chats"})
    {
        SCOPED_TRACE(name);
        const std::vector<Tests::DrawnVertex> before = DocumentsDrawWith(name, nullptr);
        const std::vector<Tests::DrawnVertex> after = DocumentsDrawWith(name, &taller);
        ASSERT_EQ(before.size(), after.size());
        const auto changed = std::ranges::count_if(std::views::iota(std::size_t{0}, before.size()),
                                                   [&](std::size_t at) { return !(before[at] == after[at]); });
        EXPECT_GT(changed, 0);
        // Only a title bar's quad moved in each window (a few vertices of many).
        EXPECT_LT(static_cast<std::size_t>(changed) * 10, before.size());
    }
}

// The window list's colours are the kinds' (amigos.rcss), and the blink is a number: recolouring a kind changes that
// kind's quads and no other, in the colour and not in the places or the alpha the blink gives.
TEST_F(Season1FriendsTest, ASkinRecoloursTheWindowListByItsKinds)
{
    const std::vector<Tests::DrawnVertex> plain = DocumentsDrawWith("window-list-three-chats", nullptr);
    const std::array<std::pair<std::string_view, std::string_view>, 4> rules{
        {{"fondo", "#000000ff"}, {"borde", "#c2c2c2ff"}, {"elegida", "#c2c2c2ff"}, {"en-espera", "#d1bc86ff"}}};
    for (const auto& [kind, colour] : rules)
    {
        SCOPED_TRACE(kind);
        const RecolouredList recoloured(std::format("kind=\"{}\"] {{ mu-tint: {};", kind, colour),
                                        std::format("kind=\"{}\"] {{ mu-tint: #12ab34ff;", kind));
        const std::vector<Tests::DrawnVertex> after = DocumentsDrawWith("window-list-three-chats", &recoloured);
        ASSERT_EQ(plain.size(), after.size());
        const auto changed = std::ranges::count_if(std::views::iota(std::size_t{0}, plain.size()),
                                                   [&](std::size_t at) { return !(plain[at] == after[at]); });
        EXPECT_GT(changed, 0);
        EXPECT_LT(static_cast<std::size_t>(changed) * 2, plain.size());
        for (std::size_t at = 0; at < plain.size(); ++at)
            EXPECT_EQ(plain[at].bits, after[at].bits);
    }
}

// What a frame with five windows open (the friends window, two chats, a letter and a box) costs the documents: each
// frame shows each window's document and the window list's, whose kinds alternate. It prints the time of a frame
// (MU_PRINT_FRAME_COST=1) and checks that the frames draw the same quads: a field that changed reaches every window,
// and what did not change is not drawn again differently.
TEST_F(Season1FriendsTest, FiveWindowsDrawTheSameQuadsEveryFrame)
{
    const Core::PixelSize screen{1024, 768};
    Tests::FriendScene scene(m_data, screen);
    Tests::TheFriendsTabWith(scene, 12, false, 0);
    Tests::OpenAChatWith(scene, 60, 40, 1, 8);
    Tests::OpenAChatWith(scene, 300, 120, 2, 6);
    Tests::TheReadLetter(scene, 0);
    Tests::TheMessageBox(scene, Ui::NoticeCase, false, false);
    Tests::FriendDocuments documents(screen);
    ASSERT_TRUE(documents.Opened());
    const std::vector<Tests::DrawnVertex> first = documents.DrawTheWindows(scene, *m_art).vertices;
    ASSERT_FALSE(first.empty());

    constexpr int Frames = 100;
    const auto start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < Frames; ++frame)
        Tests::ExpectTheSameVertices(documents.DrawTheWindows(scene, *m_art).vertices, first);
    const std::chrono::duration<double, std::milli> spent = std::chrono::steady_clock::now() - start;

    if (Core::ReadEnvironmentVariable("MU_PRINT_FRAME_COST").has_value())
        std::cout << std::format("five windows, two chats: {:.3f} ms a frame\n", spent.count() / Frames);
}

// One host shows several kinds in a row (a frame does, every frame): what changed in a field reaches the window that
// shows it, whichever the others showed in between. Each drawing is the one a fresh host gives for that state.
TEST_F(Season1FriendsTest, AChangedFieldReachesEachWindowWhicheverTheOthersShowedBetween)
{
    const Core::PixelSize screen{1024, 768};
    const std::array<std::string_view, 10> names{
        "friends-12",        "letter-read", "friends-12-checked-hover-tab", "box-modal-notice", "chat-two-members",
        "letter-read-hover", "friends-12",  "window-list-three-chats",      "friends-0",        "chat-two-members"};
    // RmlUi has one state for the process: each fresh drawing is made and its host closed before the shared one opens.
    std::vector<std::vector<Tests::DrawnVertex>> fresh;
    for (const std::string_view name : names)
        fresh.push_back(DocumentsDrawWith(name, nullptr));
    Tests::FriendDocuments shared(screen);
    ASSERT_TRUE(shared.Opened());
    for (std::size_t at = 0; at < names.size(); ++at)
    {
        SCOPED_TRACE(names[at]);
        ASSERT_FALSE(fresh[at].empty());
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Windows || state.name != names[at])
                continue;
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            Tests::ExpectTheSameVertices(shared.DrawTheWindows(scene, *m_art).vertices, fresh[at]);
        }
    }
}

// A window with a portrait draws the window, then the portrait, then the windows over it: the cut sits between the
// letter's frame and the chat that is over it, and what comes before the cut is the letter alone.
TEST_F(Season1FriendsTest, APortraitSitsBetweenItsWindowAndTheNext)
{
    Tests::FriendDocuments::Drawn under;
    const std::vector<Tests::DrawnVertex> both = DocumentsDrawWith("letter-read-under-a-chat", nullptr, &under);
    const std::vector<Tests::DrawnVertex> alone = DocumentsDrawWith("letter-read", nullptr);
    ASSERT_EQ(under.cutAt.size(), 1U);
    const std::size_t cut = under.cutAt.front();
    EXPECT_GT(cut, 0U);
    EXPECT_LT(cut, both.size());
    ASSERT_LE(alone.size(), cut);
    // The letter's quads are the ones before the cut, as when it is alone.
    const std::vector<Tests::DrawnVertex> before(both.begin(),
                                                 both.begin() + static_cast<std::ptrdiff_t>(alone.size()));
    Tests::ExpectTheSameVertices(before, alone);
    // The chat's texts are only after it.
    const std::vector<Tests::DrawnVertex> head(both.begin(), both.begin() + static_cast<std::ptrdiff_t>(cut));
    const std::vector<Tests::DrawnVertex> tail(both.begin() + static_cast<std::ptrdiff_t>(cut), both.end());
    EXPECT_FALSE(tail.empty());
    EXPECT_GT(TextsOf(tail).size(), 0U);
    EXPECT_NE(TextsOf(head), TextsOf(tail));
}

// What the next ported piece finds: after each window state the batch is as the recording says, at each portrait cut
// and at the end (the old windows, the window list, and the icons that leave it alone).
TEST_F(Season1FriendsTest, TheNextPortedPieceGetsTheSameState)
{
    std::size_t withCuts = 0;
    for (const Core::PixelSize screen : Tests::FriendScreens)
    {
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Windows)
                continue;
            SCOPED_TRACE(Key(screen, state.name));
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            Tests::FriendDocuments documents(screen);
            ASSERT_TRUE(documents.Opened());
            const Tests::FriendDocuments::Drawn drawn = documents.DrawTheWindows(scene, *m_art);
            const std::vector<const RecordedCase*> recorded = RecordedOf(state, screen, drawn.cuts.size() + 1);
            ASSERT_EQ(recorded.size(), drawn.cuts.size() + 1);
            for (std::size_t cut = 0; cut < drawn.cuts.size(); ++cut)
                EXPECT_EQ(drawn.cuts[cut].handOff, recorded[cut]->handOff) << "cut " << cut;
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), recorded.back()->handOff);
            withCuts += drawn.cuts.empty() ? 0U : 1U;
        }
    }
    EXPECT_GT(withCuts, 0U);
}

// The fields take typing and keys as the game's EDITs did (the add box's, and the letter's three): what is typed shows
// in the field's view and the documents draw it, and Tab goes on to the next field with the caret in the new one.
TEST_F(Season1FriendsTest, TheFieldsTypeAsBefore)
{
    const Core::PixelSize screen{1024, 768};
    const auto drawn = [&](Tests::FriendScene& scene)
    {
        Tests::FriendDocuments documents(screen);
        EXPECT_TRUE(documents.Opened());
        return documents.DrawTheWindows(scene, *m_art).vertices;
    };

    Tests::FriendScene box(m_data, screen);
    Tests::TheAddBoxTyped(box);
    const std::vector<Tests::DrawnVertex> boxBefore = drawn(box);
    Ui::TypeInTheOldEdit(box.Manager(), "z");
    EXPECT_NE(drawn(box), boxBefore);

    Tests::FriendScene letter(m_data, screen);
    const std::int32_t id = Tests::TheWrittenLetter(letter, false);
    Ui::OldWindow& write = letter.Manager().windows.at(id);
    ASSERT_EQ(letter.Manager().focusedEdit, write.letter.text.base.id);
    std::int32_t focusedList = 0;
    std::vector<Tests::DrawnVertex> last = drawn(letter);
    // The body, then (Tab) the name, then the subject: each takes a letter and the picture changes.
    for (const std::int32_t field : {write.letter.text.base.id, write.letter.to.base.id, write.letter.subject.base.id})
    {
        ASSERT_EQ(letter.Manager().focusedEdit, field);
        Ui::TypeInTheOldEdit(letter.Manager(), "q");
        const std::vector<Tests::DrawnVertex> now = drawn(letter);
        EXPECT_NE(now, last);
        last = now;
        Ui::ApplyKeyToTheOldEdit(letter.Manager(), Ui::OldEditKey::Tab, false, false, nullptr, nullptr, &focusedList);
    }
    EXPECT_EQ(letter.Manager().focusedEdit, write.letter.text.base.id);
}
} // namespace Client::GameGui

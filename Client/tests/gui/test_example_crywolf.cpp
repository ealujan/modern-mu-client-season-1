#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Events/Crywolf/CrywolfFill.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Gui/SkinFiles.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/CrywolfRig.h"
#include "support/GuiParity.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// The example skin's Crywolf: the defense's state, its end's notice, the results and the altar's contract. The buttons
// are where the game clicks, no text leaves its place or is over another at any size of the window and of the
// interface, and what is over the world leaves the hero's head free.
namespace Client::GameGui
{
namespace
{
using Events::Crywolf::CrywolfContractView;
using Events::Crywolf::CrywolfLayer;
using Events::Crywolf::CrywolfView;
using Tests::CrywolfRig;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr std::array<Core::PixelSize, 4> Screens{{Xga, {1280, 720}, FullHd, {2560, 1440}}};
constexpr std::array<int, 4> Percents{75, 100, 150, 200};
constexpr float BarTop = 432.0f;
// The hero's head at 16:9, where it is highest on this canvas.
constexpr float HeadTop = 85.0f;
constexpr Box Results{202.0f, 100.0f, 438.0f, 296.0f};
constexpr Box Contract{205.0f, 200.0f, 435.0f, 308.0f};
// Between the contract's title and its buttons.
constexpr Box ContractSays{205.0f, 224.0f, 435.0f, 278.0f};

std::string Longer(const std::string& text)
{
    return text.empty() ? text : text + " " + text.substr(0, text.size() * 2 / 5);
}

CrywolfView TheResults(std::string_view result)
{
    constexpr std::array<std::string_view, 5> Names{"Ceibo", "Tala", "Ombu", "Jacaranda1", "Timbo"};
    constexpr std::array<std::string_view, 5> Classes{"Dark Knight", "Dark Wizard", "Fairy Elf", "Magic Gladiator",
                                                      "Dark Lord"};
    CrywolfView view;
    view.resultsShown = true;
    // The installation has the first two and not the others.
    view.headers = {"rango ", "carácter ", "", ""};
    for (std::size_t place = 0; place < Names.size(); ++place)
        view.places.push_back({.top = 175 + 15 * static_cast<int>(place),
                               .place = std::format("{}", place + 1),
                               .name = std::string(Names[place]),
                               .className = std::string(Classes[place]),
                               .points = "1234567"});
    view.result = result;
    view.lines = {"Los héroes defendieron la estatua del lobo", "Balgass y su ejército se retiran"};
    view.resultButton = "normal";
    return view;
}

CrywolfView TheNotice(bool won)
{
    CrywolfView view;
    view.noticeShown = true;
    view.banner = won ? 11 : 10;
    view.bannerLeft = 150.0f;
    view.bannerAlpha = 0.5f;
    view.rankLeft = 250;
    view.rankArrived = true;
    view.rank = 2;
    view.digits = {9, 8, 7, 6, 5, 4, 3, 2, 1};
    return view;
}

CrywolfView TheDefense()
{
    CrywolfView view;
    view.defense = true;
    view.altars = {"altar-2", "altar-1", "contratado-1", "contratado", ""};
    view.counted = true;
    view.monsters = 18;
    view.bossShown = true;
    view.bossWidth = 34.0f;
    view.minutes = 27;
    view.seconds = 5;
    view.lightWidth = 44.5f;
    return view;
}

CrywolfContractView TheContract(std::string_view kind)
{
    CrywolfContractView view;
    view.kind = kind;
    view.buttons = {"normal", "normal"};
    view.lines = {"Para hacer el contrato con el altar tenés que ser un elfo de nivel 260 o más.",
                  "¿Querés hacer el contrato?"};
    view.lineTops = {227, 238};
    return view;
}

class ExampleCrywolfTest : public ::testing::Test
{
protected:
    [[nodiscard]] DrawnWindow Draw(CrywolfRig& rig, const CrywolfView& view) const
    {
        rig.documents.list.ClearCommands();
        EXPECT_TRUE(rig.Show(CrywolfLayer::Interface, {.state = &view}));
        return ReadTheList(rig.documents, rig.Canvas(), {}, m_art);
    }
    [[nodiscard]] DrawnWindow Draw(CrywolfRig& rig, const CrywolfContractView& view) const
    {
        rig.documents.list.ClearCommands();
        EXPECT_TRUE(rig.Show(CrywolfLayer::Contract, {.contract = &view}));
        return ReadTheList(rig.documents, rig.Canvas(), {}, m_art);
    }

    std::vector<Data::Textures::Texture> m_art = ExampleArt();
};

Box BoxOf(const std::optional<Ui::Rect>& rect)
{
    EXPECT_TRUE(rect.has_value());
    const Ui::Rect zone = rect.value_or(Ui::Rect{});
    return {static_cast<float>(zone.x), static_cast<float>(zone.y), static_cast<float>(zone.x + zone.width),
            static_cast<float>(zone.y + zone.height)};
}

bool HasArtOn(const DrawnWindow& drawn, const Box& zone)
{
    return std::ranges::any_of(drawn.art,
                               [&zone](const DrawnPiece& piece) { return AreNear(piece.box, zone, HalfAPixel); });
}

std::vector<float> WidthsOf(const std::vector<DrawnPiece>& texts)
{
    std::vector<float> widths;
    std::ranges::transform(texts, std::back_inserter(widths), [](const DrawnPiece& text) { return text.box.Width(); });
    return widths;
}

void ExpectTextsInside(const DrawnWindow& drawn, const Box& place)
{
    for (const DrawnPiece& text : drawn.texts)
        EXPECT_TRUE(IsInside(text.seen, place, 0.0f)) << ::testing::PrintToString(text.seen);
}

TEST_F(ExampleCrywolfTest, EachDocumentIsTheExamplesAlone)
{
    constexpr std::array<std::string_view, 2> Documents{"crywolf", "crywolf-contrato"};
    CrywolfRig rig(Xga, nullptr, std::string(Example));
    ASSERT_NE(rig.windows, nullptr);
    for (const CrywolfView& view : {TheResults("ganado"), TheNotice(true), TheDefense(), CrywolfView{}})
        static_cast<void>(Draw(rig, view));
    for (const std::string_view kind : {"pregunta", "aviso"})
        static_cast<void>(Draw(rig, TheContract(kind)));
    Tests::ExpectNoWarning(rig.documents.sink);
    ExpectTheExamplesOwnFiles(*rig.documents.host, Documents);
}

// Each button is over its zone, inside its window, with its name in it, and apart from the other.
TEST_F(ExampleCrywolfTest, TheButtonsAreWhereTheGameClicks)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        CrywolfRig rig(screen, nullptr, std::string(Example));
        const DrawnWindow results = Draw(rig, TheResults("ganado"));
        const Box confirm = BoxOf(rig.windows->Zone(CrywolfLayer::Interface, Events::Crywolf::ConfirmZone, -1));
        EXPECT_TRUE(IsInside(confirm, Results, -5.0f));
        EXPECT_TRUE(HasArtOn(results, confirm));
        EXPECT_EQ(TextsIn(results, confirm).size(), 1u);

        const DrawnWindow question = Draw(rig, TheContract("pregunta"));
        const std::array<Box, 2> buttons{
            BoxOf(rig.windows->Zone(CrywolfLayer::Contract, Events::Crywolf::AcceptZone, -1)),
            BoxOf(rig.windows->Zone(CrywolfLayer::Contract, Events::Crywolf::RefuseZone, -1))};
        ExpectApartInside(buttons, Contract);
        for (const Box& button : buttons)
        {
            EXPECT_TRUE(HasArtOn(question, button));
            EXPECT_EQ(TextsIn(question, button).size(), 1u);
        }
        const DrawnWindow notice = Draw(rig, TheContract("aviso"));
        const Box ok = BoxOf(rig.windows->Zone(CrywolfLayer::Contract, Events::Crywolf::ConfirmZone, -1));
        EXPECT_TRUE(IsInside(ok, Contract, -5.0f));
        EXPECT_TRUE(HasArtOn(notice, ok));
    }
}

TEST_F(ExampleCrywolfTest, TheTextsAreWhole)
{
    for (const Core::PixelSize screen : Screens)
    {
        for (const int percent : Percents)
        {
            SCOPED_TRACE(std::format("{} at {} %", screen.width, percent));
            const Tests::ScopedInterfaceScale scale(percent);
            CrywolfRig rig(screen, nullptr, std::string(Example));
            CrywolfView results = TheResults("ganado");
            CrywolfContractView contract = TheContract("pregunta");
            for (const bool longer : {false, true})
            {
                if (longer)
                {
                    results.lines = {Longer(results.lines[0]), Longer(results.lines[1])};
                    contract.lines = {Longer(contract.lines[0]), Longer(contract.lines[1])};
                }
                const DrawnWindow board = Draw(rig, results);
                ExpectTextsInside(board,
                                  {Results.left + 5.0f, Results.top + 2.0f, Results.right - 5.0f, Results.bottom});
                ExpectTextsApart(board);
                const DrawnWindow question = Draw(rig, contract);
                ExpectTextsInside(question,
                                  {Contract.left + 5.0f, Contract.top + 4.0f, Contract.right - 5.0f, Contract.bottom});
                ExpectTextsApart(question);
            }
            Tests::ExpectNoWarning(rig.documents.sink);
        }
    }
}

// The example's files with a crywolf.rml that only has a mark, as far to the right as the rank's letter says.
class RankLetterFiles final : public Gui::ISkinFiles
{
public:
    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        constexpr std::string_view Mark = R"(<rml><head><style>
body { width: 640dp; height: 480dp; pointer-events: none; }
div { position: absolute; top: 0dp; width: 8dp; height: 8dp; background-color: #ff0000; }
</style></head><body data-model="crywolf"><div data-style-left="(rankLetter == 'D' ? 10 : (rankLetter == 'C' ? 20 :
(rankLetter == 'B' ? 30 : (rankLetter == 'A' ? 40 : (rankLetter == 'S' ? 50 : 0))))) + 'dp'"></div></body></rml>)";
        return path.ends_with("/crywolf.rml") ? std::string(Mark) : m_files.Read(path);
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
    Gui::FolderSkinFiles m_files{InterfaceRoot()};
};

// The pictures of the ranks (0x6d2 to 0x6d6) are D, C, B, A and S, the best.
TEST_F(ExampleCrywolfTest, TheRanksLetterIsItsPictures)
{
    const RankLetterFiles files;
    CrywolfRig rig(FullHd, &files, std::string(Example));
    constexpr std::array<int, 7> Lefts{0, 10, 20, 30, 40, 50, 0};
    for (std::size_t at = 0; at < Lefts.size(); ++at)
    {
        CrywolfView view = TheNotice(true);
        view.rank = static_cast<int>(at) - 1;
        SCOPED_TRACE(view.rank);
        const DrawnWindow drawn = Draw(rig, view);
        ASSERT_EQ(drawn.flats.size(), 1u);
        EXPECT_NEAR(drawn.flats[0].box.left, static_cast<float>(Lefts[at]), 1.0f);
    }
}

// The notice is over the hero's head and over the map's name (which is under it), and says what the game's pictures
// say: the experience is its nine digits.
TEST_F(ExampleCrywolfTest, TheNoticeIsOverTheHeroAndSaysTheRank)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        CrywolfRig rig(screen, nullptr, std::string(Example));
        glm::vec4 before{0.0f};
        for (const bool won : {true, false})
        {
            CrywolfView view = TheNotice(won);
            const DrawnWindow drawn = Draw(rig, view);
            ExpectTextsInside(drawn, {130.0f, 25.0f, 510.0f, HeadTop});
            const bool hasTheDigits =
                std::ranges::any_of(drawn.texts, [](const DrawnPiece& text)
                                    { return text.glyphs == std::string_view("123,456,789").size(); });
            EXPECT_TRUE(hasTheDigits);
            ASSERT_GT(drawn.texts.size(), 1u);

            const std::size_t whole = drawn.texts.size();
            view.rankArrived = false;
            const DrawnWindow waiting = Draw(rig, view);
            EXPECT_LT(waiting.texts.size(), whole) << "the rank arrives later";
            // The first is the word's shadow.
            const glm::vec4 fate = drawn.texts[1].color;
            EXPECT_NE(fate, before) << "a win and a loss are of two colors";
            before = fate;
        }
        // It slides with the game's banner.
        CrywolfView view = TheNotice(true);
        const float rests = Draw(rig, view).texts[0].box.left;
        view.bannerLeft = 50.0f;
        EXPECT_NEAR(Draw(rig, view).texts[0].box.left, rests - 100.0f, 1.0f);
    }
}

// The state is at the world's left, in one plate; the clock on the bar's edge.
TEST_F(ExampleCrywolfTest, TheDefenseIsAtTheEdges)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        CrywolfRig rig(screen, nullptr, std::string(Example));
        CrywolfView view = TheDefense();
        const DrawnWindow drawn = Draw(rig, view);
        const Box state{4.0f, 28.0f, 122.0f, 126.0f};
        const Box clock{290.0f, 414.0f, 350.0f, BarTop + 1.5f};
        for (const DrawnPiece& text : drawn.texts)
            EXPECT_TRUE(IsInside(text.seen, state, 0.0f) || IsInside(text.seen, clock, 0.0f))
                << ::testing::PrintToString(text.seen);
        ExpectTextsApart(drawn);
        EXPECT_EQ(TextsIn(drawn, clock).size(), 3u);

        // The two bars are as long as the game's, out of 102: half the statue's life and half of Balgass's.
        std::vector<float> bars;
        for (const DrawnPiece& piece : drawn.art)
        {
            if (piece.box.Height() < 4.0f && IsInside(piece.box, state, 0.0f))
                bars.push_back(piece.box.Width());
        }
        ASSERT_EQ(bars.size(), 2u);
        EXPECT_NEAR(bars[0], 49.75f, HalfAPixel);
        EXPECT_NEAR(bars[1], 49.75f, HalfAPixel);

        view.count = "Dark Elf : 18";
        view.boss = "Balgass";
        ExpectTextsApart(Draw(rig, view));
        view.bossShown = false;
        EXPECT_LT(Draw(rig, view).texts.size(), drawn.texts.size());
    }
}

// The five kinds of altar are told apart by their colour and their number.
TEST_F(ExampleCrywolfTest, EachKindOfAltarLooksItsOwn)
{
    CrywolfRig rig(FullHd, nullptr, std::string(Example));
    struct Look
    {
        std::string_view kind;
        std::size_t numbers;
    };
    constexpr std::array<Look, 6> Kinds{
        {{"", 0}, {"altar-1", 1}, {"altar-2", 1}, {"contratado-1", 1}, {"contratado-2", 1}, {"contratado", 0}}};
    std::vector<glm::vec4> colors;
    for (const Look& look : Kinds)
    {
        SCOPED_TRACE(look.kind);
        CrywolfView view = TheDefense();
        view.altars = {};
        view.altars[0] = look.kind;
        const DrawnWindow drawn = Draw(rig, view);
        const Box altar{10.0f, 34.0f, 30.0f, 55.0f};
        EXPECT_EQ(TextsIn(drawn, altar).size(), look.numbers);
        const auto disc = std::ranges::find_if(drawn.flats, [&altar](const DrawnPiece& piece)
                                               { return IsInside(piece.box, altar, HalfAPixel); });
        ASSERT_NE(disc, drawn.flats.end());
        if (std::ranges::find(colors, disc->color) == colors.end())
            colors.push_back(disc->color);
    }
    EXPECT_EQ(colors.size(), 3u) << "lost, free and held";
}

// The tips are over the hero's head, one under another; an installation without them has no empty plate.
TEST_F(ExampleCrywolfTest, TheTipsAreOverTheHero)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        CrywolfRig rig(screen, nullptr, std::string(Example));
        CrywolfView view = TheDefense();
        const std::size_t without = Draw(rig, view).texts.size();
        view.tips = {"", "", "", ""};
        EXPECT_EQ(Draw(rig, view).texts.size(), without);
        view.tips = {"Consejo de Crywolf", "El altar pide un elfo que haga el contrato",
                     "El elfo del contrato no puede moverse del altar", "Protegé a los elfos hasta que llegue Balgass"};
        const DrawnWindow drawn = Draw(rig, view);
        ASSERT_EQ(drawn.texts.size(), without + 4);
        const std::vector<DrawnPiece> tips = TextsIn(drawn, {155.0f, 27.0f, 485.0f, HeadTop});
        ASSERT_EQ(tips.size(), 4u);
        ExpectTextsApart(drawn);
    }
}

// An installation can have none of Crywolf's texts: the results are only as tall as their five, and the contract asks
// in the skin's words.
TEST_F(ExampleCrywolfTest, WithoutTheGamesTextsNothingIsEmpty)
{
    CrywolfRig rig(FullHd, nullptr, std::string(Example));
    CrywolfView results = TheResults("perdido");
    const DrawnWindow whole = Draw(rig, results);
    const Box confirm = BoxOf(rig.windows->Zone(CrywolfLayer::Interface, Events::Crywolf::ConfirmZone, -1));
    results.lines = {};
    const DrawnWindow shorter = Draw(rig, results);
    const Box risen = BoxOf(rig.windows->Zone(CrywolfLayer::Interface, Events::Crywolf::ConfirmZone, -1));
    EXPECT_LE(risen.top, confirm.top - 30.0f);
    EXPECT_TRUE(HasArtOn(shorter, risen));
    ExpectTextsApart(shorter);

    CrywolfContractView question = TheContract("pregunta");
    question.lines = {};
    const DrawnWindow asked = Draw(rig, question);
    EXPECT_FALSE(TextsIn(asked, ContractSays).empty());
    ExpectTextsApart(asked);
}

// Each answer of the contract has words of its own, whole at any size, and the game's text wins where it is there.
TEST_F(ExampleCrywolfTest, EachAnswerSaysWhatHappened)
{
    // Text.bmd's: the No, signed, with a mount, an altar taken and one spent, and failed under level 350 and from it.
    constexpr std::array<int, 7> Answers{1952, 1953, 1956, 2002, 2003, 2004, 2008};
    for (const Core::PixelSize screen : Screens)
    {
        for (const int percent : Percents)
        {
            const Tests::ScopedInterfaceScale scale(percent);
            CrywolfRig rig(screen, nullptr, std::string(Example));
            std::set<std::vector<float>> said;
            for (const int answer : Answers)
            {
                SCOPED_TRACE(std::format("{} on {} at {} %", answer, screen.width, percent));
                CrywolfContractView contract = TheContract("aviso");
                contract.textNumber = answer;
                contract.lines = {};
                const DrawnWindow own = Draw(rig, contract);
                EXPECT_FALSE(TextsIn(own, ContractSays).empty());
                ExpectTextsInside(own, Contract);
                ExpectTextsApart(own);
                said.insert(WidthsOf(TextsIn(own, ContractSays)));

                contract.lines = {"Texto", ""};
                const std::vector<DrawnPiece> games = TextsIn(Draw(rig, contract), ContractSays);
                ASSERT_EQ(games.size(), 1u);
                EXPECT_EQ(games[0].glyphs, std::string_view("Texto").size());
            }
            EXPECT_EQ(said.size(), Answers.size()) << "two answers say the same";
        }
    }
}

// Every recorded state of the two pieces shows on the skin without a warning.
TEST_F(ExampleCrywolfTest, EachRecordedStateShows)
{
    const std::vector<Tests::ShownCrywolf> states = Tests::ShownCrywolfViews(Xga);
    CrywolfRig rig(Xga, nullptr, std::string(Example));
    for (const Tests::ShownCrywolf& state : states)
    {
        SCOPED_TRACE(state.name);
        rig.documents.list.ClearCommands();
        ASSERT_TRUE(Tests::Show(rig, state));
        Tests::ExpectNoWarning(rig.documents.sink);
        ASSERT_FALSE(HasFailure());
    }
}
} // namespace
} // namespace Client::GameGui

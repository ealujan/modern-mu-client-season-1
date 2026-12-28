#include "Render/SpriteVertex.h"
#include "Render/BlendMode.h"
#include "Events/EventNoticeView.h"
#include "support/NoticeScenes.h"

#include "Core/PixelSize.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Events/EventsState.h"
#include "Kernel/WorldState.h"
#include "Social/DuelView.h"
#include "Tables/ItemCode.h"
#include "Ui/Dialogs.h"
#include "Render/ScreenLayout.h"
#include "Ui/FriendWindows.h"
#include "Ui/OldWindowRuntime.h"
#include "Ui/OldWindows.h"
#include "support/LetterMeasure.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Tables/ModelSlot.h"
#include "support/EventMaps.h"
#include "support/GuiScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <string_view>
#include <utility>
#include <vector>
#include <iterator>

// Crywolf's interface and contract and the event notices, recorded before anything moved (events Task 16): each
// piece's quads, hand-offs and what it leaves, the real frames' and the presses with what they send (data/notices/).
namespace
{
using Client::Tests::BatchHandOff;
using Client::Tests::DrawnVertex;
using Client::Tests::Gesture;
using Client::Tests::NoticeDrawn;
using Client::Tests::NoticePiece;
using Client::Tests::NoticeScene;
using Client::Tests::NoticeState;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
namespace Packets = Client::Tests::Packets;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "notices" / name;
}

struct Records
{
    std::vector<RecordedCase> handOffs;
    std::vector<std::string> after;
};

const NoticeState& StateNamed(std::string_view name)
{
    for (const NoticeState& state : Client::Tests::NoticeStates())
    {
        if (state.name == name)
            return state;
    }
    ADD_FAILURE() << "no state " << name;
    return Client::Tests::NoticeStates().front();
}

// The recording was made by the ported drawing and is not written again: these compare with it.
class NoticeRecordingTest : public NoticeScene
{
protected:
    // Every state of the named piece and size.
    void PlayTheStates(NoticePiece piece, Records& records)
    {
        for (const NoticeState& state : Client::Tests::NoticeStates())
        {
            if (state.piece != piece)
                continue;
            for (const Client::Core::PixelSize screen : Screens)
            {
                SCOPED_TRACE(state.name);
                state.open(*this);
                ASSERT_FALSE(HasFailure()) << state.name;
                const NoticeDrawn drawn = DrawThePiece(piece, screen);
                const std::string name = state.name;
                // Every piece is a document's (tests/gui/test_season1_notices.cpp, test_season1_crywolf.cpp).
                EXPECT_TRUE(drawn.vertices.empty()) << "it left quads in the batch";
                records.handOffs.push_back({.name = "in " + name, .screen = screen, .handOff = drawn.in});
                records.handOffs.push_back({.name = "out " + name, .screen = screen, .handOff = drawn.out});
                if (drawn.next)
                    records.handOffs.push_back({.name = "next " + name, .screen = screen, .handOff = *drawn.next});
                records.handOffs.push_back({.name = "seeded " + name, .screen = screen, .handOff = drawn.seededOut});
                records.after.push_back(std::format("{} {}x{} {}", name, screen.width, screen.height, drawn.after));
                records.after.push_back(
                    std::format("{} {}x{} seeded dc[{}]", name, screen.width, screen.height, drawn.seededDc));
            }
        }
    }

    // The piece's part of the recording.
    void ExpectTheRecorded(NoticePiece piece)
    {
        Records records;
        PlayTheStates(piece, records);
        const auto ofThePiece = [piece](std::string_view name)
        {
            for (const std::string_view prefix : {"in ", "out ", "next ", "seeded "})
            {
                if (name.starts_with(prefix))
                    name.remove_prefix(prefix.size());
            }
            if (name.starts_with("before frame") || name.starts_with("after frame"))
                return false;
            const std::string_view first = name.substr(0, name.find(' '));
            return std::ranges::any_of(Client::Tests::NoticeStates(), [piece, first](const NoticeState& state)
                                       { return state.piece == piece && state.name == first; });
        };
        for (const std::string& differ :
             Client::Tests::DifferencesFromTheRecorded(DataOf("handoff.txt"), records.handOffs, ofThePiece))
            ADD_FAILURE() << differ;
        if (piece == NoticePiece::Crywolf || piece == NoticePiece::Contract)
        {
            // Their texts are the documents' (gui/test_season1_crywolf.cpp): the rest of each line stays.
            ExpectTheRecordedAfterUpToTheTexts(records.after);
            return;
        }
        for (const std::string& differ :
             Client::Tests::DifferencesFromTheRecorded(DataOf("after.txt"), records.after, ofThePiece))
            ADD_FAILURE() << differ;
    }

    static void ExpectTheRecordedAfterUpToTheTexts(const std::vector<std::string>& after)
    {
        const std::vector<std::string> recorded = Client::Tests::ReadLines(DataOf("after.txt"));
        for (const std::string& line : after)
        {
            const std::string kept = line.substr(0, line.find(" texts["));
            EXPECT_TRUE(std::ranges::any_of(recorded, [&kept](const std::string& one)
                                            { return one.substr(0, one.find(" texts[")) == kept; }))
                << kept;
        }
    }
};

TEST_F(NoticeRecordingTest, TheRecordedCountdownsAndPointsAreTodays)
{
    ExpectTheRecorded(NoticePiece::EventObject);
}

TEST_F(NoticeRecordingTest, TheRecordedEventTimesAndOutcomesAreTodays)
{
    ExpectTheRecorded(NoticePiece::Time);
}

TEST_F(NoticeRecordingTest, TheRecordedCrywolfIsTodays)
{
    ExpectTheRecorded(NoticePiece::Crywolf);
}

TEST_F(NoticeRecordingTest, TheRecordedContractIsTodays)
{
    ExpectTheRecorded(NoticePiece::Contract);
}

// ---- what the pieces find ---------------------------------------------------------------------------------------

std::string TintOf(const Client::Render::Color& color)
{
    return std::format("{} {} {} {}", color.red, color.green, color.blue, color.alpha);
}

std::string BlendWordOf(Client::Render::BlendMode blend)
{
    return blend == Client::Render::BlendMode::Opaque ? "opaque" : "alpha";
}

// The color and the blend of the real frame's event time (0x5a7eb0) and contract (0x436240), which set neither, are the
// ones the recorded frames had when each started.
class NoticePaintTest : public NoticeRecordingTest
{
protected:
    struct Shown
    {
        std::string tint;
        std::string blend;
    };

    [[nodiscard]] std::optional<Shown> InTheFrame(const NoticeState& state, Client::Core::PixelSize screen)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        state.open(*this);
        Client::Events::EventsState& events = MutableWorld().States().events;
        const Client::Events::NoticePorts* const notices = events.noticePorts;
        const Client::Events::Crywolf::CrywolfPorts* const crywolf = events.crywolfPorts;
        std::optional<Shown> shown;
        const Client::Events::NoticePorts time{
            .show = [&shown, notices](Client::Events::NoticeLayer layer, const Client::Events::NoticeViews& views)
            {
                if (views.time != nullptr)
                    shown = Shown{.tint = views.time->tint, .blend = views.time->blend};
                notices->show(layer, views);
            }};
        const Client::Events::Crywolf::CrywolfPorts contract{
            .show = [&shown, crywolf](Client::Events::Crywolf::CrywolfLayer layer,
                                      const Client::Events::Crywolf::CrywolfViews& views)
            {
                if (views.contract != nullptr)
                    shown = Shown{.tint = views.contract->tint, .blend = views.contract->blend};
                return crywolf->show(layer, views);
            }};
        if (state.piece == NoticePiece::Time)
            events.noticePorts = &time;
        else
            events.crywolfPorts = &contract;
        Run("real-frame");
        events.noticePorts = notices;
        events.crywolfPorts = crywolf;
        return shown;
    }
};

TEST_F(NoticePaintTest, TheEventTimeAndTheContractDrawInTheRecordedPaint)
{
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("handoff.txt"));
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    std::size_t compared = 0;
    for (const Client::Core::PixelSize screen : Screens)
    {
        for (const NoticeState& state : Client::Tests::NoticeStates())
        {
            if (state.piece != NoticePiece::Time && state.piece != NoticePiece::Contract)
                continue;
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const auto in = std::ranges::find_if(recorded, [&state, screen](const RecordedCase& one)
                                                 { return one.name == "in " + state.name && one.screen == screen; });
            ASSERT_NE(in, recorded.end());
            const std::optional<Shown> shown = InTheFrame(state, screen);
            ASSERT_FALSE(HasFatalFailure());
            const auto drawn =
                std::ranges::find_if(quads, [root = Client::Tests::RootOf(state.name), screen](const RecordedCase& one)
                                     { return one.name == root && one.screen == screen; });
            ASSERT_NE(drawn, quads.end());
            ASSERT_EQ(shown.has_value(), !drawn->vertices.empty());
            if (!shown.has_value())
                continue;
            EXPECT_EQ(shown->tint, TintOf(in->handOff.color));
            EXPECT_EQ(shown->blend, BlendWordOf(in->handOff.blend));
            ++compared;
        }
    }
    EXPECT_GT(compared, 0u);
}

// ---- the real frames --------------------------------------------------------------------------------------------

// The texts of a recorded line's "texts[..]": each "<mode><font>:<hex>", between semicolons.
std::vector<std::string> TextsIn(const std::string& after)
{
    constexpr std::string_view Label = " texts[";
    std::vector<std::string> texts;
    const std::size_t at = after.find(Label);
    if (at == std::string::npos)
        return texts;
    const std::size_t first = at + Label.size();
    std::string_view rest = std::string_view(after).substr(first, after.rfind(']') - first);
    while (!rest.empty())
    {
        const std::size_t next = rest.find(';');
        const std::string_view one = rest.substr(0, next);
        std::string text;
        for (std::size_t byte = one.find(':') + 1; byte + 1 < one.size(); byte += 2)
        {
            unsigned value = 0;
            std::from_chars(one.data() + byte, one.data() + byte + 2, value, 16);
            text.push_back(static_cast<char>(value));
        }
        texts.push_back(std::move(text));
        rest.remove_prefix(next == std::string_view::npos ? rest.size() : next + 1);
    }
    return texts;
}

// Crywolf's pieces, read where the real frame asks its documents to draw.
constexpr std::array<std::string_view, 7> DocumentFrames{"crywolf-estado",
                                                         "crywolf-jefe-vida-50",
                                                         "crywolf-aviso-exito-llegado",
                                                         "crywolf-resultado-ganado-5",
                                                         "crywolf-resultado-con-el-estado",
                                                         "contrato-pregunta",
                                                         "contrato-aviso-rechazado"};
// The texts' pieces, read where the duel's score of stage 14 is shown, with stages 12 and 13 idle.
constexpr std::array<std::string_view, 4> TextFrames{"cuenta-01-0s", "cuenta-04-0s", "puntos-sangre-0-meta-100-14min",
                                                     "puntos-caos-46-de-47"};

class NoticeFrameTest : public NoticeRecordingTest
{
protected:
    // The GUI draws of the last frames whose texts hold `text`, by their place in m_guiPoints.
    [[nodiscard]] std::vector<std::size_t> PointsWith(const std::string& text) const
    {
        std::vector<std::size_t> points;
        for (std::size_t at = 0; at < m_guiPoints.size(); ++at)
        {
            if (std::ranges::any_of(m_guiPoints[at].texts, [&text](const std::string& drawn)
                                    { return drawn.find(Client::Tests::Escaped(text)) != std::string::npos; }))
                points.push_back(at);
        }
        return points;
    }

    static RecordedCase RecordedQuadsOf(std::string_view name, Client::Core::PixelSize screen)
    {
        const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
        const std::string root = Client::Tests::RootOf(std::string(name));
        const auto found = std::ranges::find_if(quads, [&root, screen](const RecordedCase& one)
                                                { return one.name == root && one.screen == screen; });
        return found == quads.end() ? RecordedCase{} : *found;
    }

    static BatchHandOff HandOffNamed(const std::vector<RecordedCase>& cases, std::string_view name,
                                     Client::Core::PixelSize screen)
    {
        const auto found = std::ranges::find_if(cases, [name, screen](const RecordedCase& one)
                                                { return one.name == name && one.screen == screen; });
        EXPECT_NE(found, cases.end()) << name;
        return found == cases.end() ? BatchHandOff{} : found->handOff;
    }

    // The real friends window (0x491080).
    void OpenTheFriends()
    {
        const Client::Tests::LetterMeasure letters;
        const Client::Ui::OldWindowTexts texts{.notice = "Aviso", .question = "Pregunta", .yes = "Si", .no = "No"};
        const Client::Ui::OldWindowMeasure measure{
            .measure = letters, .dcFont = Client::Render::Text::FontKind::Normal, .screen = {640, 480}};
        const Client::Ui::OldWindowStepView view{.texts = &texts, .measure = &measure};
        const auto opened = Client::Ui::OpenTheFriendsWindow(MutableWorld().OldWindows(), Client::Ui::FriendsWindowX,
                                                             Client::Ui::FriendsWindowY,
                                                             Client::Ui::OldWindowGlobalsOf(MutableWorld()), view);
        ASSERT_TRUE(opened.HasValue()) << opened.Error();
    }

    void PlayADocumentFrame(std::string_view name, Client::Core::PixelSize screen,
                            const std::vector<RecordedCase>& recorded)
    {
        using Client::Events::Crywolf::CrywolfLayer;
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        const NoticeState& state = StateNamed(name);
        const CrywolfLayer own =
            state.piece == NoticePiece::Contract ? CrywolfLayer::Contract : CrywolfLayer::Interface;
        const std::string label = "out " + std::string(name);
        const auto expected = std::ranges::find_if(recorded, [&label, screen](const RecordedCase& one)
                                                   { return one.name == label && one.screen == screen; });
        ASSERT_NE(expected, recorded.end()) << label;
        state.open(*this);
        auto& events = MutableWorld().States().events;
        const Client::Events::Crywolf::CrywolfPorts* real = events.crywolfPorts;
        ASSERT_NE(real, nullptr);
        std::optional<BatchHandOff> out;
        const Client::Events::Crywolf::CrywolfPorts seam{
            .show = [this, &out, real, own](CrywolfLayer layer, const Client::Events::Crywolf::CrywolfViews& views)
            {
                if (layer == own)
                    out = Client::Tests::HandOffOf(m_target.Sprites());
                return real->show(layer, views);
            }};
        events.crywolfPorts = &seam;
        Run("real-frame");
        events.crywolfPorts = real;
        ASSERT_TRUE(out.has_value()) << name;
        EXPECT_EQ(*out, expected->handOff) << name;
    }

    // A real frame, with the batch read where the piece's notice is shown.
    std::string PlayTheNoticeFrame(const Client::Render::SpriteBatch* const& batch, std::optional<BatchHandOff>& at)
    {
        const Client::Events::NoticePorts* const own = MutableWorld().States().events.noticePorts;
        Client::Events::NoticePorts read;
        read.show = [&](Client::Events::NoticeLayer layer, const Client::Events::NoticeViews& views)
        {
            if (batch != nullptr)
                at = Client::Tests::HandOffOf(*batch);
            if (own != nullptr && own->show)
                own->show(layer, views);
        };
        MutableWorld().States().events.noticePorts = &read;
        std::string line = FrameLine("real-frame");
        MutableWorld().States().events.noticePorts = own;
        return line;
    }

    // The war's outcome in a real frame: its port gets the recorded batch.
    void PlayTheOutcomeFrame(Client::Core::PixelSize screen)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        const NoticeState& state = StateNamed("guerra-gana-el-primero");
        state.open(*this);
        const NoticeDrawn drawn = DrawThePiece(state.piece, screen);
        state.open(*this);
        const Client::Render::SpriteBatch* batch = nullptr;
        m_target.onFlush = [&batch](const Client::Render::SpriteBatch& flushed) { batch = &flushed; };
        Run("learn-the-batch");
        state.open(*this);
        std::optional<BatchHandOff> in;
        static_cast<void>(PlayTheNoticeFrame(batch, in));
        m_target.onFlush = nullptr;
        ASSERT_TRUE(in.has_value()) << "the frame shows no outcome";
        EXPECT_EQ(*in, drawn.in);
    }

    // A real frame read where the duel's score is shown: what stage 11 leaves, the same the recording's HUD reads.
    void PlayATextFrame(std::string_view name, Client::Core::PixelSize screen)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        const NoticeState& state = StateNamed(name);
        state.open(*this);
        const NoticeDrawn drawn = DrawThePiece(state.piece, screen);
        state.open(*this);
        const Client::Render::SpriteBatch* batch = nullptr;
        m_target.onFlush = [&batch](const Client::Render::SpriteBatch& flushed) { batch = &flushed; };
        Run("learn-the-batch");
        state.open(*this);
        std::optional<BatchHandOff> out;
        auto& ports = MutableWorld().States().social.duelPorts;
        const auto saved = ports.show;
        ports.show = [&](Client::Social::DuelLayer layer, const Client::Social::DuelView& view)
        {
            if (saved)
                saved(layer, view);
            if (layer == Client::Social::DuelLayer::Score && batch != nullptr)
                out = Client::Tests::HandOffOf(*batch);
        };
        std::optional<BatchHandOff> in;
        const std::string line = PlayTheNoticeFrame(batch, in);
        ports.show = saved;
        m_target.onFlush = nullptr;
        ASSERT_TRUE(in.has_value()) << name << ": stage 11 shows nothing";
        EXPECT_EQ(*in, drawn.in) << name;
        ASSERT_TRUE(out.has_value()) << name;
        EXPECT_EQ(*out, drawn.out) << name;
        const std::vector<std::string> texts = TextsIn(drawn.after);
        ASSERT_FALSE(texts.empty()) << name;
        for (const std::string& text : texts)
        {
            // The match's time ends in the world clock's hundredths, which the real frame runs itself.
            const std::size_t clock = text.rfind(':');
            const std::string expected = clock == std::string::npos ? Client::Tests::Escaped(text) + "|"
                                                                    : Client::Tests::Escaped(text.substr(0, clock + 1));
            EXPECT_NE(line.find(expected), std::string::npos) << name << ": the frame did not draw " << expected;
        }
    }
};

TEST_F(NoticeFrameTest, TheRealFramesHandOverTheRecordedBatches)
{
    for (const Client::Core::PixelSize screen : Screens)
    {
        ASSERT_NO_FATAL_FAILURE(PlayTheOutcomeFrame(screen));
        for (const std::string_view name : TextFrames)
        {
            SCOPED_TRACE(name);
            ASSERT_NO_FATAL_FAILURE(PlayATextFrame(name, screen));
        }
    }
}

// The batch when a real frame asks Crywolf's documents to draw: what the piece leaves, as recorded.
TEST_F(NoticeFrameTest, TheRealFramesGiveCrywolfsDocumentsTheRecordedBatch)
{
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("handoff.txt"));
    for (const Client::Core::PixelSize screen : Screens)
    {
        for (const std::string_view name : DocumentFrames)
        {
            SCOPED_TRACE(name);
            ASSERT_NO_FATAL_FAILURE(PlayADocumentFrame(name, screen, recorded));
        }
    }
}

// The countdown is on the left of a wide screen, where the recording's drawing put it.
TEST_F(NoticeFrameTest, TheCountdownStaysOnTheLeftOnAWideScreen)
{
    constexpr Client::Core::PixelSize Wide{1920, 1080};
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Wide);
    ASSERT_NE(layout.Transform(Client::Render::Canvas::Left).X(10.0f),
              layout.Transform(Client::Render::Canvas::Hud).X(10.0f));
    m_target.SetScreen(Wide);
    m_gui->Resize(Wide);
    const NoticeState& state = StateNamed("cuenta-01-0s");
    state.open(*this);
    const std::vector<std::string> texts = TextsIn(DrawThePiece(state.piece, Wide).after);
    ASSERT_FALSE(texts.empty());
    state.open(*this);
    m_guiPoints.clear();
    Run("drawn");
    const std::vector<std::size_t> points = PointsWith(texts.front());
    ASSERT_EQ(points.size(), 1u);
    const RecordedCase recorded = RecordedQuadsOf("cuenta-01-0s", Wide);
    ASSERT_FALSE(recorded.vertices.empty());
    EXPECT_EQ(std::bit_cast<std::uint32_t>(m_guiPoints[points.front()].firstX), recorded.vertices.front().bits[0]);
}

// The event time and the outcome: one draw after the HUD's and before the old windows', which gets the recorded batch
// and leaves it white and opaque; without a time, its first vertex is the frame's recorded left.
TEST_F(NoticeFrameTest, TheEventTimeDrawsAfterTheHudAndBeforeTheOldWindows)
{
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(DataOf("handoff.txt"));
    for (const Client::Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        const NoticeState& timed = StateNamed("guerra-con-tiempo");
        timed.open(*this);
        const std::vector<std::string> texts = TextsIn(DrawThePiece(timed.piece, screen).after);
        ASSERT_FALSE(texts.empty());
        std::vector<std::string> without;
        for (const bool friends : {false, true})
        {
            timed.open(*this);
            if (friends)
                OpenTheFriends();
            m_guiPoints.clear();
            Run("drawn");
            const std::vector<std::size_t> points = PointsWith(texts.front());
            ASSERT_EQ(points.size(), 1u);
            ASSERT_GT(points.front(), 0u) << "the HUD draws first";
            if (!friends)
            {
                for (const auto& point : m_guiPoints)
                    without.insert(without.end(), point.texts.begin(), point.texts.end());
                continue;
            }
            ASSERT_LT(points.front() + 1, m_guiPoints.size());
            // The window's own texts are drawn after the event time, not before.
            std::size_t windows = 0;
            for (std::size_t at = 0; at < m_guiPoints.size(); ++at)
            {
                for (const std::string& text : m_guiPoints[at].texts)
                {
                    if (std::ranges::find(without, text) != without.end())
                        continue;
                    EXPECT_GT(at, points.front()) << text;
                    ++windows;
                }
            }
            EXPECT_GT(windows, 0u) << "the old window draws nothing";
            // Closed again for the next size.
            Client::Ui::ResetTheOldWindows(MutableWorld().OldWindows(), MutableWorld().GameUi().pressedButton);
            const BatchHandOff before = m_guiPoints[points.front()].handOff;
            const BatchHandOff next = m_guiPoints[points.front() + 1].handOff;
            EXPECT_EQ(before, HandOffNamed(handOffs, "before frame guerra-gana-el-primero", screen));
            EXPECT_EQ(next, HandOffNamed(handOffs, "after frame guerra-gana-el-primero", screen));
        }

        const NoticeState& outcome = StateNamed("guerra-gana-el-primero");
        outcome.open(*this);
        const std::vector<std::string> only = TextsIn(DrawThePiece(outcome.piece, screen).after);
        ASSERT_FALSE(only.empty());
        outcome.open(*this);
        m_guiPoints.clear();
        Run("drawn");
        const std::vector<std::size_t> points = PointsWith(only.front());
        ASSERT_EQ(points.size(), 1u);
        const RecordedCase recorded = RecordedQuadsOf("guerra-gana-el-primero", screen);
        ASSERT_FALSE(recorded.vertices.empty());
        EXPECT_EQ(std::bit_cast<std::uint32_t>(m_guiPoints[points.front()].firstX), recorded.vertices.front().bits[0]);
    }
}

class MovedNoticeTest : public NoticeScene
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

// The outcome's button and its click follow the document's zones, through the scene's own ports.
TEST_F(MovedNoticeTest, TheOutcomesButtonAndItsClickFollowTheDocument)
{
    StateNamed("guerra-gana-el-primero").open(*this);
    MutableWorld().GuildBattle().timeValue = 300;
    Run("drawn");
    const Client::Events::NoticePorts* const own = MutableWorld().States().events.noticePorts;
    std::optional<bool> lit;
    Client::Events::NoticePorts read;
    read.show = [&](Client::Events::NoticeLayer layer, const Client::Events::NoticeViews& views)
    {
        if (views.time != nullptr)
            lit = views.time->okLit;
        own->show(layer, views);
    };
    MutableWorld().States().events.noticePorts = &read;
    const auto hover = [this, &lit](float x, float y)
    {
        lit.reset();
        static_cast<void>(Play(ScenePress{
            .gesture = Gesture::Hover, .canvas = Client::Render::Canvas::Hud, .reference = {x, y}, .note = "hover"}));
        return lit.value_or(false);
    };
    EXPECT_TRUE(hover(220.5f, 290.5f));
    EXPECT_FALSE(hover(320.5f, 290.5f));
    MutableWorld().States().events.noticePorts = own;

    MutableWorld().Dialogs().current = 0xa7;
    StepTheDialog(320, 270);
    EXPECT_EQ(MutableWorld().GuildBattle().timeValue, 300);
    StepTheDialog(420, 220);
    EXPECT_EQ(MutableWorld().GuildBattle().timeValue, 0);
    EXPECT_TRUE(MutableWorld().Mouse().pendingClick);
}

// Two states look the same only if one says it is the other's twin, and a declared twin is one.
TEST_F(NoticeRecordingTest, EveryStateDiffersFromItsTwin)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    const std::vector<std::string> after = Client::Tests::ReadLines(DataOf("after.txt"));
    std::map<std::string, std::string> looks;
    for (const NoticeState& state : Client::Tests::NoticeStates())
    {
        std::string look = std::format("{};", static_cast<int>(state.piece));
        for (const RecordedCase& one : quads)
        {
            if (one.name != Client::Tests::RootOf(state.name))
                continue;
            for (const DrawnVertex& vertex : one.vertices)
                look += std::format("{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{}{}", vertex.bits[0],
                                    vertex.bits[1], vertex.bits[2], vertex.bits[3], vertex.color[0], vertex.color[1],
                                    vertex.color[2], vertex.color[3], vertex.texture, static_cast<int>(vertex.blend));
        }
        for (const std::string& line : after)
        {
            const std::size_t texts = line.find(" texts[");
            if (line.starts_with(state.name + " ") && texts != std::string::npos)
                look += line.substr(texts);
        }
        EXPECT_TRUE(looks.emplace(state.name, look).second) << "two states named " << state.name;
    }
    for (auto first = looks.begin(); first != looks.end(); ++first)
    {
        const std::string root = Client::Tests::RootOf(first->first);
        EXPECT_EQ(first->second, looks.at(root)) << first->first << " is not " << root;
        for (auto other = std::next(first); other != looks.end(); ++other)
        {
            if (root != Client::Tests::RootOf(other->first))
            {
                EXPECT_NE(first->second, other->second) << "silent twins: " << first->first << " " << other->first;
            }
        }
    }
}

// ---- the presses ------------------------------------------------------------------------------------------------

// A press, or a packet or an opener run before a frame, and what it does: the packets the GameServer gets in its
// frames and the idle one after them, each by its start (none: nothing is sent), and what the last of them holds.
struct Act
{
    std::optional<ScenePress> press{};
    std::function<void(NoticeScene&)> run{};
    std::string note;
    std::vector<std::string> sends{};
    std::string then{};
    // `run` is a step alone, with no frame after it.
    bool frameless = false;
};

struct Stretch
{
    std::string name;
    // The recorded state it starts from.
    std::string_view from;
    // What is set before its first frame.
    std::function<void(NoticeScene&)> prepare{};
    std::vector<Act> acts;
};

Act Click(int x, int y, std::string note, std::string then, std::vector<std::string> sends = {})
{
    // The .5 lands on its own unit at 2.25 pixels a unit.
    const ScenePress press{.gesture = Gesture::Left,
                           .canvas = Client::Render::Canvas::Hud,
                           .reference = {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f},
                           .note = note};
    return {.press = press, .note = std::move(note), .sends = std::move(sends), .then = std::move(then)};
}

Act Then(std::string note, std::function<void(NoticeScene&)> run, std::string then)
{
    return {.run = std::move(run), .note = std::move(note), .then = std::move(then)};
}

// A packet alone: the drawing of the next frame writes the trap's area again.
Act Alone(std::string note, std::function<void(NoticeScene&)> run, std::string then)
{
    return {.run = std::move(run), .note = std::move(note), .then = std::move(then), .frameless = true};
}

Act Draw(std::string then)
{
    return Then("draw", [](NoticeScene&) {}, std::move(then));
}

// 0xa7's step with a click at (x, y): no frame can draw that dialog.
Act StepOk(int x, int y, std::string note, std::string then)
{
    return {.run = [x, y](NoticeScene& scene) { scene.StepTheDialog(x, y); },
            .note = std::move(note),
            .then = std::move(then),
            .frameless = true};
}

// The packets of a frame's line, without the hero's turn (C1 05 18).
std::vector<std::string> SentIn(const std::string& line)
{
    constexpr std::string_view Label = " | sent ";
    std::vector<std::string> packets;
    const std::size_t at = line.find(Label);
    if (at == std::string::npos)
        return packets;
    const std::size_t first = at + Label.size();
    std::string_view rest = std::string_view(line).substr(first, line.find(" | ", first) - first);
    while (!rest.empty())
    {
        const std::size_t space = rest.find(' ');
        const std::string_view word = rest.substr(0, space);
        if (word != "-" && !word.starts_with("c10518"))
            packets.emplace_back(word);
        rest.remove_prefix(space == std::string_view::npos ? rest.size() : space + 1);
    }
    return packets;
}

// C1 06 BD 03 with the altar's key 0x13c, big endian.
const std::string SignsTheAltar = "c106bd03013c";

std::vector<Stretch> ContractScript()
{
    const std::string asking = " a44=1 ";
    const std::string noticed = " a44=2 ";
    const std::string shut = " a44=0 ";
    std::vector<Stretch> stretches;
    // The question takes every click on the map: beside its buttons nothing happens and the click is spent.
    stretches.push_back(
        {.name = "pregunta si",
         .from = "contrato-pregunta",
         .acts = {Click(250, 265, "yes-left-out", asking), Click(304, 265, "yes-right-out", asking),
                  Click(277, 250, "yes-above-out", asking), Click(277, 280, "yes-below-out", asking),
                  Click(100, 100, "elsewhere", asking), Click(251, 251, "yes-corner-top-in", shut, {SignsTheAltar}),
                  Click(100, 100, "map-takes-when-shut", shut)}});
    stretches.push_back({.name = "pregunta si-por-la-derecha-y-abajo",
                         .from = "contrato-pregunta",
                         .acts = {Click(303, 279, "yes-corner-in", shut, {SignsTheAltar})}});
    stretches.push_back({.name = "pregunta no",
                         .from = "contrato-pregunta",
                         .acts = {Click(330, 265, "no-left-out", asking), Click(384, 265, "no-right-out", asking),
                                  Click(357, 250, "no-above-out", asking), Click(357, 280, "no-below-out", asking),
                                  Click(331, 251, "no-corner-in", noticed), Click(290, 265, "ok-left-out", noticed),
                                  Click(344, 265, "ok-right-out", noticed), Click(317, 250, "ok-above-out", noticed),
                                  Click(317, 280, "ok-below-out", noticed), Click(291, 251, "ok-corner-in", shut)}});
    stretches.push_back({.name = "pregunta no-por-la-derecha",
                         .from = "contrato-pregunta",
                         .acts = {Click(383, 279, "no-corner-in", noticed), Click(343, 279, "ok-corner-in", shut)}});
    stretches.push_back({.name = "pregunta si-con-mascota",
                         .from = "contrato-pregunta",
                         .prepare =
                             [](NoticeScene& scene)
                         {
                             scene.MutableWorld().Hero().pet.model = static_cast<std::uint16_t>(
                                 Client::Tables::Number(Client::Tables::ItemModels::HornOfDinorant));
                         },
                         .acts = {Click(277, 265, "yes", noticed), Click(317, 265, "ok", shut)}});
    for (const auto& [name, from] : std::array<std::pair<std::string_view, std::string_view>, 3>{
             {{"respuesta fallo", "contrato-respuesta-fallo"},
              {"respuesta fallo-por-nivel", "contrato-respuesta-fallo-nivel"},
              {"respuesta firmado", "contrato-respuesta-firmado"}}})
    {
        stretches.push_back({.name = std::string(name), .from = from, .acts = {Click(317, 265, "ok", shut)}});
    }
    // BD 00 to stage 3 keeps the defense and the window. To stage 5 it is not drawn any more, but it stays open and
    // the step still takes its Yes; stage 6 puts the interface back.
    const auto stage = [](std::uint8_t to)
    { return [to](NoticeScene& scene) { scene.Packet(Packets::CrywolfStage(0, to)); }; };
    stretches.push_back({.name = "cambio-de-etapa a-3",
                         .from = "contrato-pregunta",
                         .acts = {Then("bd00-3", stage(3), " crywolf=0,3 "), Click(100, 100, "elsewhere", asking)}});
    stretches.push_back(
        {.name = "cambio-de-etapa a-5",
         .from = "contrato-pregunta",
         .acts = {Then("bd00-5", stage(5), asking), Click(277, 265, "yes-unseen", asking, {SignsTheAltar})}});
    stretches.push_back({.name = "cambio-de-etapa a-6",
                         .from = "contrato-pregunta",
                         .acts = {Then("bd00-6", stage(6), shut), Click(277, 265, "yes-gone", shut)}});
    return stretches;
}

std::vector<Stretch> ResultsScript()
{
    const std::string open = " results=1 ";
    const std::string shut = " results=0 ";
    std::vector<Stretch> stretches;
    // With the results up the UI takes every click; the button closes them inside (300, 354) x (300, 330).
    stretches.push_back({.name = "resultado cerrar",
                         .from = "crywolf-resultado-ganado-5",
                         .acts = {Click(300, 315, "left-out", open), Click(354, 315, "right-out", open),
                                  Click(327, 300, "above-out", open), Click(327, 330, "below-out", open),
                                  Click(100, 100, "elsewhere", open), Click(301, 301, "corner-in", shut),
                                  Click(100, 100, "map-takes-when-shut", shut)}});
    stretches.push_back({.name = "resultado cerrar-por-la-derecha-y-abajo",
                         .from = "crywolf-resultado-ganado-5",
                         .acts = {Click(353, 329, "corner-in", shut)}});
    // The results take the click before the contract's buttons, and their own button closes the contract window too.
    stretches.push_back({.name = "resultado con-contrato",
                         .from = "contrato-pregunta",
                         .prepare =
                             [](NoticeScene& scene)
                         {
                             const std::array<Packets::Ranked, 1> places{{{.name = "Teros", .score = 7}}};
                             scene.Packet(Packets::CrywolfRanking(places));
                         },
                         .acts = {Click(277, 265, "yes-under-results", " a44=1 "), Click(327, 315, "button", " a44=0 "),
                                  Click(277, 265, "yes-gone-with-the-results", " a44=0 ")}});
    // BD 08 opens them in any map, but only map 34 steps them: in another the button does nothing.
    stretches.push_back({.name = "resultado en-lorencia",
                         .from = "crywolf-resultado-en-lorencia",
                         .acts = {Click(327, 315, "button", open)}});
    return stretches;
}

// Dialog 0xa7 has no opener in the client: it is set by hand. Its OK is x 285 to 355 and y 262 to 282, edges inside,
// 18 units above the button the outcome draws.
std::vector<Stretch> OutcomeScript()
{
    const std::string up = " dialog=167 ";
    const std::string cleared = "outcome=0,00000000000000000000,";
    const auto open = [](NoticeScene& scene) { Client::Ui::PushDialog(scene.MutableWorld().Dialogs(), 0xa7); };
    std::vector<Stretch> stretches;
    stretches.push_back({.name = "a-mano-0xa7 fuera",
                         .from = "guerra-gana-el-primero",
                         .prepare = open,
                         .acts = {StepOk(320, 261, "above-out", up), StepOk(320, 283, "below-out", up),
                                  StepOk(284, 270, "left-out", up), StepOk(356, 270, "right-out", up),
                                  StepOk(320, 290, "on-the-art", up), StepOk(320, 262, "top-in", cleared)}});
    for (const auto& [name, x, y] : std::array<std::tuple<std::string_view, int, int>, 3>{
             {{"abajo", 320, 282}, {"izquierda", 285, 270}, {"derecha", 355, 270}}})
    {
        stretches.push_back({.name = std::format("a-mano-0xa7 borde-{}", name),
                             .from = "guerra-con-tiempo",
                             .prepare = open,
                             .acts = {StepOk(x, y, "in", cleared)}});
    }
    return stretches;
}

// A 9B's collapse of the Chaos Castle (state 8 to 10) goes ahead only with the area the points' drawing sets.
std::vector<Stretch> CollapseScript()
{
    const auto nine = [](std::uint8_t state, std::uint16_t kills)
    { return [state, kills](NoticeScene& scene) { scene.Packet(Packets::EventPlayState(state, 840, 47, kills)); }; };
    const auto both = [nine](std::uint8_t first, std::uint8_t second, std::uint16_t kills)
    {
        return [nine, first, second, kills](NoticeScene& scene)
        {
            nine(first, kills)(scene);
            nine(second, kills)(scene);
        };
    };
    std::vector<Stretch> stretches;
    stretches.push_back(
        {.name = "derrumbe antes-y-despues-de-dibujar",
         .from = "puntos-caos-46-de-47",
         .prepare = [](NoticeScene& scene) { scene.MutableWorld().States().events.chaosCastleArea = 0xff; },
         .acts = {Alone("collapse-before-the-drawing", nine(8, 46), " area=255 "), Draw(" area=0 "),
                  Alone("collapse-after-the-drawing", nine(8, 46), " area=1 ")}});
    // Without a frame between the points' packet and the collapse, the area is still the one of the last drawing.
    stretches.push_back({.name = "derrumbe sin-dibujo-entre-los-dos",
                         .from = "puntos-caos-46-de-47",
                         .acts = {Draw(" area=0 "), Alone("points-36-and-second-collapse", both(6, 9, 36), " area=0 "),
                                  Draw(" area=3 "), Alone("second-collapse", nine(9, 36), " area=4 ")}});
    return stretches;
}

constexpr std::string_view PressesHeader =
    "events Task 16: each frame of the presses at 1920 x 1080 (test_notice_scenes.cpp): the state after the step, the\n"
    "rand() after the draw with the texts it drew, the packets the GameServer got, and NoticeProbe.";

// The frame's line without the keys' states, which no press here moves and are half its length.
std::string WithoutKeys(std::string line)
{
    const std::size_t from = line.find(" keys=");
    const std::size_t to = line.find(" sound=");
    if (from != std::string::npos && to != std::string::npos && from < to)
        line.erase(from, to - from);
    return line;
}

class NoticePressesTest : public NoticeScene
{
protected:
    std::vector<std::string> PlayTheAct(const Stretch& stretch, const Act& act)
    {
        const auto probe = [](const Client::Tests::GuiScene& scene) { return Client::Tests::NoticeProbe(scene); };
        std::vector<std::string> lines;
        if (act.frameless)
        {
            act.run(*this);
            lines.push_back(act.note + " | " + probe(*this));
            // StepTheDialog's click, shown in the line as the step left it: no frame follows to spend it.
            MutableWorld().Mouse().pendingClick = false;
        }
        else if (act.press)
            lines = Play(*act.press, probe);
        else
        {
            act.run(*this);
            lines.push_back(FrameLine(act.note, probe));
        }
        // One idle step after each.
        if (!act.frameless)
            lines.push_back(FrameLine(act.note + " idle", probe));
        std::vector<std::string> sent;
        for (const std::string& line : lines)
        {
            for (std::string& packet : SentIn(line))
                sent.push_back(std::move(packet));
        }
        std::vector<std::string> starts;
        for (std::size_t at = 0; at < sent.size(); ++at)
            starts.push_back(at < act.sends.size() ? sent[at].substr(0, act.sends[at].size()) : sent[at]);
        EXPECT_EQ(starts, act.sends) << stretch.name << " / " << act.note;
        EXPECT_NE(lines.back().find(act.then), std::string::npos)
            << stretch.name << " / " << act.note << " lacks " << act.then << ": "
            << lines.back().substr(lines.back().rfind(" | open="));
        return lines;
    }

    void PlayTheStretches(const std::vector<Stretch>& stretches, std::string_view file)
    {
        std::vector<std::string> played;
        for (const Stretch& stretch : stretches)
        {
            StateNamed(stretch.from).open(*this);
            if (stretch.prepare)
                stretch.prepare(*this);
            static_cast<void>(Sent());
            played.push_back("== " + stretch.name);
            for (const Act& act : stretch.acts)
            {
                for (std::string& line : PlayTheAct(stretch, act))
                    played.push_back(WithoutKeys(std::move(line)));
            }
        }
        for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf(file), played, PressesHeader))
            ADD_FAILURE() << differ;
    }
};

TEST_F(NoticePressesTest, TheNoticePressesReplay)
{
    PlayTheStretches(ContractScript(), "presses-crywolf.txt");
    std::vector<Stretch> results = ResultsScript();
    for (std::vector<Stretch> more : {OutcomeScript(), CollapseScript()})
    {
        for (Stretch& stretch : more)
            results.push_back(std::move(stretch));
    }
    PlayTheStretches(results, "presses-resultado.txt");
}
} // namespace

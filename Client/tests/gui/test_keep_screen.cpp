#include "Gui/KeepScreen.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/GuiModel.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsTarget.h"
#include "Platform/Resolution.h"
#include "Ui/BarDragons.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
// For the literals (1s, 40ms), which include-cleaner 18 does not tie to <chrono>.
#include <chrono> // IWYU pragma: keep
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// "Mantener esta resolucion": what the player answers, or the 15 s of the game's time that answer for them.
namespace Client::GameGui
{
namespace
{
using namespace std::chrono_literals;

// 1920 x 1080 windowed, accepted as 1600 x 900 borderless.
ScreenChange NewSizeAndMode()
{
    return {.before = {1920, 1080}, .after = {1600, 900}, .beforeMode = 0, .afterMode = 1, .saved = {}};
}

constexpr std::string_view BackToTheScreenBefore = "SetScreen(1920 x 1080, 0)";

// Writes down each screen it is asked for; the rest of the panel's changes do not reach it here.
class ScreenTarget final : public OptionsTarget
{
public:
    void ApplyOption(const OptionsEvent& /*event*/) override {}
    void SetBarDragons(Ui::BarDragons /*dragons*/) override {}
    void SetVSync(bool /*on*/) override {}
    void SetFpsLimit(int /*fps*/) override {}
    void SetSceneScale(int /*renderScale*/, int /*sharpness*/) override {}
    bool SetModernGraphics(const ModernGraphics& /*graphics*/) override
    {
        return true;
    }
    bool SetSounds(bool /*on*/) override
    {
        return true;
    }
    bool SetMusic(bool /*on*/) override
    {
        return true;
    }
    bool TakesModernGraphicsNow(bool /*on*/) const override
    {
        return true;
    }
    bool TakesSoundsNow(bool /*on*/) const override
    {
        return true;
    }
    bool TakesMusicNow(bool /*on*/) const override
    {
        return true;
    }
    ScreenAnswer SetScreen(Platform::Resolution size, int displayMode) override
    {
        calls.push_back(std::format("SetScreen({} x {}, {})", size.width, size.height, displayMode));
        return screenLive ? ScreenAnswer::Changed : ScreenAnswer::Refused;
    }
    void SetInterfaceSize(int /*percent*/) override {}
    void SetLanguage(int /*language*/) override {}

    std::vector<std::string> calls;
    // What SetScreen answers.
    bool screenLive = true;
};

template <typename T> T FieldOf(const Gui::GuiModel& model, std::string_view field)
{
    const auto binding = std::ranges::find(model.Bindings(), field, &Gui::GuiBinding::field);
    if (binding == model.Bindings().end())
    {
        ADD_FAILURE() << field << " is not bound";
        return T{};
    }
    return *std::get<T*>(binding->pointer);
}

class KeepScreenTest : public ::testing::Test
{
protected:
    KeepAnswer Send(std::string action)
    {
        m_model.Queue(Gui::GuiAction{.name = std::move(action), .arguments = {}});
        return m_keep.Step(0ns);
    }

    [[nodiscard]] int SecondsLeft() const
    {
        return FieldOf<int>(m_model, "keepSecondsLeft");
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    ScreenTarget m_target;
    Gui::GuiModel m_model{std::string(KeepScreenModelName)};
    KeepScreen m_keep{m_model, NewSizeAndMode(), m_target, m_log};
};

TEST_F(KeepScreenTest, ItOpensWithFifteenSecondsLeft)
{
    EXPECT_EQ(SecondsLeft(), 15);
}

TEST_F(KeepScreenTest, OneSecondLaterItShowsFourteen)
{
    static_cast<void>(m_keep.Step(1s));

    EXPECT_EQ(SecondsLeft(), 14);
}

TEST_F(KeepScreenTest, ThePartOfASecondLeftCountsAsAWholeOne)
{
    static_cast<void>(m_keep.Step(999ms));

    EXPECT_EQ(SecondsLeft(), 15);
}

// The scenes step at 25 a second: 25 steps of 40 ms are a second.
TEST_F(KeepScreenTest, ItCountsTheTimeOfEachStep)
{
    for (int step = 0; step < 25; ++step)
        static_cast<void>(m_keep.Step(40ms));

    EXPECT_EQ(SecondsLeft(), 14);
}

TEST_F(KeepScreenTest, TheDocumentHearsOfANewSecond)
{
    static_cast<void>(m_model.TakeChanged());

    static_cast<void>(m_keep.Step(1s));

    EXPECT_EQ(m_model.TakeChanged(), std::vector<std::string>{"keepSecondsLeft"});
}

TEST_F(KeepScreenTest, TheDocumentHearsNothingWithinASecond)
{
    static_cast<void>(m_model.TakeChanged());

    static_cast<void>(m_keep.Step(500ms));

    EXPECT_TRUE(m_model.TakeChanged().empty());
}

TEST_F(KeepScreenTest, ItWaitsUntilTheTimeRunsOut)
{
    EXPECT_EQ(m_keep.Step(KeepScreenWait - 1ns), KeepAnswer::Waiting);
    EXPECT_TRUE(m_target.calls.empty());
}

TEST_F(KeepScreenTest, AtFifteenSecondsItRunsOut)
{
    EXPECT_EQ(m_keep.Step(15s), KeepAnswer::RanOut);
}

TEST_F(KeepScreenTest, RunningOutGoesBackToTheScreenBefore)
{
    static_cast<void>(m_keep.Step(15s));

    EXPECT_EQ(m_target.calls, std::vector<std::string>{std::string(BackToTheScreenBefore)});
}

TEST_F(KeepScreenTest, RunningOutShowsNoSecondsLeft)
{
    static_cast<void>(m_keep.Step(15s));

    EXPECT_EQ(SecondsLeft(), 0);
}

TEST_F(KeepScreenTest, KeepAnswersKept)
{
    EXPECT_EQ(Send("keep"), KeepAnswer::Kept);
}

TEST_F(KeepScreenTest, KeepLeavesTheNewScreen)
{
    static_cast<void>(Send("keep"));

    EXPECT_TRUE(m_target.calls.empty());
}

TEST_F(KeepScreenTest, RevertAnswersReverted)
{
    EXPECT_EQ(Send("revert"), KeepAnswer::Reverted);
}

TEST_F(KeepScreenTest, RevertGoesBackToTheScreenBefore)
{
    static_cast<void>(Send("revert"));

    EXPECT_EQ(m_target.calls, std::vector<std::string>{std::string(BackToTheScreenBefore)});
}

// The click came before the step's time.
TEST_F(KeepScreenTest, AKeepInTheLastStepStillKeeps)
{
    m_model.Queue(Gui::GuiAction{.name = "keep", .arguments = {}});

    EXPECT_EQ(m_keep.Step(15s), KeepAnswer::Kept);
}

TEST_F(KeepScreenTest, AnAnswerStays)
{
    static_cast<void>(Send("keep"));

    EXPECT_EQ(m_keep.Step(15s), KeepAnswer::Kept);
    EXPECT_TRUE(m_target.calls.empty());
}

TEST_F(KeepScreenTest, AnswersAfterTheFirstAreDropped)
{
    m_model.Queue(Gui::GuiAction{.name = "revert", .arguments = {}});
    m_model.Queue(Gui::GuiAction{.name = "keep", .arguments = {}});

    EXPECT_EQ(m_keep.Step(0ns), KeepAnswer::Reverted);
}

// Enter in the scenes.
TEST_F(KeepScreenTest, KeepFromTheSceneKeeps)
{
    m_keep.Keep();

    EXPECT_EQ(m_keep.Step(15s), KeepAnswer::Kept);
    EXPECT_TRUE(m_target.calls.empty());
}

// Esc, or the scene going away.
TEST_F(KeepScreenTest, RevertFromTheSceneGoesBack)
{
    m_keep.Revert();

    EXPECT_EQ(m_target.calls, std::vector<std::string>{std::string(BackToTheScreenBefore)});
}

TEST_F(KeepScreenTest, RevertFromTheSceneAnswersReverted)
{
    m_keep.Revert();

    EXPECT_EQ(m_keep.Step(0ns), KeepAnswer::Reverted);
}

TEST_F(KeepScreenTest, ItGoesBackOnce)
{
    m_keep.Revert();
    m_keep.Revert();
    static_cast<void>(m_keep.Step(15s));

    EXPECT_EQ(m_target.calls.size(), 1u);
}

TEST_F(KeepScreenTest, AScreenTheWindowCannotGoBackToIsLogged)
{
    m_target.screenLive = false;

    m_keep.Revert();

    EXPECT_EQ(m_sink.lines, std::vector<std::string>{"[warning] la pantalla no pudo volver a 1920 x 1080"});
}

TEST_F(KeepScreenTest, ANewSizeGivesTheSizeBefore)
{
    EXPECT_EQ(FieldOf<std::string>(m_model, "keepBefore"), "1920 x 1080");
    EXPECT_EQ(FieldOf<int>(m_model, "keepBeforeMode"), -1);
}

TEST_F(KeepScreenTest, OnlyANewModeGivesTheModeBefore)
{
    Gui::GuiModel model{std::string(KeepScreenModelName)};
    const KeepScreen keep{model,
                          {.before = {1920, 1080}, .after = {1920, 1080}, .beforeMode = 1, .afterMode = 2, .saved = {}},
                          m_target,
                          m_log};

    EXPECT_EQ(FieldOf<int>(model, "keepBeforeMode"), 1);
}

TEST_F(KeepScreenTest, AModeTheWindowCannotGoBackToIsLogged)
{
    m_target.screenLive = false;
    Gui::GuiModel model{std::string(KeepScreenModelName)};
    KeepScreen keep{model,
                    {.before = {1920, 1080}, .after = {1920, 1080}, .beforeMode = 1, .afterMode = 2, .saved = {}},
                    m_target,
                    m_log};

    keep.Revert();

    EXPECT_EQ(m_sink.lines, std::vector<std::string>{"[warning] la pantalla no pudo volver a borderless"});
}

TEST_F(KeepScreenTest, AnActionItDoesNotHaveIsLogged)
{
    static_cast<void>(Send("close"));

    EXPECT_EQ(m_sink.lines, std::vector<std::string>{"[warning] keepScreen: close with 0 arguments is none of its "
                                                     "actions"});
}
} // namespace
} // namespace Client::GameGui

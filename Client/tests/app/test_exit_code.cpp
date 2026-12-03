#include "App/ExitCode.h"

#include "App/GameClient.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/ILogSink.h"

#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

// Client::App::ExitCodeOf: what stopped the game decides Main's exit code, its line in the log and, for a data error,
// the message box (Q-C180). The box is a fake that records what it shows.
namespace
{
using Client::App::ErrorMessageBox;
using Client::App::ExitCodeOf;
using Client::App::GameExit;
using Client::App::GameExitKind;
using Client::Core::Expected;
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Core::Unexpected;
using Client::Tests::RecordingSink;

struct Box
{
    std::vector<std::string> shown;
    std::optional<std::string> failure;

    ErrorMessageBox Show()
    {
        return [this](const std::string& message) -> Expected<void, std::string>
        {
            shown.push_back(message);
            if (failure)
                return Unexpected(*failure);
            return {};
        };
    }
};

struct Exiting
{
    RecordingSink sink;
    Log log{sink, LogLevel::Debug};
    Box box;

    int CodeOf(const std::optional<GameExit>& exit)
    {
        return ExitCodeOf(exit, box.Show(), log);
    }
};

TEST(ExitCodeTest, WithoutAReasonItSucceedsQuietly)
{
    Exiting tested;

    EXPECT_EQ(tested.CodeOf(std::nullopt), EXIT_SUCCESS);
    EXPECT_TRUE(tested.box.shown.empty());
    EXPECT_TRUE(tested.sink.lines.empty());
}

// Q-C180: the MessageBox first, then WM_DESTROY.
TEST(ExitCodeTest, ADataErrorShowsItsMessageAndFails)
{
    Exiting tested;

    EXPECT_EQ(tested.CodeOf(GameExit{GameExitKind::DataError, "falta un mapa"}), EXIT_FAILURE);
    EXPECT_EQ(tested.box.shown, (std::vector<std::string>{"falta un mapa"}));
    EXPECT_TRUE(tested.sink.lines.empty());
}

TEST(ExitCodeTest, ABoxThatCannotShowLeavesItsErrorInTheLog)
{
    Exiting tested;
    tested.box.failure = "no hay ventana";

    EXPECT_EQ(tested.CodeOf(GameExit{GameExitKind::DataError, "falta un mapa"}), EXIT_FAILURE);
    ASSERT_EQ(tested.sink.lines.size(), 1u);
    EXPECT_EQ(tested.sink.levels[0], LogLevel::Error);
    EXPECT_EQ(tested.sink.lines[0], "[error] no hay ventana");
}

// The SceneManager already logged it.
TEST(ExitCodeTest, AFailingSceneFailsWithoutAnotherLine)
{
    Exiting tested;

    EXPECT_EQ(tested.CodeOf(GameExit{GameExitKind::SceneFailure, "no entra"}), EXIT_FAILURE);
    EXPECT_TRUE(tested.sink.lines.empty());
    EXPECT_TRUE(tested.box.shown.empty());
}

TEST(ExitCodeTest, TheSelectionsFailureGetsItsLine)
{
    Exiting tested;

    EXPECT_EQ(tested.CodeOf(GameExit{GameExitKind::SelectionFailure, "sin personajes"}), EXIT_FAILURE);
    ASSERT_EQ(tested.sink.lines.size(), 1u);
    EXPECT_EQ(tested.sink.levels[0], LogLevel::Error);
    EXPECT_EQ(tested.sink.lines[0], "[error] no se puede construir la selección: sin personajes");
}

// Q-C106 and Q-C69: the GameServer's order and the notice's OK close the game as the player would.
TEST(ExitCodeTest, TheServersOrderAndThePlayersQuitSucceed)
{
    Exiting tested;

    EXPECT_EQ(tested.CodeOf(GameExit{GameExitKind::ServerOrder, ""}), EXIT_SUCCESS);
    EXPECT_EQ(tested.CodeOf(GameExit{GameExitKind::PlayerQuit, ""}), EXIT_SUCCESS);
    EXPECT_EQ(tested.sink.lines, (std::vector<std::string>{"[info] se cierra el juego, como ordenó el GameServer",
                                                           "[info] se cierra el juego, como pidió el aviso"}));
    EXPECT_EQ(tested.sink.levels, (std::vector<LogLevel>{LogLevel::Info, LogLevel::Info}));
}
} // namespace

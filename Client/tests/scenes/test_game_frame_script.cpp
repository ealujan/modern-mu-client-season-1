#include "Scenes/GameDrawStages.h"
#include "Scenes/GameStepStages.h"

#include "support/FrameStageRows.h"

#include <gtest/gtest.h>

namespace
{
using Client::Tests::ExpectedStage;
using Client::Tests::ExpectGrowingAddresses;
using Client::Tests::ExpectTheRows;

// 02, "Qué corre en cada paso y qué en cada frame": the frame start (0x4eb620), the connection (0x638640) and the
// dialogs (0x623e70) before 0x636290; 06, "El paso del juego": the entry block, then 0x636da3 onward; after it, the
// cloth's wind (0x637cec). 0 is what only MuRet does: the options panel, before the dialogs so its Esc is read first
// (ADR 0036), the cursor requests (P-C202) and the chat rooms' orders.
constexpr ExpectedStage StepRows[] = {
    {"frame start", 0x4eb620}, {"lost connection", 0x638640}, {"options panel", 0},
    {"dialogs", 0x623e70},     {"entry", 0x6362b2},           {"world", 0x636da3},
    {"cloth wind", 0x637cec},  {"cursor requests", 0},        {"chat room orders", 0},
};

// 06, "El paso del juego", row by row. 0x6370ef (the fish) runs inside the birds' stage (Fauna::StepGameFauna), and
// 0x637119 and 0x637144..0x63717a read nothing. 0 is what only MuRet does.
constexpr ExpectedStage WorldRows[] = {
    {"world loaded", 0x636da3},    {"camera shake", 0x636dc2},   {"siege skill", 0x636dd4},
    {"light and waves", 0x636de8}, {"interface", 0x636ded},      {"fauna sounds", 0},
    {"objects", 0x63706a},         {"world clock", 0},           {"floor items", 0x637078},
    {"leaves", 0x637082},          {"birds and fish", 0x6370ea}, {"helpers", 0x6370f4},
    {"chat bubbles", 0x6370f9},    {"shop keys", 0x6370fe},      {"hero", 0x63710a},
    {"characters", 0x63710f},      {"damage numbers", 0x637114}, {"model effects", 0x63711e},
    {"joints", 0x637123},          {"particles", 0x637128},      {"ground marks", 0x63712d},
    {"camera tour", 0x637138},     {"function keys", 0x63717f},
};

// 06, "El dibujo del juego": the frame start (0x4eb620's next step), the camera (0x637241), the trapezoid (0x637366),
// the world pass (0x637410), the picking (0x637641) and the 2D (0x637646). 0 is what only MuRet does: the frame start,
// the map's upload (0x61a560 on loading), the scene's end (the render scale's mark) and the map banner's.
constexpr ExpectedStage DrawRows[] = {
    {"frame start", 0}, {"map loaded", 0},     {"camera", 0x637241}, {"trapezoid", 0x637366}, {"world pass", 0x637410},
    {"scene end", 0},   {"picking", 0x637641}, {"map banner", 0},    {"2D", 0x637646},
};

// 06, "El dibujo del juego", from 0x63741d to 0x6375ea. 0x6374ed (0x5fc260(1), the editor) does not run, and the tail
// (0x63750d..0x6375e5) is one stage: GameTailPasses orders its passes.
constexpr ExpectedStage WorldPassRows[] = {
    {"castle siege fog", 0x63741d}, {"mouse ray", 0x6374aa},      {"terrain", 0x6374c6},
    {"objects", 0x6374ce},          {"ground effects", 0x6374d3}, {"birds", 0x6374d8},
    {"characters", 0x6374dd},       {"floor items", 0x6374fe},    {"fish", 0x637503},
    {"helpers", 0x637508},          {"tail", 0x63750d},           {"castle siege fog off", 0x6375ea},
};

// 06, "El dibujo del juego", the 2D's row (0x637646..0x6376e6), call by call: the cursor twice, around the dialog's
// item. The window list (0x637680) runs inside the old windows' stage, and the new UI (0x6376cb) draws nothing. 0 is
// what only MuRet does: the options panel, where the dialogs drew the old options (ADR 0036).
constexpr ExpectedStage InterfaceRows[] = {
    {"world texts", 0x63764b}, {"hover", 0x637650},        {"hud", 0x637660},          {"event time", 0x637668},
    {"old windows", 0x637673}, {"duel request", 0x637683}, {"dialogs", 0x637696},      {"options panel", 0},
    {"tooltips", 0x63769b},    {"messages", 0x6376a0},     {"overlays", 0x6376bb},     {"set label", 0x6376c6},
    {"cursor", 0x6376d7},      {"dialog item", 0x6376dc},  {"cursor again", 0x6376e1},
};

TEST(GameFrameScriptTest, TheStepRunsTheOriginalFramesStagesInItsOrder)
{
    ExpectTheRows(Client::Scenes::GameStepStages(), StepRows);
}

TEST(GameFrameScriptTest, TheWorldStepFollowsTheResearchTable)
{
    ExpectTheRows(Client::Scenes::GameWorldStepStages(), WorldRows);
}

TEST(GameFrameScriptTest, TheWorldStepsAddressesGrowInsideTheStep)
{
    ExpectGrowingAddresses(Client::Scenes::GameWorldStepStages());
}

TEST(GameFrameScriptTest, TheDrawFollowsTheResearchTable)
{
    ExpectTheRows(Client::Scenes::GameDrawStages(), DrawRows);
}

TEST(GameFrameScriptTest, TheWorldPassFollowsTheResearchTable)
{
    ExpectTheRows(Client::Scenes::GameWorldPassStages(), WorldPassRows);
}

TEST(GameFrameScriptTest, TheInterfacePassFollowsTheResearchTable)
{
    ExpectTheRows(Client::Scenes::GameInterfaceStages(), InterfaceRows);
}

TEST(GameFrameScriptTest, TheDrawsPassesGoForwardInsideTheDraw)
{
    ExpectGrowingAddresses(Client::Scenes::GameWorldPassStages());
    ExpectGrowingAddresses(Client::Scenes::GameInterfaceStages());
}
} // namespace

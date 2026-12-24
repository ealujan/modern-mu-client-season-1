#include "Scenes/CharacterSelectScene.h"
#include "Scenes/LoginScene.h"

#include "support/FrameStageRows.h"

#include <gtest/gtest.h>

namespace
{
using Client::Scenes::CharacterSelectScene;
using Client::Scenes::LoginScene;
using Client::Tests::ExpectedStage;
using Client::Tests::ExpectGrowingAddresses;
using Client::Tests::ExpectTheRows;

// 0x6349a0, call by call. 0 is what only MuRet does: what each entry clears, and WindowTextureSet, which the original's
// loading reads (0x61ccb0).
constexpr ExpectedStage LoginEnterRows[] = {
    {"reset", 0},          {"world", 0x6349bc},  {"textures", 0x6349c4}, {"window textures", 0}, {"windows", 0x6349d0},
    {"connect", 0x6349eb}, {"models", 0x634a36}, {"messages", 0x634b45}, {"commands", 0x634bf0},
};

// The new UI (0x63778c) before the login's step and the cloth's wind (0x637cec) after it. 0 is what only MuRet does:
// the connect, which does not block (Q-C85), and what the session changed.
constexpr ExpectedStage LoginStepRows[] = {{"connection", 0}, {"scene", 0x63778c}, {"cloth wind", 0x637cec}};

constexpr ExpectedStage LoginSceneRows[] = {
    {"session", 0}, {"windows", 0x63778c}, {"world", 0x634cca}, {"escape", 0x634d2c}, {"session again", 0},
};

// 0x634c60, call by call: the credits (0x634cf0) end it.
constexpr ExpectedStage LoginWorldRows[] = {
    {"gesture", 0x634cca}, {"credits", 0x634cf0},   {"light", 0x634cff},      {"objects", 0x634d04},
    {"helpers", 0x634d09}, {"embers", 0x634d0e},    {"characters", 0x634d13}, {"model effects", 0x634d18},
    {"joints", 0x634d1d},  {"particles", 0x634d22}, {"routes", 0x634d27},
};

// 06, "El login, el dibujo", steps 1 to 8: 0x549510 (0x635226) goes in the 3D pass, before the leaves. The scene's
// end (the render scale's mark) is MuRet's.
constexpr ExpectedStage LoginDrawRows[] = {
    {"camera", 0x635101},   {"backgrounds", 0x635127}, {"trapezoid", 0x6351b7}, {"world pass", 0x6351e8},
    {"eye pass", 0x635231}, {"sands", 0x6352cd},       {"scene end", 0},        {"texts", 0x6353e1},
    {"messages", 0x63552a}, {"windows", 0x63555b},     {"cursor", 0x635560},
};

constexpr ExpectedStage LoginWorldPassRows[] = {
    {"credits", 0x6351f0},       {"terrain", 0x635201},      {"characters", 0x635206},
    {"horse", 0x63520b},         {"objects", 0x635210},      {"joints", 0x635217},
    {"model effects", 0x63521e}, {"sprites seen", 0x635226}, {"leaves", 0x63522b},
};

constexpr ExpectedStage SelectionStepRows[] = {{"scene", 0x63778c}, {"cloth wind", 0x637cec}};

// The new UI (0x63778c) and 0x6342c0. 0 is what only MuRet does: the session's failure (Q-C70) and the F3 01 and F3 02
// replies.
constexpr ExpectedStage SelectionSceneRows[] = {
    {"windows", 0x63778c},    {"session failure", 0}, {"entry", 0x6342e5},           {"light", 0x6342ea},
    {"characters", 0x6342ef}, {"replies", 0},         {"enter or escape", 0x634341}, {"mouse", 0x6344d3},
};

// 0x6342ef..0x634315. 0 is what only MuRet does: the presentation without the world, and the animations the draw reads.
constexpr ExpectedStage SelectionCharacterRows[] = {
    {"presentation", 0},      {"objects", 0x6342ef},  {"helpers", 0x6342f4},
    {"characters", 0x6342f9}, {"new face", 0x634303}, {"effects and joints", 0x63430b},
    {"particles", 0x634315},  {"animations", 0},
};

// 06, "La selección de personaje": the wait for the list, the characters the handlers rebuilt and the scene's end
// are MuRet's.
constexpr ExpectedStage SelectionDrawRows[] = {
    {"list", 0},
    {"characters sync", 0},
    {"camera", 0x6346ca},
    {"backgrounds", 0x634702},
    {"world pass", 0x634785},
    {"scene end", 0},
    {"messages", 0x634949},
    {"windows", 0x63497b},
    {"cursor", 0x634980},
};

// 0x6347ba..0x634927. Without world 54, its second stage draws the characters and ends it.
constexpr ExpectedStage SelectionWorldPassRows[] = {
    {"records", 0x6347ba}, {"without the world", 0},       {"world frame", 0},       {"chosen light", 0x6347e9},
    {"terrain", 0x634844}, {"objects", 0x63484c},          {"characters", 0x634851}, {"helpers", 0x63486a},
    {"ribbons", 0x63486f}, {"chosen particles", 0x634896}, {"eye pass", 0x63490d},
};

TEST(LoginFrameScriptTest, TheEntryFollowsTheLoginsEntry)
{
    ExpectTheRows(LoginScene::EnterStages(), LoginEnterRows);
    ExpectGrowingAddresses(LoginScene::EnterStages());
}

TEST(LoginFrameScriptTest, TheStepFollowsTheOriginalFrame)
{
    ExpectTheRows(LoginScene::StepStages(), LoginStepRows);
    ExpectTheRows(LoginScene::SceneStepStages(), LoginSceneRows);
}

TEST(LoginFrameScriptTest, TheWorldStepFollowsTheLoginStep)
{
    ExpectTheRows(LoginScene::WorldStepStages(), LoginWorldRows);
    ExpectGrowingAddresses(LoginScene::WorldStepStages());
}

TEST(LoginFrameScriptTest, TheDrawFollowsTheResearchTable)
{
    ExpectTheRows(LoginScene::DrawStages(), LoginDrawRows);
    ExpectTheRows(LoginScene::WorldPassStages(), LoginWorldPassRows);
    ExpectGrowingAddresses(LoginScene::DrawStages());
    ExpectGrowingAddresses(LoginScene::WorldPassStages());
}

TEST(SelectionFrameScriptTest, TheStepFollowsTheOriginalFrame)
{
    ExpectTheRows(CharacterSelectScene::StepStages(), SelectionStepRows);
    ExpectTheRows(CharacterSelectScene::SceneStepStages(), SelectionSceneRows);
    ExpectTheRows(CharacterSelectScene::CharacterStepStages(), SelectionCharacterRows);
    ExpectGrowingAddresses(CharacterSelectScene::CharacterStepStages());
}

TEST(SelectionFrameScriptTest, TheDrawFollowsTheResearchTable)
{
    ExpectTheRows(CharacterSelectScene::DrawStages(), SelectionDrawRows);
    ExpectTheRows(CharacterSelectScene::WorldPassStages(), SelectionWorldPassRows);
    ExpectGrowingAddresses(CharacterSelectScene::DrawStages());
    ExpectGrowingAddresses(CharacterSelectScene::WorldPassStages());
}
} // namespace

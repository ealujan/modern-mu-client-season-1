#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Gui/WorldLabelWindows.h"
#include "Tables/GameData.h"
#include "support/FontRecord.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/ScopedInterfaceScale.h"
#include "support/WorldLabelDocuments.h"
#include "support/WorldLabelScenes.h"

#include <gtest/gtest.h>

#include <format>
#include <bit>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's labels over the world against the ported drawing (over the world Task 4): each recorded state's views,
// drawn by their documents, give the quads the game drew for them, as recorded before the drawing was deleted
// (data/world-labels/).
namespace Client::GameGui
{
namespace
{
using Tests::DrawnLabels;
using Tests::DrawnVertex;
using Tests::LabelLayer;
using Tests::LabelScreens;
using Tests::LabelState;
using Tests::RecordedCase;
using Tests::WorldLabelDocumentsHost;

constexpr Core::PixelSize Xga = LabelScreens[0];

class Season1WorldLabelsTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        for (RecordedCase& recorded : Tests::ReadRecordedCases(Tests::RecordedDataDir() / "world-labels" / "quads.txt"))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_quads.empty());
    }

    [[nodiscard]] std::vector<DrawnVertex> Expected(const LabelState& state, Core::PixelSize screen) const
    {
        const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
        const auto found = m_quads.find(key);
        EXPECT_NE(found, m_quads.end()) << key;
        if (found == m_quads.end())
            return {};
        return Tests::ExpectedLabelQuads(state, found->second);
    }

    // What the game's pieces show their ports in the state.
    [[nodiscard]] DrawnLabels Drawn(std::string_view name, Core::PixelSize screen) const
    {
        for (const LabelState& state : Tests::LabelStates())
        {
            if (state.name == name)
                return Tests::DrawnLabelState(state, screen, m_data);
        }
        ADD_FAILURE() << "no state " << name;
        return {};
    }

    [[nodiscard]] static LabelState StateOf(std::string_view name)
    {
        for (const LabelState& state : Tests::LabelStates())
        {
            if (state.name == name)
                return state;
        }
        ADD_FAILURE() << "no state " << name;
        return {};
    }

    Tables::GameData m_data;
    std::map<std::string, RecordedCase> m_quads;
};

class Season1WorldLabelsScreenTest : public Season1WorldLabelsTest,
                                     public ::testing::WithParamInterface<Core::PixelSize>
{
};

TEST_P(Season1WorldLabelsScreenTest, EachStateDrawsAsThePortedLabels)
{
    const Core::PixelSize screen = GetParam();
    std::vector<std::pair<LabelState, DrawnLabels>> states;
    for (const LabelState& state : Tests::LabelStates())
        states.emplace_back(state, Tests::DrawnLabelState(state, screen, m_data));

    WorldLabelDocumentsHost documents(screen);
    ASSERT_NE(documents.windows, nullptr);
    for (const auto& [state, drawn] : states)
    {
        SCOPED_TRACE(state.name);
        Tests::ExpectTheSameVertices(documents.Draw(state.layer, drawn, screen), Expected(state, screen));
    }
    // 300 names are past the slots: the refusal is the one error.
    for (const std::string& line : documents.skinned.sink.lines)
        EXPECT_NE(line.find("un texto no se dibuja"), std::string::npos) << line;
}

INSTANTIATE_TEST_SUITE_P(Screens, Season1WorldLabelsScreenTest, ::testing::ValuesIn(LabelScreens),
                         [](const ::testing::TestParamInfo<Core::PixelSize>& screen)
                         { return std::format("At{}", screen.param.width); });

// A resize and an interface size move the names and the monster's, whose canvas (hud-top) follows the percent: each
// frame draws as the ported code would on that screen.
TEST_F(Season1WorldLabelsTest, AResizeBetweenTwoFramesPlacesItAgain)
{
    constexpr Core::PixelSize Larger{1600, 900};
    const DrawnLabels small = Drawn("piso-encimados", Xga);
    const DrawnLabels large = Drawn("piso-encimados", Larger);
    WorldLabelDocumentsHost documents(Xga);
    ASSERT_NE(documents.windows, nullptr);
    Tests::ExpectTheSameVertices(documents.Draw(LabelLayer::Names, small, Xga),
                                 Expected(StateOf("piso-encimados"), Xga));

    documents.skinned.list.ClearCommands();
    documents.skinned.host->Resize(Larger);

    Tests::ExpectTheSameVertices(documents.Draw(LabelLayer::Names, large, Larger), large.drawn.vertices);

    std::vector<std::vector<DrawnVertex>> monsters;
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        const DrawnLabels monster = Drawn("monstruo", Larger);
        documents.skinned.host->Resize(Larger);
        monsters.push_back(documents.Draw(LabelLayer::Names, monster, Larger));
        Tests::ExpectTheSameVertices(monsters.back(), monster.drawn.vertices);
    }
    EXPECT_NE(monsters.front(), monsters.back());
}

// Each of the three documents asks for the ported drawing's font: the fake letters draw them all alike.
TEST_F(Season1WorldLabelsTest, EachTextHasThePortedWindowsFont)
{
    Tests::FontRecord fonts;
    WorldLabelDocumentsHost documents(Xga, nullptr, std::string(Gui::Season1Skin), fonts.Letters());
    ASSERT_NE(documents.windows, nullptr);

    DrawnLabels drawn;
    drawn.texts.texts = {{.text = "puerta", .x = 320, .y = 100}};
    documents.Draw(LabelLayer::Texts, drawn, Xga);
    for (const bool bold : {true, false})
    {
        drawn.names.monster = {
            .shown = true, .text = bold ? "monstruo grueso" : "monstruo fino", .center = 320, .bold = bold};
        documents.Draw(LabelLayer::Names, drawn, Xga);
    }
    drawn.names.monster = {};
    drawn.names.floor = {{.text = "piso grueso", .bold = true, .left = 100, .top = 200},
                         {.text = "piso fino", .bold = false, .left = 100, .top = 300}};
    documents.Draw(LabelLayer::Names, drawn, Xga);

    EXPECT_EQ(fonts.Drawn(), (std::set<std::string>{"bold: puerta", "bold: monstruo grueso", "normal: monstruo fino",
                                                    "bold: piso grueso", "normal: piso fino"}));
}

TEST_F(Season1WorldLabelsTest, AnEmptyViewDrawsNothing)
{
    const std::vector<std::pair<LabelLayer, DrawnLabels>> full{{LabelLayer::Texts, Drawn("texto-tres", Xga)},
                                                               {LabelLayer::Names, Drawn("piso-zen", Xga)},
                                                               {LabelLayer::LifeBars, Drawn("barras-tres", Xga)}};
    WorldLabelDocumentsHost documents(Xga);
    ASSERT_NE(documents.windows, nullptr);
    for (const auto& [layer, drawn] : full)
    {
        EXPECT_FALSE(documents.Draw(layer, drawn, Xga).empty());
        EXPECT_TRUE(documents.Draw(layer, DrawnLabels{}, Xga).empty());
    }
}

TEST_F(Season1WorldLabelsTest, AnUnchangedViewMarksNothing)
{
    const DrawnLabels drawn = Drawn("piso-zen", Xga);
    WorldLabelsModel model;
    model.Fill(drawn.names);
    EXPECT_FALSE(model.Model().TakeChanged().empty());

    model.Fill(drawn.names);

    EXPECT_TRUE(model.Model().TakeChanged().empty());
}

// A skin restyles a kind and shifts the art inside its place: the game's own place stays.
TEST_F(Season1WorldLabelsTest, ASkinMayMoveTheNamesInsideTheirPlace)
{
    const DrawnLabels drawn = Drawn("piso-zen", Xga);
    std::vector<DrawnVertex> at;
    {
        WorldLabelDocumentsHost plain(Xga);
        ASSERT_NE(plain.windows, nullptr);
        at = plain.Draw(LabelLayer::Names, drawn, Xga);
    }

    const Tests::GuiSkins skins;
    WorldLabelDocumentsHost shifted(Xga, &skins, "corrida");
    ASSERT_NE(shifted.windows, nullptr);
    const std::vector<DrawnVertex> to = shifted.Draw(LabelLayer::Names, drawn, Xga);

    ASSERT_FALSE(at.empty());
    ASSERT_EQ(to.size(), at.size());
    // 8 units of 640 are 12.8 pixels, on a whole pixel.
    for (std::size_t vertex = 0; vertex < at.size(); ++vertex)
    {
        const auto placed = [](const DrawnVertex& one, std::size_t axis)
        { return std::bit_cast<float>(one.bits[axis]); };
        EXPECT_NEAR(placed(to[vertex], 0) - placed(at[vertex], 0), 8.0f * static_cast<float>(Xga.width) / 640.0f, 1.0f)
            << vertex;
        EXPECT_EQ(placed(to[vertex], 1), placed(at[vertex], 1)) << vertex;
    }
}
} // namespace
} // namespace Client::GameGui

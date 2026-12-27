#include "Core/PixelSize.h"
#include "Gui/WorldLabelWindows.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/WorldLabelDocuments.h"
#include "support/WorldLabelScenes.h"

#include <gtest/gtest.h>

#include <format>
#include <map>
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

TEST_F(Season1WorldLabelsTest, AResizeBetweenTwoFramesPlacesItAgain)
{
    constexpr Core::PixelSize Larger{1920, 1080};
    const DrawnLabels small = Drawn("piso-encimados", Xga);
    const DrawnLabels large = Drawn("piso-encimados", Larger);
    WorldLabelDocumentsHost documents(Xga);
    ASSERT_NE(documents.windows, nullptr);
    Tests::ExpectTheSameVertices(documents.Draw(LabelLayer::Names, small, Xga),
                                 Expected(StateOf("piso-encimados"), Xga));

    documents.skinned.list.ClearCommands();
    documents.skinned.host->Resize(Larger);

    Tests::ExpectTheSameVertices(documents.Draw(LabelLayer::Names, large, Larger),
                                 Expected(StateOf("piso-encimados"), Larger));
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
    EXPECT_NE(to.front(), at.front());
}
} // namespace
} // namespace Client::GameGui

#include "Core/PixelSize.h"
#include "support/GoldenDir.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"
#include "support/WorldLabelDocuments.h"
#include "support/WorldLabelScenes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// The labels over the world drawn by season1's documents are the ported ones, pixel for pixel: each recorded state, at
// both sizes, on OpenGL and on SDL GPU. `piso-sin-nombre` stops with an error and so shows nothing (the gui test holds
// that its document draws nothing), where the recording has the name before the bad one.
namespace Client::Tests
{
namespace
{
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 8;

class WorldLabelPixelsTest : public PortedPixelsTest,
                             public ::testing::WithParamInterface<std::tuple<Core::PixelSize, std::size_t>>
{
};

TEST_P(WorldLabelPixelsTest, EachStateHasThePortedPixels)
{
    const auto& [screen, first] = GetParam();
    Load(RecordedDataDir() / "world-labels", {});
    ASSERT_FALSE(HasFatalFailure());
    // The scenes come before the documents: the process has one GUI host.
    std::vector<std::pair<LabelState, DrawnLabels>> states;
    const auto all = LabelStates();
    for (std::size_t index = first; index < all.size(); index += Batches)
    {
        if (all[index].name != "piso-sin-nombre")
            states.emplace_back(all[index], DrawnLabelState(all[index], screen, m_data));
    }
    ParityTargets targets(screen);
    targets.Open(TinyFonts(m_folder.Path()));
    if (IsSkipped() || HasFatalFailure())
        return;
    WorldLabelDocumentsHost documents(screen);
    ASSERT_NE(documents.windows, nullptr);
    for (const auto& [state, drawn] : states)
    {
        const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
        SCOPED_TRACE(key);
        ExpectTheSameFrames(targets, documents.skinned, key, [&] { documents.Draw(state.layer, drawn, screen); });
    }
    targets.Close();
}

INSTANTIATE_TEST_SUITE_P(
    Batch, WorldLabelPixelsTest,
    ::testing::Combine(::testing::ValuesIn(LabelScreens), ::testing::Range(std::size_t{0}, Batches)),
    [](const auto& batch)
    { return std::format("At{}Batch{}", std::get<0>(batch.param).width, std::get<1>(batch.param)); });
} // namespace
} // namespace Client::Tests

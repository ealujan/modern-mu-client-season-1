#include "Core/PixelSize.h"
#include "Events/EventWindowView.h"
#include "support/EventDocuments.h"
#include "support/EventScenes.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <string>
#include <vector>

// The Devil Square and Blood Castle windows drawn by season1's documents are the ported ones, pixel for pixel: each
// recorded state, at both sizes, on OpenGL and on SDL GPU.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 4;

class EventWindowPixelsTest : public PortedPixelsTest, public ::testing::WithParamInterface<std::size_t>
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load(MU_CLIENT_TEST_DATA_DIR "/events", EventArtSlots);
    }

    // The NPC states from `first`, every `step`.
    void ExpectTheSamePixelsOn(Core::PixelSize screen, std::size_t first, std::size_t step)
    {
        const std::vector<EventNpcShown> states = ShownNpcViews(screen);
        ASSERT_EQ(states.size(), 18u);
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        for (std::size_t index = first; index < states.size(); index += step)
        {
            const EventNpcShown& state = states[index];
            SCOPED_TRACE(std::format("{} at {}", state.state, screen.width));
            EventWindowsRig windows(screen);
            ASSERT_NE(windows.windows, nullptr);
            const Events::EventWindowPorts ports = windows.Ports();
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.state);
            ExpectTheSameFrames(targets, windows.documents, key,
                                [&] { static_cast<void>(ports.show(state.layer, {.npc = &state.view})); });
        }
        targets.Close();
    }
};

TEST_P(EventWindowPixelsTest, TheDocumentsDrawTheEventWindowsOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, GetParam(), Batches);
}

TEST_P(EventWindowPixelsTest, TheDocumentsDrawTheEventWindowsOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, GetParam(), Batches);
}

INSTANTIATE_TEST_SUITE_P(Batch, EventWindowPixelsTest, ::testing::Range(std::size_t{0}, Batches));
} // namespace
} // namespace Client::Tests

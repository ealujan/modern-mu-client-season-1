#include "Core/PixelSize.h"
#include "Events/EventWindowView.h"
#include "support/GoldenDir.h"
#include "support/EventDocuments.h"
#include "support/EventScenes.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <functional>
#include <string>
#include <vector>

// The event NPC windows and the chips' window drawn by season1's documents are the ported ones, pixel for pixel: each
// recorded state, at both sizes, on OpenGL and on SDL GPU.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 4;
constexpr std::size_t ChipBatches = 8;

class EventWindowPixelsTest : public PortedPixelsTest, public ::testing::WithParamInterface<std::size_t>
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load(RecordedDataDir() / "events", EventArtSlots);
    }

    // The NPC states from `first`, every `step`.
    void ExpectTheSamePixelsOn(Core::PixelSize screen, std::size_t first, std::size_t step)
    {
        const std::vector<EventNpcShown> states = ShownNpcViews(screen);
        ASSERT_EQ(states.size(), 18u);
        Targets(screen,
                [&](ParityTargets& targets)
                {
                    for (std::size_t index = first; index < states.size(); index += step)
                    {
                        const EventNpcShown& state = states[index];
                        ExpectTheState(targets, screen, state.state, state.layer, {.npc = &state.view});
                    }
                });
    }

    // The chips' states from `first`, every `step`.
    void ExpectTheSameChipPixelsOn(Core::PixelSize screen, std::size_t first, std::size_t step)
    {
        const std::vector<EventChipShown> states = ShownChipViews(screen);
        ASSERT_EQ(states.size(), 40u);
        Targets(screen,
                [&](ParityTargets& targets)
                {
                    for (std::size_t index = first; index < states.size(); index += step)
                    {
                        const EventChipShown& state = states[index];
                        ExpectTheState(targets, screen, state.state, Events::EventWindowLayer::Chips,
                                       {.chips = &state.view});
                    }
                });
    }

private:
    void Targets(Core::PixelSize screen, const std::function<void(ParityTargets&)>& compare)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        compare(targets);
        targets.Close();
    }

    void ExpectTheState(ParityTargets& targets, Core::PixelSize screen, const std::string& name,
                        Events::EventWindowLayer layer, const Events::EventWindowViews& views)
    {
        SCOPED_TRACE(std::format("{} at {}", name, screen.width));
        EventWindowsRig windows(screen);
        ASSERT_NE(windows.windows, nullptr);
        const Events::EventWindowPorts ports = windows.Ports();
        const std::string key = std::format("{}x{} {}", screen.width, screen.height, name);
        ExpectTheSameFrames(targets, windows.documents, key, [&] { ports.show(layer, views); });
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

// The chips' 40 states, in twice the batches.
class EventChipPixelsTest : public EventWindowPixelsTest
{
};

TEST_P(EventChipPixelsTest, TheDocumentDrawsTheChipsWindowOfThePortedGameAt1024x768)
{
    ExpectTheSameChipPixelsOn(Xga, GetParam(), ChipBatches);
}

TEST_P(EventChipPixelsTest, TheDocumentDrawsTheChipsWindowOfThePortedGameAt1920x1080)
{
    ExpectTheSameChipPixelsOn(FullHd, GetParam(), ChipBatches);
}

INSTANTIATE_TEST_SUITE_P(Batch, EventChipPixelsTest, ::testing::Range(std::size_t{0}, ChipBatches));
} // namespace
} // namespace Client::Tests

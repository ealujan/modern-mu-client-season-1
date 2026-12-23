#include "Core/PixelSize.h"
#include "support/BarArt.h"
#include "support/ParityPictures.h"
#include "support/PetDocuments.h"
#include "support/ScopedInterfaceScale.h"
#include "support/PortedPixels.h"
#include "support/CharacterScenes.h"

#include <cstddef>
#include <gtest/gtest.h>

#include <format>
#include <string>
#include <vector>

// The pet window and the raven's label drawn by season1's documents are the ported ones, pixel for pixel: each recorded
// state, at both sizes, on OpenGL and on SDL GPU.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

class PetPixelsTest : public PortedPixelsTest
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load("pet", PetArtSlots);
    }

    // The states from `first`, every `step`.
    void ExpectTheSamePixelsOn(Core::PixelSize screen, std::size_t first, std::size_t step)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        const std::vector<FamilyState> states = PetStates();
        for (std::size_t index = first; index < states.size(); index += step)
        {
            const FamilyState& state = states[index];
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const ScopedInterfaceScale scale(state.interfacePercent);
            PetWindowsRig windows(screen);
            ASSERT_NE(windows.pet, nullptr);
            CharacterScene scene(m_data);
            const std::string key = std::format("{}x{} {} pet", screen.width, screen.height, state.name);
            ExpectTheSameFrames(targets, windows.documents, key,
                                [&]
                                {
                                    const auto shown = DrawThePetState(scene, state, screen, windows.Ports());
                                    EXPECT_TRUE(shown.HasValue()) << shown.Error();
                                });
        }
        targets.Close();
    }
};

TEST_F(PetPixelsTest, TheDocumentsDrawThePetOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, 0, 1);
}

TEST_F(PetPixelsTest, TheDocumentsDrawThePetOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, 0, 1);
}
} // namespace
} // namespace Client::Tests

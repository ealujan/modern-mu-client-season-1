#include "Core/PixelSize.h"
#include "support/BarArt.h"
#include "support/CharacterDocuments.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"
#include "support/CharacterScenes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <format>
#include <string>

// The character window drawn by season1's document is the ported window, pixel for pixel (the spec's "0 pixels of
// difference"): each recorded state, at both sizes, on OpenGL and on SDL GPU. The vertex checks of
// test_season1_character cannot see it when the GUI places or colors the same vertices a hair apart.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

class CharacterPixelsTest : public PortedPixelsTest
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load(RecordedDataDir() / "character", CharacterArtSlots);
    }

    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        CharacterDocuments windows(screen);
        ASSERT_NE(windows.character, nullptr);
        for (const FamilyState& state : CharacterStates())
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            CharacterScene scene(m_data);
            const std::string key = std::format("{}x{} {} character", screen.width, screen.height, state.name);
            ExpectTheSameFrames(targets, windows.documents, key,
                                [&]
                                {
                                    const auto shown = DrawTheCharacterState(scene, state, screen, windows.Ports());
                                    EXPECT_TRUE(shown.HasValue()) << shown.Error();
                                });
        }
        targets.Close();
    }
};

TEST_F(CharacterPixelsTest, TheDocumentDrawsTheCharacterOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn(Xga);
}

TEST_F(CharacterPixelsTest, TheDocumentDrawsTheCharacterOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd);
}
} // namespace
} // namespace Client::Tests

#include "I18n/Catalog.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "support/FrontEndScenes.h"
#include "support/FrontEndScripts.h"
#include "support/LongTexts.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <ostream>
#include <string>
#include <string_view>

// The player changes the language in the options of the login or the selection, with their windows as they were.
namespace Client::Tests
{
namespace
{
struct FrontEndPlace
{
    std::string_view name;
    FrontEndScreen screen = FrontEndScreen::Login;
    void (*take)(FrontEndScene& scene) = nullptr;
};

void PrintTo(const FrontEndPlace& place, std::ostream* out)
{
    *out << place.name;
}

// Another language: each text with a tail of this many letters.
constexpr std::size_t Tail = 4;

class FrontEndLanguage : public ::testing::TestWithParam<FrontEndPlace>
{
};

// The next frame is, whole, the one of a scene that was in the new language from its start: its texts, the windows'
// state, the rand() and the packets.
TEST_P(FrontEndLanguage, AChangedSceneIsAsOneStartedInTheLanguage)
{
    std::string asStarted;
    // One scene at a time: RmlUi has one state per process.
    {
        FrontEndScene started(GetParam().screen, Wide);
        ASSERT_TRUE(started.Data().text.has_value());
        const I18n::Catalog catalog = LongerCatalogOf(*started.Data().text, Tail);
        started.Data().text->Translate(&catalog);
        ASSERT_NO_FATAL_FAILURE(GetParam().take(started));
        asStarted = started.FrameLine("after");
    }
    FrontEndScene changed(GetParam().screen, Wide);
    ASSERT_NO_FATAL_FAILURE(GetParam().take(changed));
    const I18n::Catalog catalog = LongerCatalogOf(*changed.Data().text, Tail);

    ASSERT_NO_FATAL_FAILURE(changed.ChangeTheLanguage(catalog));

    EXPECT_EQ(changed.FrameLine("after"), asStarted);
}

INSTANTIATE_TEST_SUITE_P(
    FrontEnd, FrontEndLanguage,
    ::testing::Values(FrontEndPlace{"TheList", FrontEndScreen::Login, &AtTheList},
                      FrontEndPlace{"AChosenGroup", FrontEndScreen::Login, &AtTheGroup},
                      FrontEndPlace{"TheAccountWindow", FrontEndScreen::Login, &AtTheTypedAccount},
                      FrontEndPlace{"TheLoginsEscapeWindow", FrontEndScreen::Login, &AtTheLoginEscapeWindow},
                      FrontEndPlace{"TheCharacters", FrontEndScreen::Selection, &AtTheSelection},
                      FrontEndPlace{"AChosenCharacter", FrontEndScreen::Selection, &AtAChosenCharacter},
                      FrontEndPlace{"TheCreateWindow", FrontEndScreen::Selection, &AtTheNamedCreateWindow},
                      FrontEndPlace{"TheSelectionsEscapeWindow", FrontEndScreen::Selection,
                                    &AtTheSelectionEscapeWindow}),
    [](const ::testing::TestParamInfo<FrontEndPlace>& place) { return std::string(place.param.name); });
} // namespace
} // namespace Client::Tests

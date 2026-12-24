#include "Gui/OptionsSettings.h"

#include <gtest/gtest.h>

#include <functional>
#include <ostream>
#include <string>
#include <vector>

// 0x644730: each option the old windows changed writes its global (CL8, milestone 8).
namespace Client::GameGui
{
namespace
{
using Kind = OptionsEvent::Kind;

// An event and what it leaves in the default settings.
struct OptionRow
{
    std::string name;
    OptionsEvent event;
    std::function<bool(const OptionsSettings&)> written;
};

void PrintTo(const OptionRow& row, std::ostream* out)
{
    *out << row.name;
}

std::vector<OptionRow> OptionRows()
{
    return {
        {"AutoAttackOff",
         {.kind = Kind::AutoAttack, .value = 0},
         [](const OptionsSettings& s) { return !s.autoAttack; }},
        {"NoticeSoundOn",
         {.kind = Kind::NoticeSound, .value = 1},
         [](const OptionsSettings& s) { return s.noticeSound; }},
        {"SlidesOff", {.kind = Kind::SlidesOn, .value = 0}, [](const OptionsSettings& s) { return !s.slidesOn; }},
        {"Volume", {.kind = Kind::Volume, .value = 6}, [](const OptionsSettings& s) { return s.volume == 6; }},
        {"Glow", {.kind = Kind::GlowDetail, .value = 3}, [](const OptionsSettings& s) { return s.glowDetail == 3; }},
    };
}

class EveryOption : public ::testing::TestWithParam<OptionRow>
{
};

TEST_P(EveryOption, WritesItsGlobal)
{
    OptionsSettings settings;

    ApplyOption(settings, GetParam().event);

    EXPECT_TRUE(GetParam().written(settings));
}

INSTANTIATE_TEST_SUITE_P(OptionsSettings, EveryOption, ::testing::ValuesIn(OptionRows()),
                         [](const ::testing::TestParamInfo<OptionRow>& row) { return row.param.name; });

// 0x64480a: the glow keeps the value's low byte.
TEST(ApplyOptionTest, TheGlowKeepsTheLowByte)
{
    OptionsSettings settings;

    ApplyOption(settings, {.kind = Kind::GlowDetail, .value = 0x102});

    EXPECT_EQ(settings.glowDetail, 2);
}

// A checkbox is on for any value but 0.
TEST(ApplyOptionTest, AnyValueButZeroTurnsACheckOn)
{
    OptionsSettings settings;

    ApplyOption(settings, {.kind = Kind::NoticeSound, .value = 2});

    EXPECT_TRUE(settings.noticeSound);
}
} // namespace
} // namespace Client::GameGui

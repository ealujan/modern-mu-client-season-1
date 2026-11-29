#include "Checks/RunChecks.h"

#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Document/DocumentFile.h"
#include "editor/support/CheckHelpers.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <string_view>
#include <vector>

namespace
{
using Client::Checks::FilePlace;
using Client::Checks::ObjectPlace;
using Client::Checks::Place;
using Client::Checks::RunChecks;
using Client::Checks::Severity;
using Client::Document::FileKind;
using Client::Tests::CodesOf;
using Client::Tests::SmallInstall;
namespace Codes = Client::Checks::Codes;

TEST(ObjectChecksTest, ATypeWithoutAModelIsReported)
{
    auto state = SmallInstall();
    state.worlds.at(1).objects->objects[0].type = 60;

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::ObjectModelMissing});
    EXPECT_EQ(findings[0].place, Place(ObjectPlace{1, 0}));
    EXPECT_EQ(findings[0].severity, Severity::Warning);
}

TEST(ObjectChecksTest, ANegativeTypeHasNoModel)
{
    auto state = SmallInstall();
    state.worlds.at(1).objects->objects[1].type = -515;

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::ObjectModelMissing});
    EXPECT_EQ(findings[0].place, Place(ObjectPlace{1, 1}));
}

TEST(ObjectChecksTest, AnObjectOutsideTheGridIsReported)
{
    auto state = SmallInstall();
    state.worlds.at(1).objects->objects[1].position[1] = 30000.0f;

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::ObjectOutsideGrid});
    EXPECT_EQ(findings[0].place, Place(ObjectPlace{1, 1}));
    EXPECT_EQ(findings[0].severity, Severity::Warning);
}

TEST(ObjectChecksTest, MoreObjectsThanTheCountHoldsAreReported)
{
    constexpr std::size_t MoreThanAnInt16 = 32768;
    auto state = SmallInstall();
    auto& objects = state.worlds.at(1).objects->objects;
    objects.resize(MoreThanAnInt16, objects[0]);

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::TooManyObjects});
    EXPECT_EQ(findings[0].place, Place(FilePlace{{FileKind::Objects, 1}}));
    EXPECT_EQ(findings[0].severity, Severity::Error);
}
} // namespace

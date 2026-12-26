#include "Core/PixelSize.h"
#include "support/DamageScenes.h"
#include "support/GuiParity.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The damage numbers (over the world Task 8): their recording and their view.
namespace
{
using Client::Tests::DamageRecord;

constexpr std::string_view QuadsHeader =
    "The damage numbers of each state (support/DamageScenes.h) as DrawDamage of 8f0f3576 drew them, at 1024 x 768 and\n"
    "1920 x 1080, rand() seeded with 1 before each state's first packet. After a \"case\": the draw's pass (GL "
    "viewport\n"
    "and projection), the view of the frame's world pass, the mode, the batch's fog if it had one, the live numbers\n"
    "of the pool (slot, number, size, place, light, timer, rise, speed) and each quad drawn (x y z u v r g b a of its\n"
    "four corners, in eye space: left-bottom, right-bottom, right-top, left-top). Floats are their bits.";
constexpr std::string_view HandOffHeader =
    "The batch around the draw of the numbers of each case of quads.txt. \"in\" is read from the draw's first\n"
    "operation: only its texture, space, depth test and texture env are those of before the draw, which overwrites\n"
    "the rest (\"-\" or the default here). \"out\" is the state of the flush's last range.";

const DamageRecord* Find(const std::vector<DamageRecord>& records, std::string_view name)
{
    const auto found =
        std::ranges::find_if(records, [name](const DamageRecord& record) { return record.name == name; });
    return found == records.end() ? nullptr : &*found;
}

std::vector<std::string> QuadsOf(const DamageRecord& record)
{
    std::vector<std::string> lines = Client::Tests::DamageQuadLines({record});
    std::erase_if(lines, [](const std::string& line) { return !line.starts_with("quad"); });
    return lines;
}

void EachStateDrawsItsOwn(const std::vector<DamageRecord>& records)
{
    std::map<std::vector<std::string>, std::string> seen;
    for (const DamageRecord& record : records)
    {
        const auto [at, added] = seen.try_emplace(QuadsOf(record), record.name);
        EXPECT_TRUE(added) << record.name << " draws as " << at->second;
    }
}

// What each state is named for.
void EachStateReachesWhatItIsNamedFor(const std::vector<DamageRecord>& records)
{
    const auto quads = [&records](std::string_view name) { return Find(records, name)->quads.size(); };
    const auto numbers = [&records](std::string_view name) { return Find(records, name)->input.numbers.size(); };
    const auto first = [&records](std::string_view name) { return Find(records, name)->quads.at(0).at(0); };
    EXPECT_EQ(numbers("doble"), 3u);
    EXPECT_EQ(numbers("critico"), 4u);
    EXPECT_TRUE(std::ranges::any_of(Find(records, "doble")->input.numbers,
                                    [](const auto& pooled) { return pooled.number.light.z < 0.0f; }));
    EXPECT_EQ(numbers("cien"), 100u);
    EXPECT_EQ(quads("cien"), 400u);
    EXPECT_EQ(quads("cinco-cifras"), 5u);
    EXPECT_EQ(quads("fallo-blanco"), 1u);
    EXPECT_EQ(quads("sin-numeros"), 0u);
    EXPECT_EQ(first("recien-nacido").color.alpha, 4.0f);
    EXPECT_LT(first("por-morir").color.alpha, 0.05f);
    EXPECT_EQ(Find(records, "tamano-15")->input.numbers.at(0).number.scale, 15.0f);
    EXPECT_EQ(Find(records, "tamano-grande")->input.numbers.at(0).number.scale, 20.0f);
    EXPECT_FALSE(Find(records, "niebla-fuera")->input.numbers.empty());
    EXPECT_TRUE(Find(records, "niebla-fuera")->input.fog.has_value());
    EXPECT_FALSE(Find(records, "golpe-0-otro")->input.fog.has_value());
    // Kalima draws them once, in its second pass, over 300: its floor is at 237 or higher.
    EXPECT_EQ(Find(records, "kalima")->input.mode, 2);
    EXPECT_GT(Find(records, "kalima")->input.numbers.at(0).number.position.z, 300.0f);
    for (const DamageRecord& record : records)
        EXPECT_EQ(record.quads.empty(), record.name == "sin-numeros") << record.name;
}

// The files hold both screens, as played together when they are recorded; each case compares its own.
void CompareTheScreen(Client::Core::PixelSize screen)
{
    const std::vector<DamageRecord> played = Client::Tests::DrawnDamageStates(screen);
    ASSERT_EQ(played.size(), Client::Tests::DamageStates().size());
    EachStateReachesWhatItIsNamedFor(played);
    EachStateDrawsItsOwn(played);
    std::vector<DamageRecord> recorded = Client::Tests::ReadDamageRecords();
    std::erase_if(recorded, [screen](const DamageRecord& record) { return record.screen != screen; });
    EXPECT_EQ(Client::Tests::DamageQuadLines(played), Client::Tests::DamageQuadLines(recorded));
    EXPECT_EQ(Client::Tests::DamageHandOffLines(played), Client::Tests::DamageHandOffLines(recorded));
}

void Record()
{
    std::vector<DamageRecord> all;
    for (const Client::Core::PixelSize screen : Client::Tests::DamageScreens)
    {
        for (DamageRecord& record : Client::Tests::DrawnDamageStates(screen))
            all.push_back(std::move(record));
    }
    Client::Tests::WriteLines(Client::Tests::DamageData("quads.txt"), Client::Tests::DamageQuadLines(all), QuadsHeader);
    Client::Tests::WriteLines(Client::Tests::DamageData("handoff.txt"), Client::Tests::DamageHandOffLines(all),
                              HandOffHeader);
    Client::Tests::FailBecauseRecorded(Client::Tests::DamageData("quads.txt"));
}

class DamageRecordingTest : public ::testing::TestWithParam<std::size_t>
{
};

TEST_P(DamageRecordingTest, TheRecordedNumbersAreThePortedOnes)
{
    if (!Client::Tests::RecordingGuiData())
        CompareTheScreen(Client::Tests::DamageScreens[GetParam()]);
    else if (GetParam() == 0)
        Record();
}

INSTANTIATE_TEST_SUITE_P(Screens, DamageRecordingTest, ::testing::Values(std::size_t{0}, std::size_t{1}),
                         [](const ::testing::TestParamInfo<std::size_t>& param)
                         { return param.param == 0 ? std::string("At1024") : std::string("At1920"); });
} // namespace

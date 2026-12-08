#include "Math/OriginalRetainedMath.h"
#include "Math/X87Trigonometry.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

namespace
{
namespace Math = Client::Math;

// Puts the model back whatever a test chose.
class X87TrigonometryTest : public ::testing::Test
{
protected:
    void TearDown() override
    {
        Math::UseTrigonometrySource(Math::TrigonometrySource::Model);
    }
};

double AsDouble(const Math::Detail::Retained64& value)
{
    return std::ldexp(static_cast<double>(value.significand), value.exponent) * (value.negative ? -1.0 : 1.0);
}

// The engine starts on the model: tests and goldens keep the same bits on every CPU. The game chooses x87 at startup.
TEST_F(X87TrigonometryTest, TheEngineStartsOnTheModel)
{
    EXPECT_EQ(Math::CurrentTrigonometrySource(), Math::TrigonometrySource::Model);
}

// FSIN and FCOS are within an ulp of 64 bits for |x| <= pi/4; their exact bits depend on the CPU.
TEST_F(X87TrigonometryTest, TheCpuGivesTheSineAndCosineNearTheModel)
{
    if (!Math::HasX87Trigonometry())
        GTEST_SKIP() << "no x87 in this build";
    for (const double argument : {0.25, -0.5, 0.75, 1e-10, -0x1.921fb54442d18p-1})
    {
        for (const bool cosine : {false, true})
        {
            SCOPED_TRACE(argument);
            const std::optional<Math::Detail::Retained64> x87 = Math::Detail::X87SineOrCosine(argument, cosine);
            ASSERT_TRUE(x87.has_value());
            const double model = AsDouble(Math::Detail::ExactRetainedSineOrCosine(argument, cosine));
            const double cpu = AsDouble(*x87);
            EXPECT_LE(std::abs(cpu - model), std::abs(model) * 0x1p-52);
        }
    }
}

TEST_F(X87TrigonometryTest, ZerosAndTheDomainAreTheModels)
{
    if (!Math::HasX87Trigonometry())
        GTEST_SKIP() << "no x87 in this build";
    const auto negativeZero = Math::Detail::X87SineOrCosine(-0.0, false);
    ASSERT_TRUE(negativeZero.has_value());
    EXPECT_EQ(negativeZero->significand, 0U);
    EXPECT_TRUE(negativeZero->negative);
    const auto one = Math::Detail::X87SineOrCosine(0.0, true);
    ASSERT_TRUE(one.has_value());
    EXPECT_EQ(one->significand, std::uint64_t{1} << 63);
    EXPECT_EQ(one->exponent, -63);
    EXPECT_FALSE(Math::Detail::X87SineOrCosine(std::numeric_limits<double>::quiet_NaN(), false).has_value());
    EXPECT_FALSE(Math::Detail::X87SineOrCosine(std::numeric_limits<double>::infinity(), true).has_value());
    EXPECT_FALSE(Math::Detail::X87SineOrCosine(0x1p63, false).has_value());
}

// FPATAN of the quotient over one is within an ulp of 64 bits of the model's atan: times 180/pi to a double, as
// AtanDegreesProductPC53, within two ulps of 53 bits.
TEST_F(X87TrigonometryTest, TheCpuGivesTheArctangentNearTheModel)
{
    if (!Math::HasX87Trigonometry())
        GTEST_SKIP() << "no x87 in this build";
    for (const double quotient : {0.5, -1.0, 7.0 / -11.0, 1e-12, -3.5e7, 2.0})
    {
        SCOPED_TRACE(quotient);
        const std::optional<Math::Detail::Retained64> x87 = Math::Detail::X87Arctangent(quotient);
        ASSERT_TRUE(x87.has_value());
        const double model = Math::Detail::AtanDegreesProductPC53(quotient);
        Math::UseTrigonometrySource(Math::TrigonometrySource::X87);
        const double cpu = Math::Detail::AtanDegreesProductPC53(quotient);
        Math::UseTrigonometrySource(Math::TrigonometrySource::Model);
        EXPECT_LE(std::abs(cpu - model), std::abs(model) * 0x1p-51);
    }
    EXPECT_FALSE(Math::Detail::X87Arctangent(std::numeric_limits<double>::infinity()).has_value());
    EXPECT_FALSE(Math::Detail::X87Arctangent(std::numeric_limits<double>::quiet_NaN()).has_value());
}

// With the CPU chosen, every product of the sine comes from FSIN; with the model back, from the model again.
TEST_F(X87TrigonometryTest, TheChosenSourceFeedsTheProducts)
{
    if (!Math::HasX87Trigonometry())
        GTEST_SKIP() << "no x87 in this build";
    // FSIN reduces with a 66-bit pi: next to pi its sine is far from the model's.
    constexpr double NearPi = 0x1.921fb54442d18p+1;
    const auto x87 = Math::Detail::X87SineOrCosine(NearPi, false);
    ASSERT_TRUE(x87.has_value());
    const std::optional<double> fromTheCpu = Math::Detail::RetainedProductPC53(*x87, 1.0f);
    const std::optional<double> fromTheModel = Math::Detail::SineProductPC53(NearPi, 1.0f);
    ASSERT_TRUE(fromTheCpu.has_value());
    ASSERT_TRUE(fromTheModel.has_value());
    Math::UseTrigonometrySource(Math::TrigonometrySource::X87);
    EXPECT_EQ(Math::Detail::SineProductPC53(NearPi, 1.0f), fromTheCpu);
    Math::UseTrigonometrySource(Math::TrigonometrySource::Model);
    EXPECT_EQ(Math::Detail::SineProductPC53(NearPi, 1.0f), fromTheModel);
}
} // namespace

#include "Audio/VoicePicker.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>

#include <glm/ext/vector_float3.hpp>

namespace Client::Audio
{
namespace
{
constexpr glm::vec3 Here{1000.0f, 1000.0f, 0.0f};
constexpr glm::vec3 FarAway{1500.0f, 1000.0f, 0.0f};

TEST(VoicePickerTest, NoOriginUsesTheFirstVoice)
{
    const std::array<VoiceState, 3> voices{VoiceState{true, Here}, VoiceState{}, VoiceState{}};

    EXPECT_EQ(PickVoice(voices, std::nullopt, false, 1), std::optional<std::size_t>(0));
}

TEST(VoicePickerTest, ALoopUsesTheFirstVoice)
{
    const std::array<VoiceState, 2> voices{VoiceState{true, Here}, VoiceState{}};

    EXPECT_EQ(PickVoice(voices, FarAway, true, 1), std::optional<std::size_t>(0));
}

TEST(VoicePickerTest, OneVoiceIsAlwaysTheFirst)
{
    const std::array<VoiceState, 1> voices{VoiceState{true, Here}};

    EXPECT_EQ(PickVoice(voices, FarAway, false, 0), std::optional<std::size_t>(0));
}

TEST(VoicePickerTest, TwoPlacesGetTwoVoices)
{
    const std::array<VoiceState, 2> voices{VoiceState{true, Here}, VoiceState{}};

    EXPECT_EQ(PickVoice(voices, FarAway, false, 1), std::optional<std::size_t>(1));
}

TEST(VoicePickerTest, ASourceAskingEveryStepKeepsOneCopy)
{
    const std::array<VoiceState, 2> voices{VoiceState{true, Here}, VoiceState{}};
    const glm::vec3 aStepLater = Here + glm::vec3{30.0f, 0.0f, 0.0f};

    EXPECT_EQ(PickVoice(voices, aStepLater, false, 1), std::nullopt);
}

TEST(VoicePickerTest, AFloodPlaysAtMostTheVoices)
{
    const std::array<VoiceState, 2> voices{VoiceState{true, Here}, VoiceState{true, FarAway}};
    const glm::vec3 elsewhere{3000.0f, 3000.0f, 0.0f};

    EXPECT_EQ(PickVoice(voices, elsewhere, false, 0), std::nullopt);
}

TEST(VoicePickerTest, ItRotatesFromNext)
{
    const std::array<VoiceState, 4> voices{VoiceState{}, VoiceState{true, Here}, VoiceState{}, VoiceState{}};

    EXPECT_EQ(PickVoice(voices, FarAway, false, 2), std::optional<std::size_t>(2));
    EXPECT_EQ(PickVoice(voices, FarAway, false, 1), std::optional<std::size_t>(2));
    EXPECT_EQ(PickVoice(voices, FarAway, false, 7), std::optional<std::size_t>(3));
}

TEST(VoicePickerTest, ACopyWithoutAnOriginIsNotTheSameSource)
{
    const std::array<VoiceState, 2> voices{VoiceState{true, std::nullopt}, VoiceState{}};

    EXPECT_EQ(PickVoice(voices, Here, false, 0), std::optional<std::size_t>(1));
}

TEST(VoicePickerTest, NoVoicesPickNothing)
{
    EXPECT_EQ(PickVoice({}, Here, false, 0), std::nullopt);
}
} // namespace
} // namespace Client::Audio

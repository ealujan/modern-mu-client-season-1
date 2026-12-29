#include "Kernel/WorldTextQueue.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace
{
using Client::Kernel::QueueWorldText;
using Client::Kernel::WorldTextQueue;
using Client::Kernel::WorldTextSize;

TEST(WorldTextQueueTest, AShortTextIsKeptWithItsPosition)
{
    WorldTextQueue queue;

    QueueWorldText(queue, "Gate", glm::vec3(1.0f, 2.0f, 3.0f));

    ASSERT_EQ(queue.size(), 1U);
    EXPECT_EQ(queue.front().text, "Gate");
    EXPECT_EQ(queue.front().position, glm::vec3(1.0f, 2.0f, 3.0f));
}

// 0x4381f0 copies the 0x10 dwords whatever the text's length: 64 letters, in either encoding.
TEST(WorldTextQueueTest, ALongTextKeepsItsFirstSixtyFourLetters)
{
    WorldTextQueue queue;
    const std::string start(WorldTextSize - 1, 'a');

    QueueWorldText(queue, start + "aaaaaaaa", glm::vec3(0.0f));
    QueueWorldText(queue, start + "\xf1\xf1", glm::vec3(0.0f));
    QueueWorldText(queue, start + "ññ", glm::vec3(0.0f));

    ASSERT_EQ(queue.size(), 3U);
    EXPECT_EQ(queue[0].text, start + "a");
    EXPECT_EQ(queue[1].text, start + "\xf1");
    EXPECT_EQ(queue[2].text, start + "ñ");
}

TEST(WorldTextQueueTest, ANewTextGoesToTheEndOfTheQueue)
{
    WorldTextQueue queue;

    QueueWorldText(queue, "first", glm::vec3(0.0f));
    QueueWorldText(queue, "second", glm::vec3(0.0f));

    ASSERT_EQ(queue.size(), 2U);
    EXPECT_EQ(queue.back().text, "second");
}
} // namespace

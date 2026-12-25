#include "Render/Gpu/GpuTextureTable.h"

#include "Core/Expected.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/TextureSlot.h"
#include "support/GpuTestContext.h"

#include <SDL3/SDL_gpu.h>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
using Data::Textures::Filter;
using Data::Textures::LoadedTexture;
using Data::Textures::PixelFormat;
using Data::Textures::Sampling;
using Data::Textures::Texture;
using Data::Textures::Wrap;

constexpr std::uint16_t SlotSeven = 7;
// 2048 × 2048 RGBA is 16 MiB: four staging slots' worth, so it goes up in bands.
constexpr std::uint32_t BigSide = 2048;
// The first slot of the small textures that are loaded one by one between two frames.
constexpr std::uint16_t FirstSmall = 20;
constexpr int SmallSide = 4;
constexpr std::size_t SmallBytes = std::size_t{SmallSide} * SmallSide * 4;

std::vector<std::uint8_t> SmallPixels(std::uint16_t slot)
{
    return std::vector<std::uint8_t>(SmallBytes, static_cast<std::uint8_t>(slot));
}

LoadedTexture Rgba(std::uint16_t slot, int width, int height, std::vector<std::uint8_t> pixels, Sampling sampling = {})
{
    Texture texture{.width = width,
                    .height = height,
                    .textureWidth = width,
                    .textureHeight = height,
                    .format = PixelFormat::Rgba,
                    .pixels = std::move(pixels)};
    return LoadedTexture{.slot = slot, .sampling = sampling, .texture = std::move(texture)};
}

class GpuTextureTableTest : public Tests::GpuWindowTest
{
protected:
    // Opens the device and the table; false when the test must return (skipped or failed).
    [[nodiscard]] bool OpenTable()
    {
        GpuDeviceOptions options;
        options.validation = true;
        m_device = OpenDevice(options);
        if (m_device == nullptr)
        {
            return false;
        }
        Core::Expected<std::unique_ptr<GpuTextureTable>, std::string> table = GpuTextureTable::Create(*m_device);
        EXPECT_TRUE(table.HasValue()) << (table.HasValue() ? "" : table.Error());
        if (!table.HasValue())
        {
            return false;
        }
        m_table = std::move(table).Value();
        return true;
    }

    void TearDown() override
    {
        m_table.reset();
        m_device.reset();
        GpuWindowTest::TearDown();
    }

    // Sends what the loads left waiting, as a frame does before it draws.
    void SendPending()
    {
        const Core::Expected<void, std::string> sent = m_table->SendPending();
        EXPECT_TRUE(sent.HasValue()) << (sent.HasValue() ? "" : sent.Error());
    }

    // `count` textures of 4 × 4 from slot FirstSmall on, each in its own Load and filled with its slot's number.
    void LoadSmall(std::size_t count)
    {
        for (std::size_t index = 0; index < count; ++index)
        {
            const auto slot = static_cast<std::uint16_t>(FirstSmall + index);
            const std::array loaded{Rgba(slot, SmallSide, SmallSide, SmallPixels(slot))};
            const Core::Expected<void, std::string> result = m_table->Load(loaded);
            EXPECT_TRUE(result.HasValue()) << (result.HasValue() ? "" : result.Error());
        }
    }

    void ExpectSmall(std::size_t count) const
    {
        for (std::size_t index = 0; index < count; ++index)
        {
            const auto slot = static_cast<std::uint16_t>(FirstSmall + index);
            EXPECT_EQ(Download(m_table->Find(TextureSlot{slot})), SmallPixels(slot)) << "slot " << slot;
        }
    }

    [[nodiscard]] std::vector<std::uint8_t> Download(const std::shared_ptr<const GpuTexture>& texture) const
    {
        return Tests::DownloadTexture(m_device->Device(), texture->Binding().texture, texture->Width(),
                                      texture->Height());
    }

    std::unique_ptr<GpuDevice> m_device;
    std::unique_ptr<GpuTextureTable> m_table;
};

LoadedTexture SolidRgba(std::uint16_t slot, std::uint8_t value, Sampling sampling = {})
{
    return Rgba(slot, 1, 1, {value, value, value, value}, sampling);
}

const std::vector<std::uint8_t> FourPixels{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 10, 20, 30, 40};

TEST_F(GpuTextureTableTest, LoadsAndFindsATexture)
{
    if (!OpenTable())
    {
        return;
    }
    const std::array loaded{Rgba(SlotSeven, 2, 2, FourPixels)};

    ASSERT_TRUE(m_table->Load(loaded).HasValue());
    SendPending();

    const std::shared_ptr<const GpuTexture> found = m_table->Find(TextureSlot{SlotSeven});
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->Width(), 2U);
    EXPECT_EQ(found->Height(), 2U);
    EXPECT_EQ(Download(found), FourPixels);
}

TEST_F(GpuTextureTableTest, KeepsAReplacedTextureWhileItIsHeld)
{
    if (!OpenTable())
    {
        return;
    }
    const std::array first{Rgba(SlotSeven, 2, 2, FourPixels)};
    ASSERT_TRUE(m_table->Load(first).HasValue());
    const std::shared_ptr<const GpuTexture> held = m_table->Find(TextureSlot{SlotSeven});

    const std::array second{SolidRgba(SlotSeven, 9)};
    ASSERT_TRUE(m_table->Load(second).HasValue());
    SendPending();

    EXPECT_EQ(Download(held), FourPixels);
    EXPECT_EQ(Download(m_table->Find(TextureSlot{SlotSeven})), (std::vector<std::uint8_t>{9, 9, 9, 9}));
}

TEST_F(GpuTextureTableTest, ReleasesASlot)
{
    if (!OpenTable())
    {
        return;
    }
    const std::array loaded{SolidRgba(SlotSeven, 1)};
    ASSERT_TRUE(m_table->Load(loaded).HasValue());

    m_table->Release(TextureSlot{SlotSeven});

    EXPECT_EQ(m_table->Find(TextureSlot{SlotSeven}), nullptr);
}

TEST_F(GpuTextureTableTest, UploadsATextureLargerThanAStagingSlotInBands)
{
    if (!OpenTable())
    {
        return;
    }
    std::vector<std::uint8_t> gradient(static_cast<std::size_t>(BigSide) * BigSide * 4);
    for (std::size_t index = 0; index < gradient.size(); ++index)
    {
        gradient[index] = static_cast<std::uint8_t>((index * 31 + index / 4099) % 251);
    }
    const std::array loaded{Rgba(SlotSeven, BigSide, BigSide, gradient)};

    ASSERT_TRUE(m_table->Load(loaded).HasValue());
    SendPending();

    EXPECT_TRUE(Download(m_table->Find(TextureSlot{SlotSeven})) == gradient);
}

TEST_F(GpuTextureTableTest, UploadsAnOzjAsRgba)
{
    if (!OpenTable())
    {
        return;
    }
    const std::vector<std::uint8_t> rgb{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18};
    Texture texture{
        .width = 3, .height = 2, .textureWidth = 3, .textureHeight = 2, .format = PixelFormat::Rgb, .pixels = rgb};
    const std::array loaded{LoadedTexture{.slot = SlotSeven, .sampling = {}, .texture = std::move(texture)}};

    ASSERT_TRUE(m_table->Load(loaded).HasValue());
    SendPending();

    const std::vector<std::uint8_t> expected{1,  2,  3,  255, 4,  5,  6,  255, 7,  8,  9,  255,
                                             10, 11, 12, 255, 13, 14, 15, 255, 16, 17, 18, 255};
    EXPECT_EQ(Download(m_table->Find(TextureSlot{SlotSeven})), expected);
}

TEST_F(GpuTextureTableTest, SharesFourSamplers)
{
    if (!OpenTable())
    {
        return;
    }
    constexpr std::uint16_t Count = 40;
    std::vector<LoadedTexture> loaded;
    for (std::uint16_t index = 0; index < Count; ++index)
    {
        const Sampling sampling{.filter = index % 2 == 0 ? Filter::Nearest : Filter::Linear,
                                .wrap = index % 4 < 2 ? Wrap::Clamp : Wrap::Repeat};
        loaded.push_back(SolidRgba(index, static_cast<std::uint8_t>(index), sampling));
    }
    ASSERT_TRUE(m_table->Load(loaded).HasValue());

    std::set<SDL_GPUSampler*> samplers;
    for (std::uint16_t index = 0; index < Count; ++index)
    {
        samplers.insert(m_table->Find(TextureSlot{index})->Binding().sampler);
    }
    EXPECT_EQ(samplers.size(), 4U);
}

TEST_F(GpuTextureTableTest, NamesTheSlotOfAFailedLoad)
{
    if (!OpenTable())
    {
        return;
    }
    // SDL's limit for a 2D texture is 16384 per side.
    const std::array loaded{Rgba(SlotSeven, 16385, 1, std::vector<std::uint8_t>(16385U * 4U))};

    const Core::Expected<void, std::string> result = m_table->Load(loaded);

    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x7"), std::string::npos) << result.Error();
    EXPECT_NE(result.Error().find("tamaño"), std::string::npos) << result.Error();
}

TEST_F(GpuTextureTableTest, KeepsTheTexturesBeforeAFailedOne)
{
    if (!OpenTable())
    {
        return;
    }
    const std::array loaded{SolidRgba(1, 5), Rgba(SlotSeven, 0, 0, {})};

    ASSERT_FALSE(m_table->Load(loaded).HasValue());
    SendPending();

    const std::shared_ptr<const GpuTexture> kept = m_table->Find(TextureSlot{1});
    ASSERT_NE(kept, nullptr);
    EXPECT_EQ(Download(kept), (std::vector<std::uint8_t>{5, 5, 5, 5}));
    EXPECT_EQ(m_table->Find(TextureSlot{SlotSeven}), nullptr);
}

TEST_F(GpuTextureTableTest, HasAWhitePixel)
{
    if (!OpenTable())
    {
        return;
    }

    EXPECT_EQ(Download(m_table->White()), (std::vector<std::uint8_t>{255, 255, 255, 255}));
}

TEST_F(GpuTextureTableTest, LoadsBetweenFramesGoUpTogether)
{
    if (!OpenTable())
    {
        return;
    }
    const std::uint64_t before = m_table->Submissions();

    LoadSmall(MaxCopiesPerBatch);
    EXPECT_EQ(m_table->Submissions(), before);
    SendPending();

    EXPECT_EQ(m_table->Submissions(), before + 1);
    ExpectSmall(MaxCopiesPerBatch);
}

// A frame that loads many textures (a map's names, a chat flood) keeps few of SDL's command buffers in flight.
TEST_F(GpuTextureTableTest, AFullBatchGoesUpBeforeTheNextLoad)
{
    if (!OpenTable())
    {
        return;
    }
    const std::uint64_t before = m_table->Submissions();
    constexpr std::size_t TwoBatchesAndOne = 2 * MaxCopiesPerBatch + 1;

    LoadSmall(TwoBatchesAndOne);
    EXPECT_EQ(m_table->Submissions(), before + 2);
    SendPending();

    EXPECT_EQ(m_table->Submissions(), before + 3);
    ExpectSmall(TwoBatchesAndOne);
}

TEST_F(GpuTextureTableTest, SendPendingWithNothingSendsNothing)
{
    if (!OpenTable())
    {
        return;
    }
    // The white pixel went up when the table was made.
    ASSERT_EQ(m_table->Submissions(), 1U);

    SendPending();

    EXPECT_EQ(m_table->Submissions(), 1U);
}

TEST(GpuTextureTest, ANullTextureReleasesNothing)
{
    const GpuTexture texture(nullptr, nullptr, nullptr, 4, 2);

    EXPECT_EQ(texture.Width(), 4U);
    EXPECT_EQ(texture.Height(), 2U);
    EXPECT_EQ(texture.Binding().texture, nullptr);
}
} // namespace
} // namespace Client::Render::Gpu

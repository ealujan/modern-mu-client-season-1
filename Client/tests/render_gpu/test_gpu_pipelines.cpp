#include "Render/Gpu/GpuPipelines.h"

#include "Core/Expected.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/ModelBatch.h"
#include "Render/RendererChoice.h"
#include "Render/SpriteBatch.h"
#include "support/GpuTestContext.h"

#include <SDL3/SDL_gpu.h>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
constexpr SDL_GPUTextureFormat ColorFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
constexpr std::size_t ModelPipelineKeyCount = 64;

constexpr std::array AllBlends{ModelBlend::Opaque,
                               ModelBlend::Alpha,
                               ModelBlend::Additive,
                               ModelBlend::Shadow,
                               ModelBlend::BlendedShadow,
                               ModelBlend::Subtractive,
                               ModelBlend::InverseColorAdditive,
                               ModelBlend::Multiplicative};

SDL_GPUTextureFormat DepthFormatOf(const GpuDevice& device)
{
    const bool d24 = SDL_GPUTextureSupportsFormat(device.Device(), SDL_GPU_TEXTUREFORMAT_D24_UNORM,
                                                  SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    return d24 ? SDL_GPU_TEXTUREFORMAT_D24_UNORM : SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
}

std::vector<ModelPipelineKey> AllKeys()
{
    std::vector<ModelPipelineKey> keys;
    for (const ModelBlend blend : AllBlends)
        for (const bool cull : {false, true})
            for (const bool depthTest : {false, true})
                for (const bool depthWrite : {false, true})
                    keys.push_back({blend, cull, depthTest, depthWrite});
    return keys;
}
} // namespace

using GpuPipelinesTest = Tests::GpuWindowTest;

TEST_F(GpuPipelinesTest, BuildsTheThreeSpritePipelines)
{
    GpuDeviceOptions options;
    options.driver = GpuDriver::Vulkan;
    const std::unique_ptr<GpuDevice> device = OpenDevice(options);
    if (device == nullptr)
    {
        return;
    }

    Core::Expected<GpuPipelines, std::string> pipelines =
        GpuPipelines::Create(*device, ColorFormat, DepthFormatOf(*device));
    ASSERT_TRUE(pipelines.HasValue()) << pipelines.Error();

    const std::set<SDL_GPUGraphicsPipeline*> distinct{pipelines.Value().Sprite(BlendMode::Alpha),
                                                      pipelines.Value().Sprite(BlendMode::Additive),
                                                      pipelines.Value().Sprite(BlendMode::Opaque)};
    EXPECT_EQ(distinct.size(), 3U);
    EXPECT_FALSE(distinct.contains(nullptr));
}

TEST_F(GpuPipelinesTest, BuildsEachModelPipelineOnce)
{
    GpuDeviceOptions options;
    options.driver = GpuDriver::Vulkan;
    const std::unique_ptr<GpuDevice> device = OpenDevice(options);
    if (device == nullptr)
    {
        return;
    }
    Core::Expected<GpuPipelines, std::string> made = GpuPipelines::Create(*device, ColorFormat, DepthFormatOf(*device));
    ASSERT_TRUE(made.HasValue()) << made.Error();
    GpuPipelines pipelines = std::move(made).Value();

    std::set<SDL_GPUGraphicsPipeline*> firstPass;
    const std::vector<ModelPipelineKey> keys = AllKeys();
    ASSERT_EQ(keys.size(), ModelPipelineKeyCount);
    for (const ModelPipelineKey& key : keys)
    {
        Core::Expected<SDL_GPUGraphicsPipeline*, std::string> pipeline = pipelines.Model(key);
        ASSERT_TRUE(pipeline.HasValue()) << pipeline.Error();
        ASSERT_NE(pipeline.Value(), nullptr);
        firstPass.insert(pipeline.Value());
    }
    EXPECT_EQ(firstPass.size(), ModelPipelineKeyCount);
    EXPECT_EQ(pipelines.ModelPipelinesBuilt(), ModelPipelineKeyCount);

    for (const ModelPipelineKey& key : keys)
    {
        Core::Expected<SDL_GPUGraphicsPipeline*, std::string> again = pipelines.Model(key);
        ASSERT_TRUE(again.HasValue()) << again.Error();
        EXPECT_TRUE(firstPass.contains(again.Value()));
    }
    EXPECT_EQ(pipelines.ModelPipelinesBuilt(), ModelPipelineKeyCount);
}
} // namespace Client::Render::Gpu

#include "Render/ModelBatchParticleBackend.h"

#include "Core/Expected.h"
#include "Data/Textures/Texture.h"
#include "Render/ModelBatch.h"
#include "Render/ModelBatchParticleState.h"
#include "Models/IModelLibrary.h"
#include "Render/Pass3D.h"
#include "Data/Models/Model.h"
#include "Models/Skeleton.h"
#include "Render/TextureEnvMode.h"
#include "Render/TextureSlot.h"
#include "Models/TextureMetadata.h"
#include "Models/ModelId.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <array>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <optional>
#include <span>
#include <system_error>
#include <type_traits>

namespace
{
class MaterialModels : public Client::Models::IModelLibrary
{
public:
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return {};
    }
};

class SlotLookupModels : public MaterialModels
{
public:
    std::optional<Client::Render::TextureSlot> TextureSlotOf(std::uint32_t selector) const override
    {
        m_slotSelector = selector;
        return Client::Render::TextureSlot{41};
    }
    std::optional<Client::Models::TextureMetadata> TextureMetadataOf(std::uint32_t) const override
    {
        ++m_metadataQueries;
        Client::Data::Textures::Texture texture;
        texture.textureWidth = 32;
        texture.textureHeight = 16;
        return Client::Models::TextureMetadata(texture);
    }

    [[nodiscard]] const std::optional<std::uint32_t>& SlotSelector() const
    {
        return m_slotSelector;
    }
    [[nodiscard]] int MetadataQueries() const
    {
        return m_metadataQueries;
    }

private:
    mutable std::optional<std::uint32_t> m_slotSelector;
    mutable int m_metadataQueries = 0;
};

TEST(ParticleMaterialBackendTest, DestroyingAnObserverDoesNotCloseAnotherAdaptersPrimitive)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend owner(std::ref(batch), std::cref(models),
                                                    Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(owner.Begin().HasValue());
    {
        Client::Render::ModelBatchParticleBackend observer(std::ref(batch), std::cref(models),
                                                           Client::Render::ModelBatchParticleState::ForModelPass());
        EXPECT_FALSE(observer.Begin().HasValue());
    }
    EXPECT_TRUE(batch.HasOpenPrimitive());
}

TEST(ParticleMaterialBackendTest, DestroyingAnAdapterDiscardsOnlyItsUnfinishedQuad)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    {
        Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                          Client::Render::ModelBatchParticleState::ForModelPass());
        ASSERT_TRUE(backend.Begin().HasValue());
        ASSERT_TRUE(backend.Vertex({1, 2, 3}).HasValue());
        EXPECT_FALSE(backend.End().HasValue());
        EXPECT_TRUE(batch.Vertices().empty());
    }
    EXPECT_FALSE(batch.HasOpenPrimitive());
    EXPECT_TRUE(batch.Vertices().empty());
    EXPECT_TRUE(batch.BeginPrimitive().HasValue());
    batch.EndPrimitive();
}

TEST(ParticleMaterialBackendTest, OnlyTheAdapterThatOpenedAQuadCanWriteOrFinishIt)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    SlotLookupModels models;
    const auto state = Client::Render::ModelBatchParticleState::ForModelPass();
    Client::Render::ModelBatchParticleBackend first(std::ref(batch), std::cref(models), state);
    ASSERT_TRUE(first.Additive().HasValue());
    ASSERT_TRUE(first.BindTexture(0x5c5).HasValue());
    constexpr std::array<glm::vec3, 4> corners{{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}};
    ASSERT_TRUE(first.Begin().HasValue());
    for (const auto& corner : corners)
        ASSERT_TRUE(first.Vertex(corner).HasValue());
    ASSERT_TRUE(first.End().HasValue());

    Client::Render::ModelBatchParticleBackend second(std::ref(batch), std::cref(models), first.State());
    ASSERT_TRUE(second.Begin().HasValue());
    EXPECT_FALSE(first.Color3({1, 1, 1}).HasValue());
    EXPECT_FALSE(first.TexCoord({0, 0}).HasValue());
    EXPECT_FALSE(first.Vertex({2, 2, 2}).HasValue());
    EXPECT_FALSE(first.End().HasValue());
    ASSERT_TRUE(batch.HasOpenPrimitive());
    ASSERT_EQ(batch.Vertices().size(), 6u);
    for (const auto& corner : corners)
        ASSERT_TRUE(second.Vertex(corner).HasValue());
    ASSERT_TRUE(second.End().HasValue());
    EXPECT_FALSE(batch.HasOpenPrimitive());
    EXPECT_EQ(batch.Vertices().size(), 12u);
}

TEST(ParticleMaterialBackendTest, PhysicalSlotLookupKeepsPublicUnsignedRaw32Api)
{
    using SlotLookup =
        std::optional<Client::Render::TextureSlot> (Client::Models::IModelLibrary::*)(std::uint32_t) const;
    using MetadataLookup =
        std::optional<Client::Models::TextureMetadata> (Client::Models::IModelLibrary::*)(std::uint32_t) const;
    EXPECT_TRUE((std::is_same_v<decltype(&Client::Models::IModelLibrary::TextureSlotOf), SlotLookup>));
    EXPECT_TRUE((std::is_same_v<decltype(&Client::Models::IModelLibrary::TextureMetadataOf), MetadataLookup>));
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    SlotLookupModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    const auto serial = batch.StateSerial();
    ASSERT_TRUE(backend.BindTexture(0x12345678).HasValue());
    EXPECT_EQ(models.SlotSelector(), 0x12345678U);
    EXPECT_EQ(models.MetadataQueries(), 0);
    EXPECT_EQ(backend.State().textureSelector, 0x12345678);
    EXPECT_EQ(backend.State().texture, Client::Render::TextureSlot{41});
    EXPECT_EQ(backend.State().blendMode, 4);
    EXPECT_EQ(backend.State().cullEnabled, 1);
    EXPECT_EQ(backend.State().depthWrite, 1);
    ASSERT_EQ(batch.Commands().size(), 2);
    EXPECT_EQ(batch.Commands().back().operation, Client::Render::ModelStateOperation::Binding);
    EXPECT_EQ(batch.Commands().back().state.texture, Client::Render::TextureSlot{41});
    EXPECT_EQ(batch.StateSerial(), serial + 1);
    ASSERT_TRUE(backend.BindTexture(0x12345678).HasValue());
    EXPECT_EQ(batch.StateSerial(), serial + 1);
    EXPECT_TRUE(batch.Vertices().empty());
}

TEST(ParticleMaterialBackendTest, ANegativeSelectorLeavesNoTextureAndSkipsTheTable)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    SlotLookupModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    // NEG32 does not consult the public table and names no texture: the draw is untextured.
    ASSERT_TRUE(backend.BindTexture(-0x01234568).HasValue());
    ASSERT_TRUE(backend.State().textureSelector.has_value());
    EXPECT_EQ(static_cast<std::uint32_t>(*backend.State().textureSelector), 0xfedcba98U);
    EXPECT_FALSE(backend.State().texture.has_value());
    EXPECT_FALSE(batch.Commands().back().state.texture.has_value());
    const auto serial = batch.StateSerial();
    ASSERT_TRUE(backend.BindTexture(-0x01234568).HasValue());
    EXPECT_EQ(batch.StateSerial(), serial);
    ASSERT_TRUE(backend.BindTexture(INT32_MIN).HasValue());
    EXPECT_FALSE(backend.State().texture.has_value());
    EXPECT_EQ(backend.State().blendMode, 4);
    EXPECT_EQ(backend.State().cullEnabled, 1);
    EXPECT_EQ(backend.State().depthWrite, 1);
    EXPECT_FALSE(models.SlotSelector().has_value());
    EXPECT_EQ(models.MetadataQueries(), 0);
    EXPECT_TRUE(batch.Vertices().empty());
}

TEST(ParticleMaterialBackendTest, ANegativeSelectorDrawsUntextured)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    SlotLookupModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.BlendedPrefix().HasValue());
    ASSERT_TRUE(backend.Helper6208f0().HasValue());
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    ASSERT_TRUE(backend.BlendedTail().HasValue());
    // A real texture first, so a draw that kept the earlier binding would show it.
    ASSERT_TRUE(backend.BindTexture(5).HasValue());
    ASSERT_EQ(backend.State().texture, Client::Render::TextureSlot{41});
    ASSERT_TRUE(backend.BindTexture(-0x01234568).HasValue());
    ASSERT_FALSE(backend.State().texture.has_value());
    ASSERT_TRUE(backend.Begin().HasValue());
    ASSERT_TRUE(backend.Color3({1.0f, 1.0f, 1.0f}).HasValue());
    for (const glm::vec3& corner : {glm::vec3{0, 0, 0}, glm::vec3{1, 0, 0}, glm::vec3{1, 1, 0}, glm::vec3{0, 1, 0}})
    {
        ASSERT_TRUE(backend.TexCoord({0.0f, 0.0f}).HasValue());
        ASSERT_TRUE(backend.Vertex(corner).HasValue());
    }
    ASSERT_TRUE(backend.End().HasValue());
    ASSERT_FALSE(batch.Commands().empty());
    const auto& quad = batch.Commands().back();
    EXPECT_EQ(quad.operation, Client::Render::ModelStateOperation::Draw);
    EXPECT_EQ(quad.vertexCount, 6u);
    EXPECT_FALSE(quad.state.texture.has_value());
    EXPECT_FALSE(batch.State().texture.has_value());
}

// Catches forcing 620890 on raw 0 or rejecting depthWrite 0: the expectation of the 620a00 contract.
TEST(ParticleMaterialBackendTest, RawZeroInheritsDisabledDepthWrite)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.Additive().HasValue());
    ASSERT_TRUE(backend.AlphaInheritDepth().HasValue());
    EXPECT_EQ(backend.State().depthWrite, 0);
    EXPECT_EQ(backend.State().alphaTest, 1);
    EXPECT_EQ(backend.State().blendMode, 2);
    EXPECT_FALSE(batch.Commands().empty());
}

// Catches moving f0/b0/tail into the prefix or leaving it as Unsupported.
TEST(ParticleMaterialBackendTest, SubtractivePrefixPreservesSuffixState)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    EXPECT_EQ(backend.State().blendMode, 4);
    EXPECT_EQ(backend.State().cullEnabled, 1);
    EXPECT_EQ(backend.State().depthWrite, 1);
    EXPECT_EQ(backend.State().texture2d, 0);
    ASSERT_TRUE(backend.Helper6208f0().HasValue());
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    ASSERT_TRUE(backend.SubtractiveTail().HasValue());
    EXPECT_EQ(backend.State().cullEnabled, 0);
    EXPECT_EQ(backend.State().depthWrite, 0);
    EXPECT_EQ(backend.State().texture2d, 1);
    EXPECT_EQ(backend.State().alphaTest, 0);
    EXPECT_TRUE(batch.Vertices().empty());
}

TEST(ParticleMaterialBackendTest, SubtractivePublishesOnlyReachedOperationsInOrder)
{
    using Client::Render::ModelStateOperation;
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.AlphaWriteDepth().HasValue());
    const auto first = batch.Commands().size();
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    ASSERT_EQ(batch.Commands().size(), first + 1);
    EXPECT_EQ(batch.Commands().back().operation, ModelStateOperation::Blend);
    EXPECT_EQ(batch.Commands().back().state.alphaTest, true);
    EXPECT_EQ(batch.Commands().back().state.depthWrite, true);
    ASSERT_TRUE(backend.Helper6208f0().HasValue());
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    ASSERT_TRUE(backend.SubtractiveTail().HasValue());
    ASSERT_EQ(batch.Commands().size(), first + 3);
    EXPECT_EQ(batch.Commands()[first + 1].operation, ModelStateOperation::DepthWrite);
    EXPECT_EQ(batch.Commands()[first + 2].operation, ModelStateOperation::AlphaTest);
    const auto serial = batch.StateSerial();
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    ASSERT_TRUE(backend.SubtractiveTail().HasValue());
    EXPECT_EQ(batch.StateSerial(), serial);
}

TEST(ParticleMaterialBackendTest, FogFailureRetainsReachedPrefixAndStopsBeforeGeometry)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    auto initial = Client::Render::ModelBatchParticleState::ForModelPass();
    initial.fogPolicy = 2;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models), initial);
    const auto result = backend.AlphaInheritDepth();
    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), std::make_error_code(std::errc::function_not_supported));
    EXPECT_EQ(backend.State().blendMode, 2);
    EXPECT_EQ(backend.State().alphaTest, 1);
    EXPECT_EQ(backend.State().texture2d, 1);
    EXPECT_EQ(backend.State().fogPolicy, 2);
    ASSERT_EQ(batch.Commands().size(), 4);
    EXPECT_EQ(batch.Commands().back().operation, Client::Render::ModelStateOperation::Texture2d);
    EXPECT_TRUE(batch.Vertices().empty());
}

TEST(ParticleMaterialBackendTest, OtherWriterResynchronizesInheritedAxesWithoutGuessingSelector)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.AlphaWriteDepth().HasValue());
    ASSERT_TRUE(backend.BindTexture(-7).HasValue());
    auto other = batch.State();
    other.depthWrite = false;
    batch.SetState(other);
    ASSERT_TRUE(backend.AlphaInheritDepth().HasValue());
    EXPECT_EQ(backend.State().depthWrite, 0);
    EXPECT_FALSE(backend.State().textureSelector.has_value());
    EXPECT_FALSE(backend.State().texture.has_value());
    EXPECT_EQ(batch.State().alphaTest, true);
}

TEST(ParticleMaterialBackendTest, NegativeSelectorsStayUntexturedAndMaterialNeverRebindsThem)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.BindTexture(INT32_MIN).HasValue());
    EXPECT_FALSE(batch.State().texture.has_value());
    const auto serial = batch.StateSerial();
    ASSERT_TRUE(backend.BindTexture(INT32_MIN).HasValue());
    EXPECT_EQ(batch.StateSerial(), serial);
    ASSERT_TRUE(backend.Additive().HasValue());
    EXPECT_FALSE(batch.State().texture.has_value());
    ASSERT_TRUE(backend.Begin().HasValue());
    const auto before = batch.StateSerial();
    EXPECT_FALSE(backend.SubtractivePrefix().HasValue());
    EXPECT_FALSE(backend.Helper6208f0().HasValue());
    EXPECT_FALSE(backend.Helper6208b0().HasValue());
    EXPECT_FALSE(backend.SubtractiveTail().HasValue());
    EXPECT_EQ(batch.StateSerial(), before);
    EXPECT_FALSE(backend.Type620850().HasValue());
    const auto disableDepth = backend.Type620870();
    ASSERT_FALSE(disableDepth.HasValue());
    EXPECT_EQ(disableDepth.Error(), std::make_error_code(std::errc::operation_in_progress));
    EXPECT_EQ(batch.StateSerial(), before);
}

TEST(ParticleMaterialBackendTest, RawOneRestoresWriteAndPreservesNoncanonicalTrueBytes)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    auto initial = Client::Render::ModelBatchParticleState::ForModelPass();
    initial.texture2d = 0x80;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models), initial);
    ASSERT_TRUE(backend.Additive().HasValue());
    ASSERT_TRUE(backend.AlphaWriteDepth().HasValue());
    EXPECT_EQ(backend.State().depthWrite, 1);
    EXPECT_EQ(backend.State().alphaTest, 1);
    EXPECT_EQ(backend.State().texture2d, 0x80);
    const auto serial = batch.StateSerial();
    ASSERT_TRUE(backend.AlphaInheritDepth().HasValue());
    EXPECT_EQ(backend.State().depthWrite, 1);
    EXPECT_EQ(batch.StateSerial(), serial);
    EXPECT_EQ(batch.State().depthWrite, true);
}

TEST(ParticleMaterialBackendTest, MissingTextureKeepsCacheAndDoesNotUndoMaterialPrefix)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.AlphaWriteDepth().HasValue());
    const auto serial = batch.StateSerial();
    const auto missing = backend.BindTexture(123456);
    ASSERT_FALSE(missing.HasValue());
    EXPECT_EQ(missing.Error(), std::make_error_code(std::errc::no_such_file_or_directory));
    EXPECT_EQ(backend.State().textureSelector, 123456);
    EXPECT_EQ(backend.State().blendMode, 2);
    EXPECT_EQ(batch.StateSerial(), serial);
    ASSERT_TRUE(backend.BindTexture(123456).HasValue()); // hit no reintenta lookup tras fallo.
    EXPECT_EQ(batch.StateSerial(), serial);
    EXPECT_TRUE(batch.Vertices().empty());
}

// Each snapshot represents only the prefix reached; a nonzero Fog fails even if the tail hits.
TEST(ParticleMaterialBackendTest, SubtractiveFogMissAndHitKeepExactOperationTraceAndSerial)
{
    using Client::Render::ModelStateOperation;
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    auto draw = batch.State();
    draw.alphaTest = true;
    batch.SetState(draw);
    auto initial = Client::Render::ModelBatchParticleState::ForModelPass();
    initial.alphaTest = 0x80;
    initial.fogPolicy = 7;
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models), initial);
    const auto firstSerial = batch.StateSerial();
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    EXPECT_EQ(batch.StateSerial(), firstSerial + 1);
    EXPECT_EQ(backend.State().alphaTest, 0x80);
    ASSERT_TRUE(backend.Helper6208f0().HasValue());
    EXPECT_EQ(batch.StateSerial(), firstSerial + 2);
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    EXPECT_EQ(batch.StateSerial(), firstSerial + 3);
    const auto result = backend.SubtractiveTail();
    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), std::make_error_code(std::errc::function_not_supported));
    EXPECT_EQ(batch.StateSerial(), firstSerial + 5);
    const std::array<ModelStateOperation, 5> ops{ModelStateOperation::Blend, ModelStateOperation::Cull,
                                                 ModelStateOperation::DepthWrite, ModelStateOperation::AlphaTest,
                                                 ModelStateOperation::Texture2d};
    const std::array<std::array<bool, 4>, 5> masks{
        std::array{true, true, true, false}, std::array{false, true, true, false},
        std::array{false, false, true, false}, std::array{false, false, false, false},
        std::array{false, false, false, true}};
    ASSERT_EQ(batch.Commands().size(), 5);
    for (std::size_t i = 0; i < ops.size(); ++i)
    {
        const auto& command = batch.Commands()[i];
        EXPECT_EQ(command.operation, ops[i]);
        EXPECT_EQ(command.state.cullEnabled, masks[i][0]);
        EXPECT_EQ(command.state.depthWrite, masks[i][1]);
        EXPECT_EQ(command.state.alphaTest, masks[i][2]);
        EXPECT_EQ(command.state.texture2d, masks[i][3]);
        EXPECT_EQ(command.vertexCount, 0);
        EXPECT_EQ(command.firstVertex, 0);
    }
    EXPECT_EQ(backend.State().fogPolicy, 7);
    EXPECT_TRUE(batch.Vertices().empty());
    const auto again = backend.SubtractiveTail();
    ASSERT_FALSE(again.HasValue());
    EXPECT_EQ(again.Error(), std::make_error_code(std::errc::function_not_supported));
    EXPECT_EQ(batch.StateSerial(), firstSerial + 5);
    EXPECT_EQ(batch.Commands().size(), 5);
}
} // namespace

TEST(ParticleMaterialBackendTest, KalimaSixEnablesDepthAfterMaterialWithoutChangingCullOrBlend)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    auto state = batch.State();
    state.depthTest = false;
    state.cullEnabled = false;
    batch.ApplyState(state);
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.Type620850().HasValue());
    EXPECT_TRUE(batch.State().depthTest);
    EXPECT_EQ(batch.State().cullEnabled, false);
    const auto serial = batch.StateSerial();
    ASSERT_TRUE(backend.Type620850().HasValue());
    EXPECT_EQ(batch.StateSerial(), serial);
}

// 0x5489eb: glTexEnvi goes outside the quad and is not part of the material: it publishes its axis without changing
// the serial, and the quad that follows carries GL_ADD until GL_MODULATE comes back. Inside the quad it is a GL error
// and changes nothing.
TEST(ParticleMaterialBackendTest, TextureEnvIsOutsideTheQuadAndTravelsWithIt)
{
    using Client::Render::TextureEnvMode;
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    SlotLookupModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    const auto commands = batch.Commands().size();
    const auto serial = batch.StateSerial();
    ASSERT_TRUE(backend.TextureEnv(TextureEnvMode::Add).HasValue());
    EXPECT_EQ(batch.TextureEnv(), TextureEnvMode::Add);
    EXPECT_EQ(batch.Commands().size(), commands + 1);
    EXPECT_EQ(batch.StateSerial(), serial);
    ASSERT_TRUE(backend.BlendedPrefix().HasValue());
    ASSERT_TRUE(backend.Helper6208f0().HasValue());
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    ASSERT_TRUE(backend.BlendedTail().HasValue());
    ASSERT_TRUE(backend.BindTexture(5).HasValue());
    ASSERT_TRUE(backend.Begin().HasValue());
    const auto inside = backend.TextureEnv(TextureEnvMode::Modulate);
    ASSERT_FALSE(inside.HasValue());
    EXPECT_EQ(inside.Error(), std::make_error_code(std::errc::operation_in_progress));
    EXPECT_EQ(batch.TextureEnv(), TextureEnvMode::Add);
    ASSERT_TRUE(backend.Color3({1.0f, 1.0f, 1.0f}).HasValue());
    for (const glm::vec3& corner : {glm::vec3{0, 0, 0}, glm::vec3{1, 0, 0}, glm::vec3{1, 1, 0}, glm::vec3{0, 1, 0}})
    {
        ASSERT_TRUE(backend.TexCoord({0.0f, 0.0f}).HasValue());
        ASSERT_TRUE(backend.Vertex(corner).HasValue());
    }
    ASSERT_TRUE(backend.End().HasValue());
    ASSERT_TRUE(backend.TextureEnv(TextureEnvMode::Modulate).HasValue());
    ASSERT_FALSE(batch.Commands().empty());
    const auto& quad = batch.Commands()[batch.Commands().size() - 2];
    EXPECT_EQ(quad.operation, Client::Render::ModelStateOperation::Draw);
    EXPECT_EQ(quad.vertexCount, 6u);
    EXPECT_EQ(quad.textureEnv, TextureEnvMode::Add);
    EXPECT_EQ(quad.state.blend, Client::Render::ModelBlend::BlendedShadow);
    EXPECT_EQ(batch.TextureEnv(), TextureEnvMode::Modulate);
}

TEST(ParticleMaterialBackendTest, DepthTestTogglesPublishOnlyCacheMissesWithoutGeometry)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    const auto serial = batch.StateSerial();
    const auto commands = batch.Commands().size();
    ASSERT_TRUE(backend.Type620870().HasValue());
    EXPECT_FALSE(backend.State().depthTest);
    EXPECT_FALSE(batch.State().depthTest);
    ASSERT_TRUE(backend.Type620870().HasValue());
    EXPECT_EQ(batch.StateSerial(), serial + 1);
    ASSERT_EQ(batch.Commands().size(), commands + 1);
    ASSERT_TRUE(backend.Type620850().HasValue());
    ASSERT_TRUE(backend.Type620870().HasValue());
    ASSERT_EQ(batch.Commands().size(), commands + 3);
    for (std::size_t index = 0; index < 3; ++index)
    {
        const auto& command = batch.Commands()[commands + index];
        EXPECT_EQ(command.operation, Client::Render::ModelStateOperation::DepthTest);
        EXPECT_EQ(command.state.depthTest, index == 1);
        EXPECT_EQ(command.firstVertex, 0u);
        EXPECT_EQ(command.vertexCount, 0u);
    }
    EXPECT_EQ(batch.StateSerial(), serial + 3);
    EXPECT_TRUE(batch.Vertices().empty());
}

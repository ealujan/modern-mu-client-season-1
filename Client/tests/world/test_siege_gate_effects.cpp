#include "Crt/CrtRandom.h"
#include "Effects/SiegeGateEffects.h"
#include "Effects/GameModelEffects.h"
#include "Effects/ModelEffects.h"
#include "Particles/Particles.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <memory>
namespace
{
TEST(SiegeGateEffectsTest, EveryGateUsesTheTwoTickConstructorAndOnlyTheCommonStepRandom)
{
    for (std::int16_t type = 0x3d; type <= 0x40; ++type)
    {
        auto effects = std::make_unique<Client::Effects::ModelEffects>();
        Client::Particles::Particles particles;
        Client::Crt::CrtRandom random(1);
        const auto created = Client::CastleSiege::CreateCastleGateEffect({.type = type, .subtype = 1}, *effects);
        ASSERT_TRUE(created.HasValue());
        ASSERT_TRUE(created.Value().has_value());
        auto& effect = effects->Effects()[*created.Value()];
        EXPECT_EQ(effect.life, 2);
        EXPECT_EQ(effect.subtype, 1);
        EXPECT_EQ(random.State(), 1u);
        ASSERT_TRUE(Client::Effects::StepGameModelEffect(effect, nullptr, particles, 0, random).HasValue());
        EXPECT_TRUE(effect.alive);
        EXPECT_EQ(effect.life, 1);
        ASSERT_TRUE(Client::Effects::StepGameModelEffect(effect, nullptr, particles, 0, random).HasValue());
        EXPECT_FALSE(effect.alive);
        EXPECT_EQ(effect.life, 0);
        Client::Crt::CrtRandom expected(1);
        expected.Discard(2);
        EXPECT_EQ(random.State(), expected.State());
    }
}
} // namespace

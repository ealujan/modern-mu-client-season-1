#include "Kernel/CharacterAppearance.h"
#include "Models/IModelLibrary.h"
#include "Actors/CharacterAnimation.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"

#include "Data/Models/Model.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/TextureSlot.h"
#include "support/PlayerActors.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace
{
class WalkingModels : public Client::Models::IModelLibrary
{
public:
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return &skeleton;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return {};
    }
    Client::Models::Skeleton skeleton = Client::Tests::PlayerActionsSkeleton();
};
} // namespace

// 0x50ba30
TEST(CharacterMotionAnimationTest, TheWingsRunFasterInThirtyAndThirtyOne)
{
    std::array<float, 256> expected;
    expected.fill(0.25f);
    expected[30] = 1.0f;
    expected[31] = 1.0f;

    for (std::size_t action = 0; action < expected.size(); ++action)
    {
        EXPECT_EQ(Client::Actors::WingKeysPerOriginalFrame(static_cast<std::uint8_t>(action)), expected[action])
            << action;
    }
}

TEST(CharacterMotionAnimationTest, AttachmentsAdvanceWingsAtTheRateOfTheBodyAction)
{
    WalkingModels models;
    models.skeleton.actions[0] = {.repeats = true, .speed = 0.8f, .keyCount = 20};
    Client::Kernel::CharacterAppearance appearance;
    appearance.wings = std::uint16_t{0x1a12};
    Client::Actors::CharacterAnimation animation;
    animation.body.action = 30;

    Client::Actors::StepCharacterAttachments(animation, appearance, models, Client::Kernel::OriginalStepTime());
    Client::Actors::StepCharacterAttachments(animation, appearance, models, Client::Kernel::OriginalStepTime());

    EXPECT_FLOAT_EQ(animation.wings.state.frame, 1.0f);
}

// At 60 a step is 1/60 s: the wings take their keys once an original frame passed, two steps after, at the third.
TEST(CharacterMotionAnimationTest, AtSixtyTheWingsTakeTheirKeysInTheOriginalsTime)
{
    WalkingModels models;
    models.skeleton.actions[0] = {.repeats = true, .speed = 0.8f, .keyCount = 20};
    Client::Kernel::CharacterAppearance appearance;
    appearance.wings = std::uint16_t{0x1a12};
    Client::Actors::CharacterAnimation animation;
    animation.body.action = 30;
    const Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);

    Client::Actors::StepCharacterAttachments(animation, appearance, models, sixty);
    Client::Actors::StepCharacterAttachments(animation, appearance, models, sixty);
    EXPECT_FLOAT_EQ(animation.wings.state.frame, 0.0f);
    Client::Actors::StepCharacterAttachments(animation, appearance, models, sixty);
    EXPECT_FLOAT_EQ(animation.wings.state.frame, 1.0f);
}

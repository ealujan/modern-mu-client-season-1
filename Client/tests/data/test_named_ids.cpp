#include "Assets/ModelIds.h"
#include "Assets/TextureSets.h"
#include "Tables/ModelSlot.h"
#include "Assets/TextureSlots.h"
#include "Data/Textures/TextureSet.h"
#include "Kernel/ActorState.h"
#include "Render/TextureSlot.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <span>
#include <string_view>

// The homes of the texture slots, the models and the actor kinds that several files share. Each texture slot holds, in
// the set that uploads it, the file it is named after (Assets/TextureSets.h).
namespace
{
namespace Slots = Client::Assets::TextureSlots;
using Client::Data::Textures::TextureSetEntry;
using Client::Render::TextureSlot;

std::string_view PathAt(std::span<const TextureSetEntry> set, TextureSlot slot)
{
    const auto found =
        std::ranges::find_if(set, [slot](const TextureSetEntry& entry) { return entry.slot == slot.value; });
    return found == set.end() ? std::string_view{} : found->path;
}

TEST(NamedIdsTest, TheLoginSlotsHoldTheLoginsFiles)
{
    const std::span set{Client::Assets::LoginTextureSet};
    EXPECT_EQ(PathAt(set, Slots::LoginCharacterButtons), "Interface\\cha_bt.tga");
    EXPECT_EQ(PathAt(set, Slots::LoginServerButtons), "Interface\\server_b2_all.tga");
    EXPECT_EQ(PathAt(set, Slots::LoginServerLoadBar), "Interface\\server_b2_loding.jpg");
    EXPECT_EQ(PathAt(set, Slots::LoginServerDeco), "Interface\\server_deco_all.tga");
    EXPECT_EQ(PathAt(set, Slots::LoginMenuButton), "Interface\\server_menu_b_all.tga");
    EXPECT_EQ(PathAt(set, Slots::LoginCreditButton), "Interface\\server_credit_b_all.tga");
    EXPECT_EQ(PathAt(set, Slots::LoginDeco), "Interface\\deco.tga");
    EXPECT_EQ(PathAt(set, Slots::LoginBack), "Interface\\login_back.tga");
}

TEST(NamedIdsTest, TheSelectionSlotsHoldTheSelectionsFiles)
{
    const std::span set{Client::Assets::SelectionTextureSet};
    EXPECT_EQ(PathAt(set, Slots::SelectionCharacterId), "Interface\\cha_id.tga");
    EXPECT_EQ(PathAt(set, Slots::SelectionCharacterButtons), "Interface\\cha_bt.tga");
    EXPECT_EQ(PathAt(set, Slots::SelectionDeco), "Interface\\deco.tga");
    EXPECT_EQ(PathAt(set, Slots::SelectionCreateButton), "Interface\\b_create.tga");
    EXPECT_EQ(PathAt(set, Slots::SelectionMenuButton), "Interface\\server_menu_b_all.tga");
    EXPECT_EQ(PathAt(set, Slots::SelectionConnectButton), "Interface\\b_connect.tga");
    EXPECT_EQ(PathAt(set, Slots::SelectionDeleteButton), "Interface\\b_delete.tga");
    EXPECT_EQ(PathAt(set, Slots::SelectionCharacterEx), "Interface\\character_ex.tga");
}

TEST(NamedIdsTest, TheSharedSlotsHoldTheirFiles)
{
    const std::span windows{Client::Assets::WindowTextureSet};
    EXPECT_EQ(PathAt(windows, Slots::OkButton), "Interface\\message_ok_b_all.tga");
    EXPECT_EQ(PathAt(windows, Slots::CancelButton), "Interface\\loding_cancel_b_all.tga");
    EXPECT_EQ(PathAt(windows, Slots::OptionsBack3), "Interface\\op1_back3.jpg");
    EXPECT_EQ(PathAt(windows, Slots::OptionsButtons), "Interface\\op1_b_all.tga");
    EXPECT_EQ(PathAt(std::span{Client::Assets::GlowTextureSet}, Slots::Chrome01), "Effect\\Chrome01.jpg");
    EXPECT_EQ(PathAt(std::span{Client::Assets::EffectTextureSet}, Slots::Bab2), "Effect\\bab2.jpg");
    EXPECT_EQ(PathAt(std::span{Client::Assets::CreditIllustrationSets.front()}, Slots::CreditIllustrations),
              "Interface\\im1_1.jpg");
}

// The slots that models fill, which no set uploads.
TEST(NamedIdsTest, TheModelSlotsAndModels)
{
    EXPECT_EQ(Slots::Gates, TextureSlot{0x69});
    EXPECT_EQ(Slots::SelectionModelTextures, TextureSlot{0x6f8});
    EXPECT_EQ(Number(Client::Assets::DungeonModel), 0x28);
    EXPECT_EQ(Number(Client::Assets::FirstAnimatedModel), 0xad);
    EXPECT_EQ(Number(Client::Assets::AnimatedModelsEnd), 0x151);
}

// The kinds the actor's +0x88 holds.
TEST(NamedIdsTest, TheActorKinds)
{
    EXPECT_EQ(Client::Kernel::PlayerKind, 1);
    EXPECT_EQ(Client::Kernel::MonsterKind, 2);
    EXPECT_EQ(Client::Kernel::NpcKind, 4);
}
} // namespace

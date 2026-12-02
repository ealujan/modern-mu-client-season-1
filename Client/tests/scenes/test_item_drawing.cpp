#include "Actors/Drawing/ItemDrawing.h"

#include "Actors/Drawing/CharacterCloth.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Data/Models/ModelTextures.h"
#include "Kernel/ActorState.h"
#include "Render/ModelBatch.h"
#include "Math/HalfLifeMath.h"
#include "Models/Cloth.h"
#include "Models/IModelLibrary.h"
#include "Math/RoundedMath.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Tables/PlayerModels.h"
#include "Render/Pass3D.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::Actors::Drawing::DrawnCharacter;
using Client::Actors::Drawing::ItemPart;
using Client::Actors::Drawing::ItemPartOwner;
using Client::Actors::Drawing::ObjectOutlinePass;
using Client::Actors::Drawing::SkinIndexOf;
using Client::Actors::Drawing::WornParts;
using Client::Kernel::ActorState;
using Client::Math::BoneTransform;
using Client::Render::Color;
using Client::Render::TextureSlot;

constexpr std::uint16_t Head = 0x1ec;
constexpr std::uint16_t Helm = 0x1013;
constexpr std::uint16_t MaskedHelm = 0x1017;
constexpr std::uint16_t Mask = 0x42a2;
constexpr std::uint16_t Armor = 0x1213;
constexpr std::uint16_t Pants = 0x1413;
constexpr std::uint16_t Gloves = 0x1613;
constexpr std::uint16_t Boots = 0x1813;
constexpr std::array<std::uint16_t, 8> Models{Boots, Gloves, Pants, Armor, Helm, Head, MaskedHelm, Mask};

constexpr auto Clock = std::chrono::milliseconds(1571);
// 0x60d27d: the pants that hang a grid of 5 · 8 from bone 0x11 on their mesh 2.
constexpr std::uint16_t GridPants = 0x1424;
constexpr std::size_t PantsSlot = 3;
// Player.bmd up to bone 0x11, where the grid hangs.
constexpr std::size_t BodyBones = 0x14;

// The x of the first vertex of `model`'s triangle.
float X(std::uint16_t model)
{
    for (std::size_t index = 0; index < Models.size(); ++index)
        if (Models[index] == model)
            return 10.0f * static_cast<float>(index + 1);
    return 0.0f;
}

// One triangle per model of `Models`, at x = X(model), on the texture slot given to it, and Player.bmd's skeleton:
// BodyBones bones at the origin with an action of one key.
class PartLibrary final : public Client::Models::IModelLibrary
{
public:
    PartLibrary()
    {
        Client::Models::SkeletonBone bone;
        bone.parent = -1;
        bone.actions = {{Client::Models::BoneKey{}}};
        bone.actions[0][0].rotation = Client::Math::AngleQuaternion({0.0f, 0.0f, 0.0f});
        m_body.bones.assign(BodyBones, bone);
        m_body.actions = {
            Client::Models::ActionInfo{.repeats = true, .speed = 0.0f, .keyCount = 1, .lockPositions = false}};
    }

    void Add(std::uint16_t id, TextureSlot slot = TextureSlot{0x400})
    {
        Entry& entry = m_models[id];
        entry.model.meshes = {Triangle(X(id))};
        entry.slots = {slot};
    }

    // The pants of a grid: two meshes of one triangle and mesh 2, the grid's, of 5 · 8 vertices and 56 triangles.
    void AddGridPants(std::uint16_t id)
    {
        Client::Data::Models::Mesh grid = Triangle(0.0f);
        grid.vertices.resize(40);
        grid.texCoords.resize(40);
        grid.normals.resize(18);
        grid.triangles.resize(56, grid.triangles.front());
        Entry& entry = m_models[id];
        entry.model.meshes = {Triangle(X(id)), Triangle(X(id)), grid};
        entry.slots = {TextureSlot{0x400}, TextureSlot{0x400}, TextureSlot{0x401}};
    }

    [[nodiscard]] const Client::Data::Models::Model* Find(Client::Models::ModelId id) const override
    {
        const auto found = m_models.find(id.Value());
        return found == m_models.end() ? nullptr : &found->second.model;
    }
    [[nodiscard]] const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId id) const override
    {
        return id == Client::Tables::PlayerSkeletonModelId ? &m_body : nullptr;
    }
    [[nodiscard]] std::span<const TextureSlot> MeshTextures(Client::Models::ModelId id) const override
    {
        const auto found = m_models.find(id.Value());
        if (found == m_models.end())
            return {};
        return found->second.slots;
    }

private:
    struct Entry
    {
        Client::Data::Models::Model model;
        std::vector<TextureSlot> slots;
    };

    static Client::Data::Models::Mesh Triangle(float x)
    {
        Client::Data::Models::Mesh mesh;
        mesh.vertices = {{0, {x, 0, 0}}, {0, {x + 1, 0, 0}}, {0, {x, 1, 0}}};
        mesh.normals = {{0, {0.3f, -0.5f, 0.8f}, 0}};
        mesh.texCoords = {{0, 0}};
        mesh.triangles = {{3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
        mesh.textureName = "part.jpg";
        return mesh;
    }

    std::map<std::uint16_t, Entry> m_models;
    Client::Models::Skeleton m_body;
};

// A player as 0x511290 leaves the fields 0x60cf70 reads (0x511be6..0x511d45, 0x512499), wearing `head` and `body` (the
// helm, the armor, the pants, the gloves and the boots; 0xffff without one).
ActorState PlayerWearing(std::uint8_t characterClass, std::uint16_t head, const std::array<std::uint16_t, 5>& body)
{
    ActorState actor;
    actor.type = Client::Tables::PlayerSkeletonModel;
    actor.characterClass = characterClass;
    actor.byte88 = 1;
    actor.dword58 = -1;
    actor.dword64 = -1;
    actor.float94 = 1.2f;
    actor.byteE8 = 1;
    actor.blendMeshLight = 1.0f;
    actor.head = head;
    for (std::size_t k = 0; k < body.size(); ++k)
        actor.body[k].model = body[k];
    return actor;
}

constexpr std::uint16_t None = Client::Kernel::NoItemModel;

class ItemDrawingTest : public testing::Test
{
protected:
    void SetUp() override
    {
        for (const std::uint16_t model : Models)
            m_models.Add(model);
        m_batch.Begin(Client::Render::Pass3D{});
        m_owner.bones = m_bones;
        m_owner.blendMeshLight = &m_light;
        m_special.worldClock = 0.0f;
        m_context.special = &m_special;
    }

    Client::Core::Expected<void, std::string> DrawPart(const ItemPart& part)
    {
        return Client::Actors::Drawing::DrawItemPart(m_batch, m_models, m_owner, part, Clock, m_context,
                                                     [this](const glm::vec3& position)
                                                     { m_boxes.push_back(position); });
    }

    Client::Core::Expected<void, std::string> DrawWorn(const WornParts& parts, std::uint8_t characterClass)
    {
        return Client::Actors::Drawing::DrawWornParts(m_batch, m_models, m_owner, parts, characterClass, Clock,
                                                      m_context, [this](const glm::vec3& position)
                                                      { m_boxes.push_back(position); });
    }

    Client::Core::Expected<void, std::string> DrawPlayer(ActorState& actor, DrawnCharacter character = {})
    {
        character.onPartBox = [this](const glm::vec3& position) { m_boxes.push_back(position); };
        return Client::Actors::Drawing::DrawPlayerParts(m_batch, m_models, character, actor, Clock, m_context);
    }

    // The x of the first vertex of each triangle drawn, in order.
    [[nodiscard]] std::vector<float> DrawnX() const
    {
        std::vector<float> drawn;
        const auto vertices = m_batch.Vertices();
        for (std::size_t index = 0; index < vertices.size(); index += 3)
            drawn.push_back(vertices[index].position.x);
        return drawn;
    }

    // The color of the first vertex of each triangle drawn, in order.
    [[nodiscard]] std::vector<Color> DrawnColors() const
    {
        std::vector<Color> drawn;
        const auto vertices = m_batch.Vertices();
        for (std::size_t index = 0; index < vertices.size(); index += 3)
            drawn.push_back(vertices[index].color);
        return drawn;
    }

    // The owner of the pants of a grid: the character's cloths, the world they read and the body up to bone 0x11.
    void WearTheCloths()
    {
        m_models.AddGridPants(GridPants);
        m_owner.bones = m_body;
        m_owner.cloths = &m_cloths;
        m_owner.clothWorld = &m_world;
    }

    PartLibrary m_models;
    Client::Render::ModelBatch m_batch;
    std::array<BoneTransform, 1> m_bones{BoneTransform(1.0f)};
    std::vector<BoneTransform> m_body = std::vector<BoneTransform>(BodyBones, BoneTransform(1.0f));
    Client::Actors::Drawing::CharacterCloth m_cloths;
    Client::Models::ClothWorld m_world{.random = Client::Crt::CrtRandom(5)};
    float m_light = 1.0f;
    Client::Actors::Drawing::ItemSpecialDrawContext m_special;
    Client::Actors::Drawing::ItemDrawContext m_context;
    ItemPartOwner m_owner;
    std::vector<glm::vec3> m_boxes;
};

// 0x60cf99: at an alpha of 0.01f or less, nothing, not even the picking box.
TEST_F(ItemDrawingTest, APartAtAnAlphaOfOneHundredthDrawsNothing)
{
    m_owner.alpha = std::bit_cast<float>(0x3c23d70au);

    ASSERT_TRUE(DrawPart({.model = Armor}).HasValue());

    EXPECT_TRUE(m_batch.Vertices().empty());
    EXPECT_TRUE(m_boxes.empty());
}

// The record 0x60dbe0 zeroes has no mesh to draw; 0x4ebc80 publishes the picking box anyway.
TEST_F(ItemDrawingTest, AMissingModelDrawsNothingAndStillPublishesTheBox)
{
    m_owner.transform.position = {150.0f, 200.0f, 300.0f};

    ASSERT_TRUE(DrawPart({.model = 0x1214}).HasValue());

    EXPECT_TRUE(m_batch.Vertices().empty());
    ASSERT_EQ(m_boxes.size(), 1u);
    EXPECT_EQ(m_boxes.front(), m_owner.transform.position);
}

// 0x60d04d..0x60d14c: with the mode 1, the two passes of 0x60cd60 before the part; 0x60cd74: none with +0x78 & 0x4000.
TEST_F(ItemDrawingTest, TheOutlineGoesBeforeThePartAndNotOnARider)
{
    const std::array<ObjectOutlinePass, 2> passes{
        {{1.2f, Color{0.1f, 0.02f, 0.0f, 1.0f}}, {1.18f, Color{0.7f, 0.2f, 0.0f, 1.0f}}}};
    m_owner.outline = passes;

    ASSERT_TRUE(DrawPart({.model = Armor}).HasValue());

    const std::vector<Color> colors = DrawnColors();
    ASSERT_EQ(colors.size(), 3u);
    EXPECT_EQ(colors[0], passes[0].color);
    EXPECT_EQ(colors[1], passes[1].color);
    EXPECT_FLOAT_EQ(DrawnX()[2], X(Armor));

    m_batch.Begin(Client::Render::Pass3D{});
    m_owner.stateFlags = 0x4000;
    ASSERT_TRUE(DrawPart({.model = Armor}).HasValue());
    EXPECT_EQ(DrawnX(), std::vector<float>{X(Armor)});
}

// 0x50d3dc..0x50d4f5: k from 5 to 0, skipping the parts without a model.
TEST_F(ItemDrawingTest, TheWornPartsGoFromTheBootsToTheHead)
{
    const WornParts parts{ItemPart{.model = Head},   ItemPart{.model = Helm}, ItemPart{.model = Armor}, std::nullopt,
                          ItemPart{.model = Gloves}, ItemPart{.model = Boots}};

    ASSERT_TRUE(DrawWorn(parts, 0).HasValue());

    EXPECT_EQ(DrawnX(), (std::vector<float>{X(Boots), X(Gloves), X(Armor), X(Helm), X(Head)}));
    EXPECT_EQ(m_boxes.size(), 5u);
}

// 0x50d431: each part's model takes the skin 2 · (class & 7) + (class >> 3); its skin mesh (0x12e) goes on
// 0x12e + skin and its hair mesh (0x137) on 0x12f + skin.
TEST_F(ItemDrawingTest, TheClassSkinGoesOnTheSkinAndHairMeshesOfEachPart)
{
    m_models.Add(Armor, TextureSlot{Client::Data::Models::SkinTextureSlot});
    m_models.Add(Pants, TextureSlot{Client::Data::Models::HairTextureSlot});
    WornParts parts{};
    parts[2] = ItemPart{.model = Armor};
    parts[3] = ItemPart{.model = Pants};
    for (const int characterClass : {0, 1, 2, 3, 4, 9, 12})
    {
        SCOPED_TRACE(characterClass);
        m_batch.Begin(Client::Render::Pass3D{});

        ASSERT_TRUE(DrawWorn(parts, static_cast<std::uint8_t>(characterClass)).HasValue());

        const auto skin = SkinIndexOf(static_cast<std::uint8_t>(characterClass));
        const auto commands = m_batch.Commands();
        ASSERT_EQ(commands.size(), 2u);
        EXPECT_EQ(commands[0].state.texture, TextureSlot{static_cast<std::uint16_t>(0x12f + skin)});
        EXPECT_EQ(commands[1].state.texture, TextureSlot{static_cast<std::uint16_t>(0x12e + skin)});
    }
}

// 0x50d43d..0x50d46d: the class 4 helm stores sin(T · 0.001f) · 0.1f + 0.7f in +0x68, the light of the blend mesh: the
// head drawn after it takes it, and so do the boots of the next frame, drawn before the helm writes again.
TEST_F(ItemDrawingTest, TheClassFourHelmLightsTheHeadNowAndTheBootsNextFrame)
{
    m_owner.blendMesh = 0;
    const WornParts parts{ItemPart{.model = Head}, ItemPart{.model = Helm}, std::nullopt, std::nullopt, std::nullopt,
                          ItemPart{.model = Boots}};

    ASSERT_TRUE(DrawWorn(parts, 4).HasValue());
    EXPECT_EQ(m_light, 0.7f);
    const std::vector<Color> first = DrawnColors();

    m_batch.Begin(Client::Render::Pass3D{});
    m_special.worldClock = 1571.0f;
    ASSERT_TRUE(DrawWorn(parts, 4).HasValue());
    EXPECT_NEAR(m_light, 0.7 + 0.1 * Client::Math::RoundedSin(1.571), 1e-6);
    const std::vector<Color> second = DrawnColors();

    ASSERT_EQ(first.size(), 3u);
    ASSERT_EQ(second.size(), 3u);
    EXPECT_NE(first[0], first[2]);
    EXPECT_EQ(first[1], first[2]);
    EXPECT_EQ(second[0], first[2]);
    EXPECT_NE(second[2], first[2]);
}

// A class other than 4 leaves +0x68 alone, and so does a class 4 without a helm.
TEST_F(ItemDrawingTest, OnlyTheHelmOfTheClassFourWritesTheLight)
{
    WornParts parts{};
    parts[1] = ItemPart{.model = Helm};
    ASSERT_TRUE(DrawWorn(parts, 3).HasValue());
    EXPECT_EQ(m_light, 1.0f);

    parts[1].reset();
    parts[2] = ItemPart{.model = Armor};
    ASSERT_TRUE(DrawWorn(parts, 4).HasValue());
    EXPECT_EQ(m_light, 1.0f);
}

// 0x50d470..0x50d4a4: with the class 4 (or its second class), a helm 0x1012 + {0, 5, 6, 8, 9} draws its mask
// 0x429d + {0, 5, 6, 8, 9} instead, with the same skin.
TEST_F(ItemDrawingTest, TheClassFourWearsTheMaskOfAMaskedHelm)
{
    m_models.Add(Mask, TextureSlot{Client::Data::Models::SkinTextureSlot});
    WornParts parts{};
    parts[1] = ItemPart{.model = MaskedHelm};
    for (const int characterClass : {4, 12})
    {
        SCOPED_TRACE(characterClass);
        m_batch.Begin(Client::Render::Pass3D{});
        const auto skin = SkinIndexOf(static_cast<std::uint8_t>(characterClass));

        ASSERT_TRUE(DrawWorn(parts, static_cast<std::uint8_t>(characterClass)).HasValue());

        EXPECT_EQ(DrawnX(), std::vector<float>{X(Mask)});
        ASSERT_EQ(m_batch.Commands().size(), 1u);
        EXPECT_EQ(m_batch.Commands()[0].state.texture, TextureSlot{static_cast<std::uint16_t>(0x12e + skin)});
    }

    m_batch.Begin(Client::Render::Pass3D{});
    ASSERT_TRUE(DrawWorn(parts, 3).HasValue());
    EXPECT_EQ(DrawnX(), std::vector<float>{X(MaskedHelm)});
}

// 0x50d44b reads the world clock (0x5767b88).
TEST_F(ItemDrawingTest, TheClassFourHelmNeedsTheWorldClock)
{
    m_special.worldClock.reset();
    WornParts parts{};
    parts[1] = ItemPart{.model = Helm};

    const auto drawn = DrawWorn(parts, 4);

    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x50d44b"), std::string::npos) << drawn.Error();
}

// A model outside the records 0x60dbe0 zeroes would make the original write outside them: it cuts after the parts
// already drawn.
TEST_F(ItemDrawingTest, AModelOutsideTheZeroedRecordsCuts)
{
    WornParts parts{};
    parts[5] = ItemPart{.model = Boots};
    parts[0] = ItemPart{.model = 0x6e61};

    const auto drawn = DrawWorn(parts, 0);

    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x50d431"), std::string::npos) << drawn.Error();
    EXPECT_EQ(DrawnX(), std::vector<float>{X(Boots)});
}

// 0x60d18b: a caller without the part's record passes NULL, and the pants go without their cloth.
TEST_F(ItemDrawingTest, ThePantsWithAClothGoWithoutItWithoutTheirRecord)
{
    WearTheCloths();

    ASSERT_TRUE(DrawPart({.model = GridPants}).HasValue());

    EXPECT_EQ(DrawnX().size(), 58u);
    EXPECT_FALSE(m_cloths.PartAt(PantsSlot).Cloth().has_value());
    EXPECT_EQ(m_world.random.State(), Client::Crt::CrtRandom(5).State());
}

// 0x60d18b..0x60d425: in an original frame the pants' record builds the grid on mesh 2, which takes five steps, and
// 0x60b3d0 draws the record the grid wrote with the particles in its vertices.
TEST_F(ItemDrawingTest, ThePantsWearTheirClothInAnOriginalFrame)
{
    WearTheCloths();
    WornParts parts{};
    parts[PantsSlot] = ItemPart{.model = GridPants};

    ASSERT_TRUE(DrawWorn(parts, 0).HasValue());

    const auto& cloth = m_cloths.PartAt(PantsSlot).Cloth();
    ASSERT_TRUE(cloth.has_value());
    EXPECT_EQ(cloth->Columns(), 5);
    const auto vertices = m_batch.Vertices();
    ASSERT_EQ(vertices.size(), 58u * 3u);
    // After the two triangles of meshes 0 and 1, the first two of the grid: particles 0, 1 and 5, then 1, 6 and 5.
    constexpr std::array<std::size_t, 6> Corners{0, 1, 5, 1, 6, 5};
    for (std::size_t k = 0; k < Corners.size(); ++k)
        EXPECT_EQ(vertices[6 + k].position, cloth->Particles()[Corners[k]].position) << k;
    Client::Crt::CrtRandom expected(5);
    expected.Discard(20);
    EXPECT_EQ(m_world.random.State(), expected.State());
}

// Between original frames the pants draw their cloth as it was left, without a step or a rand().
TEST_F(ItemDrawingTest, BetweenOriginalFramesThePantsDrawTheirClothAsItWasLeft)
{
    WearTheCloths();
    WornParts parts{};
    parts[PantsSlot] = ItemPart{.model = GridPants};
    ASSERT_TRUE(DrawWorn(parts, 0).HasValue());
    const std::vector<float> first = DrawnX();
    const std::uint32_t state = m_world.random.State();

    m_batch.Begin(Client::Render::Pass3D{});
    m_context.originalFrame = false;
    ASSERT_TRUE(DrawWorn(parts, 0).HasValue());

    EXPECT_EQ(DrawnX(), first);
    EXPECT_EQ(m_world.random.State(), state);
}

// 0x60d3c8: the record of pants that no longer put a cloth releases it, and the character's cloths with it
// (0x4fb1a0(0, object, part)).
TEST_F(ItemDrawingTest, PantsThatNoLongerPutAClothReleaseTheCharactersCloths)
{
    WearTheCloths();
    WornParts parts{};
    parts[PantsSlot] = ItemPart{.model = GridPants};
    ASSERT_TRUE(DrawWorn(parts, 0).HasValue());
    m_cloths.FrameTheMonsterCloth(m_batch, 0x4a, Client::Models::ClothBody{.bones = m_body}, m_world, 0, 0.0f);
    ASSERT_EQ(m_cloths.Cloths().size(), 1u);

    parts[PantsSlot] = ItemPart{.model = Pants};
    ASSERT_TRUE(DrawWorn(parts, 0).HasValue());

    EXPECT_FALSE(m_cloths.PartAt(PantsSlot).Cloth().has_value());
    EXPECT_TRUE(m_cloths.Cloths().empty());
}

// 0x50d4e0: a player's parts are its object's (+0x1f8), from the boots to the head, where its character is drawn; each
// publishes the picking box there.
TEST_F(ItemDrawingTest, APlayerWearsTheActorsPartsWhereItsCharacterIsDrawn)
{
    ActorState actor = PlayerWearing(0, Head, {Helm, Armor, None, Gloves, Boots});
    DrawnCharacter character;
    character.object.position = {100.0f, 0.0f, 0.0f};

    ASSERT_TRUE(DrawPlayer(actor, character).HasValue());

    EXPECT_EQ(DrawnX(), (std::vector<float>{X(Boots) + 100.0f, X(Gloves) + 100.0f, X(Armor) + 100.0f, X(Helm) + 100.0f,
                                            X(Head) + 100.0f}));
    EXPECT_EQ(m_boxes, std::vector<glm::vec3>(5, character.object.position));
}

// 0x50d4e0 passes the character's own record: its pants wear the cloth of the character's cloths.
TEST_F(ItemDrawingTest, APlayerWearsThePantsClothOfItsCharacter)
{
    m_models.AddGridPants(GridPants);
    ActorState actor = PlayerWearing(0, None, {None, None, GridPants, None, None});
    DrawnCharacter character;
    character.cloth = &m_cloths;
    character.clothWorld = &m_world;

    ASSERT_TRUE(DrawPlayer(actor, character).HasValue());

    EXPECT_TRUE(m_cloths.PartAt(PantsSlot).Cloth().has_value());
}

// 0x60d056..0x60d14c: under the mouse, each part goes with the two passes of a player (+0x88 at 1), at +0x94 and
// 0.02f less, before it.
TEST_F(ItemDrawingTest, APlayerUnderTheMouseOutlinesEachPartWithThePlayersColors)
{
    ActorState actor = PlayerWearing(0, None, {None, Armor, None, None, None});
    DrawnCharacter character;
    character.outlined = true;

    ASSERT_TRUE(DrawPlayer(actor, character).HasValue());

    const std::vector<Color> colors = DrawnColors();
    ASSERT_EQ(colors.size(), 3u);
    EXPECT_EQ(colors[0], (Color{0.1f, 0.03f, 0.0f, 1.0f}));
    EXPECT_EQ(colors[1], (Color{0.7f, 0.2f, 0.0f, 1.0f}));
}

// 0x50d43d..0x50d46d: the class 4 helm writes +0x68 in an original frame; a draw between two original frames leaves it
// as the last one did, for the boots of the next one.
TEST_F(ItemDrawingTest, OnlyAnOriginalFrameKeepsTheLightOfTheClassFourHelm)
{
    ActorState actor = PlayerWearing(4, Head, {Helm, None, None, None, Boots});
    m_special.worldClock = 1571.0f;

    m_context.originalFrame = false;
    ASSERT_TRUE(DrawPlayer(actor).HasValue());
    EXPECT_EQ(actor.blendMeshLight, 1.0f);

    m_context.originalFrame = true;
    ASSERT_TRUE(DrawPlayer(actor).HasValue());
    EXPECT_NEAR(actor.blendMeshLight, 0.7 + 0.1 * Client::Math::RoundedSin(1.571), 1e-6);
}

// 0x60cc29: an ancient part at the floor of its pulse draws one rand() into the model's choice (+0xc0) per original
// frame. A second draw inside the same original frame leaves the CRT and the choices as one draw did.
TEST_F(ItemDrawingTest, TwoDrawsInOneOriginalFrameDrawTheAncientRandomOnce)
{
    ActorState actor = PlayerWearing(0, None, {None, Armor, None, None, None});
    actor.body[1].flags1c = 1;
    // The selection trace's clock, where the ancient pulse is at its floor.
    m_special.worldClock = 26437420.0f;
    Client::Crt::CrtRandom random(0x60cc29);
    std::map<std::uint16_t, std::int32_t> selections;
    m_special.random = &random;
    m_context.selections = &selections;

    ASSERT_TRUE(DrawPlayer(actor).HasValue());
    const auto drawnOnce = random.State();
    const auto chosenOnce = selections;
    m_context.originalFrame = false;
    ASSERT_TRUE(DrawPlayer(actor).HasValue());

    EXPECT_NE(drawnOnce, Client::Crt::CrtRandom(0x60cc29).State());
    ASSERT_EQ(chosenOnce.size(), 1u);
    EXPECT_EQ(random.State(), drawnOnce);
    EXPECT_EQ(selections, chosenOnce);
}

// 0x60c5d1..0x60c73b: the object's state (+0x78) sets the model's color instead of the level's: the poison green, cyan
// with the ice too, the ice or the locked one light blue and the still one blue. A +4 part loses its pulse.
TEST_F(ItemDrawingTest, TheStateColorsThePartInsteadOfItsLevel)
{
    ASSERT_TRUE(DrawPart({.model = Armor}).HasValue());
    const Color plain = DrawnColors().front();
    const float low = std::bit_cast<float>(0x3e99999au);
    m_context.stackTheSkull = [](const glm::vec3&) -> Client::Core::Expected<void, std::string> { return {}; };
    const std::array<std::pair<std::uint32_t, glm::vec3>, 6> states{{{0x1, {low, 1.0f, 0.5f}},
                                                                     {0x3, {low, 1.0f, 1.0f}},
                                                                     {0x2, {low, 0.5f, 1.0f}},
                                                                     {0x20, {low, 0.5f, 1.0f}},
                                                                     {0x1000, {0.0f, 0.0f, 1.0f}},
                                                                     {0x1001, {low, 1.0f, 0.5f}}}};
    for (const auto& [flags, tint] : states)
    {
        SCOPED_TRACE(flags);
        m_batch.Begin(Client::Render::Pass3D{});
        m_owner.stateFlags = flags;

        ASSERT_TRUE(DrawPart({.model = Armor, .level = 4}).HasValue());

        const Color drawn = DrawnColors().front();
        EXPECT_FLOAT_EQ(drawn.red, plain.red * tint.x);
        EXPECT_FLOAT_EQ(drawn.green, plain.green * tint.y);
        EXPECT_FLOAT_EQ(drawn.blue, plain.blue * tint.z);
    }
}

// 0x60cb48..0x60cb63: neither the excellent nor the ancient passes with 0x20 (locked) or 0x4000; the other states keep
// them.
TEST_F(ItemDrawingTest, TheLockedAndTheHiddenOnesGoWithoutTheirOptions)
{
    const std::array<std::pair<std::uint32_t, std::size_t>, 4> states{{{0x0, 2}, {0x2, 2}, {0x20, 1}, {0x4000, 1}}};
    for (const auto& [flags, triangles] : states)
    {
        SCOPED_TRACE(flags);
        m_batch.Begin(Client::Render::Pass3D{});
        m_owner.stateFlags = flags;

        ASSERT_TRUE(DrawPart({.model = Armor, .excellent = 1}).HasValue());

        EXPECT_EQ(DrawnX().size(), triangles);
    }
}

// 0x60c5e4..0x60c625: with 0x4000, the chrome shell alone (0x4ef0c0 with 0x4040, 0.5f and the texture 0x620), not the
// body or its level's passes.
TEST_F(ItemDrawingTest, TheHiddenOneDrawsOnlyItsChromeShell)
{
    m_owner.stateFlags = 0x4000;

    ASSERT_TRUE(DrawPart({.model = Armor, .level = 9}).HasValue());

    const auto commands = m_batch.Commands();
    ASSERT_EQ(commands.size(), 1u);
    EXPECT_EQ(commands[0].state.texture, TextureSlot{0x620});
    EXPECT_EQ(commands[0].state.blend, Client::Render::ModelBlend::Additive);
    // 0x4ed3fd: the additive pass takes the 0.5 into the color.
    EXPECT_EQ(DrawnColors().front(), (Color{0.5f, 0.5f, 0.5f, 1.0f}));
}

// 0x60c6a5..0x60c6d0: with 0x1000 and without the poison, each draw in an original frame stacks the object's skull
// again with the light 0x60b3d0 received; between original frames, with the poison or with 0x4000, it does not.
TEST_F(ItemDrawingTest, TheStillOneStacksItsSkullInEachOriginalFrame)
{
    std::vector<glm::vec3> stacked;
    m_context.stackTheSkull = [&stacked](const glm::vec3& light) -> Client::Core::Expected<void, std::string>
    {
        stacked.push_back(light);
        return {};
    };
    m_owner.light = {0.2f, 0.4f, 0.6f};
    m_owner.stateFlags = 0x1000;

    ASSERT_TRUE(DrawPart({.model = Armor}).HasValue());
    m_context.originalFrame = false;
    ASSERT_TRUE(DrawPart({.model = Armor}).HasValue());
    m_context.originalFrame = true;
    for (const std::uint32_t flags : {0x1001u, 0x5000u})
    {
        m_owner.stateFlags = flags;
        ASSERT_TRUE(DrawPart({.model = Armor}).HasValue());
    }

    EXPECT_EQ(stacked, std::vector<glm::vec3>{m_owner.light});
}

// Without whoever stacks its skull, the still one stops at 0x60c6d0.
TEST_F(ItemDrawingTest, TheStillOneWithoutItsSkullStops)
{
    m_owner.stateFlags = 0x1000;

    const auto drawn = DrawPart({.model = Armor});

    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x60c6d0"), std::string::npos) << drawn.Error();
}
} // namespace

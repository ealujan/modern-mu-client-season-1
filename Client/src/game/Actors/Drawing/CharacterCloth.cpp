#include "Actors/Drawing/CharacterCloth.h"

#include "Tables/ItemCode.h"
#include "Core/IClock.h"
#include "Kernel/CharacterClass.h"
#include "Kernel/StepTime.h"
#include "Maps/ClothWind.h"
#include "Maps/MapId.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Models/Animation.h"
#include "Models/Cloth.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/ClothCarry.h"
#include "Actors/Drawing/PartCloth.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// Contract: Client/docs/research/06-render-escenas-y-ui.md, "La tela de la clase 4" (§ Las telas en 0x50ba30); each
// frame, against the real code of the emulated main.exe (tests/vectors/cloth).
namespace Client::Actors::Drawing
{
namespace
{
namespace ItemModels = Tables::ItemModels;

using Models::Cloth;
using Models::ClothShape;
using Render::TextureSlot;

constexpr std::uint16_t ArmorClass05 = 0x221e;
constexpr std::uint16_t LordsCape = static_cast<std::uint16_t>(ItemModels::CapeOfLord);
constexpr std::uint16_t ClothMonster = 0x37;
constexpr std::uint32_t Hidden = 0x4000;
constexpr std::uint32_t Still = 0x1000;
// 0x3ba3d70a, the dt of 0x50ba30.
constexpr float StepTime = 0.005f;
constexpr int StepsPerFrame = 5;
// Maps 0x12 to 0x17, where there is no cloth.
constexpr std::uint8_t FirstClothlessMap = Maps::LowByte(Maps::FirstChaosCastleMap);
constexpr std::uint8_t LastClothlessMap = Maps::LowByte(Maps::LastChaosCastleMap);

// The spheres of the Dark Lord's cloths: those of the 0x256 capes (bone 17) and those of the third one.
struct Sphere
{
    glm::vec3 local;
    float radius;
    std::int32_t bone;
};
constexpr std::array<Sphere, 2> FrontSpheres{{{{-10.0f, 20.0f, 20.0f}, 27.0f, 17}, {{10.0f, 20.0f, 20.0f}, 27.0f, 17}}};
constexpr std::array<Sphere, 4> BackSpheres{{{{-10.0f, -10.0f, -10.0f}, 25.0f, 17},
                                             {{10.0f, -10.0f, -10.0f}, 25.0f, 17},
                                             {{-10.0f, -10.0f, 20.0f}, 27.0f, 17},
                                             {{10.0f, -10.0f, 20.0f}, 27.0f, 17}}};
constexpr Sphere FourthSphere{{0.0f, -15.0f, -20.0f}, 30.0f, 2};
constexpr std::array<Sphere, 3> MonsterSpheres{
    {{{-10.0f, -10.0f, -10.0f}, 35.0f, 17}, {{10.0f, -10.0f, -10.0f}, 35.0f, 17}, {{0.0f, -10.0f, -40.0f}, 50.0f, 19}}};

// The arguments of each init, as 0x50ba30 pushes them (the PUSH numbers).
constexpr ClothShape LordsFrontCloth{.bone = 20,
                                     .anchor = {0.0f, 0.0f, 20.0f},
                                     .columns = 6,
                                     .rows = 5,
                                     .width = 30.0f,
                                     .height = 70.0f,
                                     .front = TextureSlot{0x256},
                                     .back = TextureSlot{0x256},
                                     .flags = 0xc0000205};
constexpr ClothShape LordsSecondCloth{.bone = 20,
                                      .anchor = {0.0f, 5.0f, 18.0f},
                                      .columns = 5,
                                      .rows = 5,
                                      .width = 30.0f,
                                      .height = 70.0f,
                                      .front = TextureSlot{0x256},
                                      .back = TextureSlot{0x256},
                                      .flags = 0x80002205};
constexpr ClothShape LordsCapeCloth{.bone = 19,
                                    .anchor = {0.0f, 8.0f, 10.0f},
                                    .columns = 10,
                                    .rows = 10,
                                    .width = 180.0f,
                                    .height = 180.0f,
                                    .front = TextureSlot{0x257},
                                    .back = TextureSlot{0x257},
                                    .flags = 0x1005};
// The fourth: built with the array (y = 10, 0x1406) and built again on top in the following frames (y = 8, 0x1407).
constexpr ClothShape LordsFourthCloth{.bone = 18,
                                      .anchor = {0.0f, 10.0f, -5.0f},
                                      .columns = 5,
                                      .rows = 5,
                                      .width = 50.0f,
                                      .height = 90.0f,
                                      .front = TextureSlot{0x6ea},
                                      .back = TextureSlot{0x6ea},
                                      .flags = 0x1406};
constexpr ClothShape LordsFourthAgain{.bone = 18,
                                      .anchor = {0.0f, 8.0f, -5.0f},
                                      .columns = 5,
                                      .rows = 5,
                                      .width = 50.0f,
                                      .height = 90.0f,
                                      .front = TextureSlot{0x6ea},
                                      .back = TextureSlot{0x6ea},
                                      .flags = 0x1407};
constexpr ClothShape MonsterCloth{.bone = 19,
                                  .anchor = {0.0f, 10.0f, 0.0f},
                                  .columns = 10,
                                  .rows = 10,
                                  .width = 55.0f,
                                  .height = 140.0f,
                                  .front = TextureSlot{0x252},
                                  .back = TextureSlot{0x252},
                                  .flags = 0x1001};
constexpr ClothShape RobeCloth{.bone = 19,
                               .anchor = {0.0f, 10.0f, 0.0f},
                               .columns = 10,
                               .rows = 10,
                               .width = 75.0f,
                               .height = 120.0f,
                               .front = TextureSlot{0x250},
                               .back = TextureSlot{0x251},
                               .flags = 0x405};

// 0x50c2ca..0x50c313, +0x376 at 0x4d (type 0x189), and 0x50c5fa..0x50c629, 0x47, 0x4a and 0x12d.
constexpr std::uint16_t PhoenixMonster = 0x4d;
constexpr ClothShape PhoenixCloth{.bone = 10,
                                  .anchor = {0.0f, -10.0f, 0.0f},
                                  .columns = 5,
                                  .rows = 12,
                                  .width = 15.0f,
                                  .height = 240.0f,
                                  .front = TextureSlot{0x629},
                                  .back = TextureSlot{0x629},
                                  .flags = 0x1100};
constexpr Sphere PhoenixSphere{{0.0f, 0.0f, 40.0f}, 30.0f, 10};
constexpr ClothShape BannerCloth{.bone = 0x13,
                                 .anchor = {0.0f, 10.0f, 0.0f},
                                 .columns = 5,
                                 .rows = 15,
                                 .width = 30.0f,
                                 .height = 300.0f,
                                 .front = TextureSlot{0x255},
                                 .back = TextureSlot{0x255},
                                 .flags = 0x1100};
// 0x50c5ad..0x50c5bb: SUB 0x47, NEG, SBB and AND 2 on 0x253: 0x47 with 0x253, the others with 0x255.
constexpr TextureSlot FirstBannerTexture{0x253};

template <std::size_t N> void AddSpheres(Cloth& cloth, const std::array<Sphere, N>& spheres)
{
    for (const Sphere& sphere : spheres)
    {
        cloth.AddSphere(sphere.local, sphere.radius, sphere.bone);
    }
}

Render::ModelBlend BlendOf(Models::ClothBlend blend, Render::ModelBlend previous)
{
    switch (blend)
    {
    case Models::ClothBlend::Opaque:
        return Render::ModelBlend::Opaque;
    case Models::ClothBlend::Alpha:
        return Render::ModelBlend::Alpha;
    case Models::ClothBlend::Additive:
        return Render::ModelBlend::Additive;
    case Models::ClothBlend::Previous:
        return previous;
    }
    return previous;
}
} // namespace

bool WearsACloth(std::uint8_t characterClass, std::uint8_t map)
{
    const Kernel::CharacterClass base = Kernel::BaseClassOf(characterClass);
    return (base == Kernel::CharacterClass::MagicGladiator || base == Kernel::CharacterClass::DarkLord) &&
           !(map >= FirstClothlessMap && map <= LastClothlessMap);
}

bool WearsTheMonsterCloth(std::uint16_t monster, std::uint8_t map)
{
    return monster == ClothMonster && !(map >= FirstClothlessMap && map <= LastClothlessMap);
}

bool WearsAGridClothOfItsOwn(std::uint16_t monster)
{
    return monster == PhoenixMonster || monster == 0x47 || monster == 0x4a || monster == 0x12d;
}

void CharacterCloth::FrameTheMonsterCloth(Render::ModelBatch& batch, std::uint16_t monster,
                                          const Models::ClothBody& body, Models::ClothWorld& world, std::uint8_t map,
                                          float worldTime, const Kernel::StepTime& time)
{
    m_flares.clear();
    if (m_cloths.empty())
    {
        // 0x50c291..0x50c31e and 0x50c5ad..0x50c632: new(0x64) of one, built with its shape, and +0x18c at 1.
        m_cloths.assign(1, Cloth{});
        if (monster == PhoenixMonster)
        {
            m_cloths[0].Build(PhoenixCloth, body);
            m_cloths[0].AddSphere(PhoenixSphere.local, PhoenixSphere.radius, PhoenixSphere.bone);
        }
        else
        {
            ClothShape banner = BannerCloth;
            if (monster == 0x47)
                banner.front = banner.back = FirstBannerTexture;
            m_cloths[0].Build(banner, body);
        }
        m_count = 1;
    }
    m_simulatedBody = SimulatedBodyOf(body);
    // 0x50c337 and 0x50c648: 0x455190(0.005f, 5) on the first, with the fixed dt.
    const Kernel::FrameSubsteps steps = time.EvenFrameSteps(StepsPerFrame); // 0x50c328
    if (!m_cloths[0].Simulate(StepTime * steps.length, steps.count, body, world, Maps::ClothWindForMap(map)))
    {
        // 0x4fb1a0(character, object, 0): releases them, and the parts'; the next frame, with +0x190 at 0, builds it
        // again.
        for (Cloth& released : m_cloths)
            released.Release();
        m_cloths.clear();
        m_count = 0;
        m_simulatedBody.reset();
        ReleaseTheParts();
        return;
    }
    // 0x50c35c and 0x50c669: the +0x18 with (0, 0).
    Draw(batch, m_cloths[0], PlainClothColor, worldTime);
}

void CharacterCloth::DrawTheMonsterCloth(Render::ModelBatch& batch, const Models::ClothBody& body, float worldTime)
{
    m_flares.clear();
    if (m_cloths.empty())
        return;
    const Cloth& cloth = m_cloths[0];
    const std::optional<ClothCarry> carry =
        m_simulatedBody ? ClothCarryOf(*m_simulatedBody, body, cloth.Bone()) : std::nullopt;
    Draw(batch, cloth, PlainClothColor, worldTime, carry);
}

void CharacterCloth::ReleaseResources()
{
    ReleaseTheObjectCloths();
    ReleaseTheParts();
}

void CharacterCloth::ReleaseForThePart(std::size_t part)
{
    ReleaseTheObjectCloths();
    m_parts.at(part).Release();
}

void CharacterCloth::ReleaseTheObjectCloths()
{
    for (Cloth& cloth : m_cloths)
    {
        cloth.Release();
    }
    m_cloths.clear();
    m_simulatedBody.reset();
    m_count = 0;
    m_flares.clear();
    m_onTheMesh.Release();
}

void CharacterCloth::ReleaseTheParts()
{
    for (PartCloth& part : m_parts)
        part.Release();
}

void CharacterCloth::Build(const ClothWearer& wearer, const Models::ClothBody& body)
{
    if (Kernel::BaseClassOf(wearer.characterClass) == Kernel::CharacterClass::DarkLord)
    {
        // 0x50d5b9: the array of four, three built and the fourth only with ArmorClass05; +0x18c at 3.
        m_cloths.assign(4, Cloth{});
        m_cloths[0].Build(LordsFrontCloth, body);
        m_cloths[0].SetWindBytes(10, 50);
        AddSpheres(m_cloths[0], FrontSpheres);
        m_cloths[1].Build(LordsSecondCloth, body);
        m_cloths[1].SetWindBytes(8, 40);
        AddSpheres(m_cloths[1], FrontSpheres);
        m_cloths[2].Build(LordsCapeCloth, body);
        AddSpheres(m_cloths[2], BackSpheres);
        if (wearer.armor == ArmorClass05)
        {
            m_cloths[3].Build(LordsFourthCloth, body);
            m_cloths[3].AddSphere(FourthSphere.local, FourthSphere.radius, FourthSphere.bone);
        }
        m_count = 3;
        return;
    }
    // 0x50d812: a single one, that of monster 0x37 or that of class 3.
    m_cloths.assign(1, Cloth{});
    if (wearer.monster == ClothMonster)
    {
        m_cloths[0].Build(MonsterCloth, body);
        AddSpheres(m_cloths[0], MonsterSpheres);
    }
    else
    {
        m_cloths[0].Build(RobeCloth, body);
        AddSpheres(m_cloths[0], BackSpheres);
    }
    m_count = 1;
}

void CharacterCloth::Frame(Render::ModelBatch& batch, const ClothWearer& wearer, const Models::ClothBody& body,
                           Models::ClothWorld& world, std::uint8_t map, float worldTime, bool wears,
                           const glm::vec3& color, const Kernel::StepTime& time)
{
    RunTheBlock(&batch, wearer, body, world, map, worldTime, wears, color,
                time.EvenFrameSteps(StepsPerFrame)); // 0x50db0c
}

void CharacterCloth::Advance(Render::ModelBatch& batch, const ClothWearer& wearer, const Models::ClothBody& body,
                             Models::ClothWorld& world, std::uint8_t map, Core::Duration clock, bool wears,
                             const glm::vec3& color, Models::OriginalFramePace pace, const Kernel::StepTime& time)
{
    const Kernel::FrameSubsteps steps = time.EvenFrameSteps(StepsPerFrame); // 0x50db0c
    const auto worldTime = static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(clock).count());
    const int frames = m_frames.FramesAt(clock, pace);
    if (frames == 0)
    {
        DrawTheCloths(batch, wearer, body, worldTime, wears, color);
        return;
    }
    for (int frame = 0; frame + 1 < frames; ++frame)
    {
        RunTheBlock(nullptr, wearer, body, world, map, worldTime, wears, color, steps);
    }
    RunTheBlock(&batch, wearer, body, world, map, worldTime, wears, color, steps);
}

void CharacterCloth::DrawCurrent(Render::ModelBatch& batch, const ClothWearer& wearer, const Models::ClothBody& body,
                                 Core::Duration clock, bool wears, const glm::vec3& color)
{
    const auto worldTime = static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(clock).count());
    DrawTheCloths(batch, wearer, body, worldTime, wears, color);
}

void CharacterCloth::DrawTheCloths(Render::ModelBatch& batch, const ClothWearer& wearer, const Models::ClothBody& body,
                                   float worldTime, bool wears, const glm::vec3& color)
{
    m_flares.clear();
    if (!wears || (wearer.objectFlags & Hidden) != 0)
    {
        return;
    }
    const bool darkLord = Kernel::BaseClassOf(wearer.characterClass) == Kernel::CharacterClass::DarkLord;
    for (std::size_t index = 0; index < m_count && index < m_cloths.size(); ++index)
    {
        if (darkLord && index == 2 && wearer.wings != LordsCape && color == PlainClothColor)
        {
            continue;
        }
        const Cloth& cloth = m_cloths[index];
        const std::optional<ClothCarry> carry =
            m_simulatedBody ? ClothCarryOf(*m_simulatedBody, body, cloth.Bone()) : std::nullopt;
        Draw(batch, cloth, color, worldTime, carry);
    }
}

void CharacterCloth::DropTheCloths()
{
    for (Cloth& released : m_cloths)
    {
        released.Release();
    }
    m_cloths.clear();
    m_count = 0;
}

bool CharacterCloth::PrepareTheCloths(const ClothWearer& wearer, const Models::ClothBody& body, bool darkLord)
{
    // The array holds four with class 4 and one with the others. If the class changed on the same cloth, the original
    // would read outside the array: MuRet releases them and builds them again.
    if (!m_cloths.empty() && m_cloths.size() != (darkLord ? 4u : 1u))
    {
        DropTheCloths();
    }
    const bool built = m_cloths.empty();
    if (built)
    {
        Build(wearer, body);
    }
    else if (darkLord)
    {
        // 0x50d998..0x50da67: the fourth is built on top, without releasing it (the sphere stays twice and the flags at
        // 0x1406 | 0x1407), or released with another armor.
        if (wearer.armor == ArmorClass05)
        {
            if (m_count == 3)
            {
                m_cloths[3].Build(LordsFourthAgain, body);
                m_cloths[3].AddSphere(FourthSphere.local, FourthSphere.radius, FourthSphere.bone);
                m_count = 4;
            }
        }
        else if (m_count == 4)
        {
            m_cloths[3].Release();
            m_count = 3;
        }
    }
    return built;
}

void CharacterCloth::RunTheBlock(Render::ModelBatch* batch, const ClothWearer& wearer, const Models::ClothBody& body,
                                 Models::ClothWorld& world, std::uint8_t map, float worldTime, bool wears,
                                 const glm::vec3& color, Kernel::FrameSubsteps steps)
{
    m_flares.clear();
    if (!wears)
    {
        return;
    }
    const bool darkLord = Kernel::BaseClassOf(wearer.characterClass) == Kernel::CharacterClass::DarkLord;
    const bool built = PrepareTheCloths(wearer, body, darkLord);
    if ((wearer.objectFlags & Hidden) != 0)
    {
        // Built on this body and not simulated: an intermediate draw carries them from it, not from the body of an
        // earlier simulation.
        if (built)
            m_simulatedBody = SimulatedBodyOf(body);
        return;
    }
    // The body of this simulation, from which an intermediate draw carries each cloth.
    m_simulatedBody = SimulatedBodyOf(body);
    const auto fallbackWind = Maps::ClothWindForMap(map);
    // 0x50da67..0x50db57: each cloth, its five steps and its draw; the Dark Lord's third, only with the cape or with a
    // duel's color.
    for (std::size_t index = 0; index < m_count; ++index)
    {
        const bool withoutTheCape = darkLord && index == 2 && wearer.wings != LordsCape && color == PlainClothColor;
        if (withoutTheCape)
        {
            continue;
        }
        const float dt = (wearer.objectFlags & Still) != 0 ? 0.0f : StepTime * steps.length;
        Cloth& cloth = m_cloths[index];
        if (!cloth.Simulate(dt, steps.count, body, world, fallbackWind))
        {
            // 0x4fb1a0(character, object, 0): releases them all and the parts'; the next frame, with +0x190 at 0,
            // builds them again.
            DropTheCloths();
            ReleaseTheParts();
            break;
        }
        if (batch != nullptr)
        {
            Draw(*batch, cloth, color, worldTime);
        }
    }
}

// 0x455930: the blend, the color (that of 0x50ba30, or the glow's) and the two faces of squares, each in two triangles.
// With `carry`, the particles and the flares are carried.
void CharacterCloth::Draw(Render::ModelBatch& batch, const Cloth& cloth, const glm::vec3& color, float worldTime,
                          const std::optional<ClothCarry>& carry)
{
    const auto placed = [&carry](const glm::vec3& position) { return carry ? carry->Carried(position) : position; };
    const Render::ModelBlend blend = BlendOf(Models::FaceBlendOf(cloth.Flags()), m_lastBlend);
    m_lastBlend = blend;
    glm::vec3 faceColor = color;
    if ((cloth.Flags() & Models::ClothGlows) != 0)
    {
        const float glow = Cloth::GlowAt(worldTime);
        for (Models::ClothFlare flare : cloth.Flares(glow))
        {
            flare.position = placed(flare.position);
            m_flares.push_back(flare);
        }
        faceColor = glm::vec3(glow);
    }
    const Render::Color vertexColor{faceColor.r, faceColor.g, faceColor.b, 1.0f};
    const auto particles = cloth.Particles();
    for (const bool front : {true, false})
    {
        if (!front && !cloth.DrawsTheBack())
        {
            continue;
        }
        batch.SetState(Render::ModelDrawState{.texture = front ? cloth.Front() : cloth.Back(), .blend = blend});
        const std::vector<Models::ClothCorner> corners = cloth.Corners(front);
        for (std::size_t q = 0; q + 3 < corners.size(); q += 4)
        {
            std::array<Render::ModelVertex, 4> square{};
            for (std::size_t c = 0; c < 4; ++c)
            {
                const Models::ClothCorner& corner = corners[q + c];
                square[c] = Render::ModelVertex{
                    .position = placed(particles[static_cast<std::size_t>(corner.particle)].position),
                    .uv = corner.uv,
                    .color = vertexColor,
                };
            }
            batch.Triangle({square[0], square[1], square[2]});
            batch.Triangle({square[0], square[2], square[3]});
        }
    }
}
} // namespace Client::Actors::Drawing

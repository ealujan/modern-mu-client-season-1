#include "WorldObjects/ObjectFrameSprites.h"

#include "Assets/EffectTextures.h"
#include "Core/Expected.h"
#include "Kernel/ObjectPass.h"
#include "Crt/CrtRandom.h"
#include "Math/Angles.h"
#include "Math/FloatConstants.h"
#include "Math/X87.h"
#include "Models/Animation.h"
#include "Models/Pose.h"
#include "Models/Skeleton.h"
#include "Math/Ftol.h"
#include "Particles/Sprites.h"
#include "WorldObjects/WorldObjects.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace Client::WorldObjects
{
namespace
{
constexpr std::uint16_t GlowTexture = Assets::Flare01Texture.value;
constexpr std::uint16_t MagicGroundTexture = 0x61e;
constexpr std::uint16_t LightningTexture = 0x5d5;
// 0x6b88d4 (0.01f), 0x6b87f8 (5), 0x6b8a20 (0.6f), 0x6b89dc (0.3f), 0x6b87b8 (0.1f), 0x6b8854 (0.2f), 0x6b87b4 (0.4f),
// 0x6b8a38 (0.8f) and 0x6b88f0 (260).
constexpr double Hundredth = Math::HundredthAsDouble;
constexpr double GlowSize = 5.0;
constexpr double EmberRed = static_cast<double>(std::bit_cast<float>(0x3f19999au));
constexpr double EmberGreen = static_cast<double>(std::bit_cast<float>(0x3e99999au));
constexpr double EmberBlue = static_cast<double>(std::bit_cast<float>(0x3dcccccdu));
constexpr double MagicGreen = static_cast<double>(std::bit_cast<float>(0x3e4ccccdu));
constexpr double LightningRed = static_cast<double>(std::bit_cast<float>(0x3ecccccdu));
constexpr double LightningGreen = static_cast<double>(std::bit_cast<float>(0x3f4ccccdu));
constexpr double Lift = 260.0;
constexpr double TurnPerMs = static_cast<double>(std::bit_cast<float>(0x3dcccccdu));
using Math::FullTurn;
// 0x3e99999a, 0x3fc00000 and 0x40200000.
constexpr float SmallSprite = std::bit_cast<float>(0x3e99999au);
constexpr float LargeSprite = 1.5f;
constexpr float BeamSprite = 2.5f;
// 0x603281..0x60328f (0x43160000)
constexpr glm::vec3 DeviasBeamOffset{0.0f, 0.0f, 150.0f};
constexpr std::int16_t DeviasBeamObject = 0x64;
constexpr std::int16_t DeviasSwitchingObject = 0x67;
// 0x60321f: rand() & 0x8000001f, the 32-bit signed remainder.
constexpr int SwitchOdds = 32;
constexpr std::uint8_t RestingAction = 0;
constexpr std::uint8_t SwitchedAction = 1;
// 0x6002e0's try level (+0x60, at −1): read as float, NaN; 0x5fccc0 propagates it to all three axes.
constexpr float StackNaN = std::bit_cast<float>(0xffffffffu);

using Math::F32;

// 0x602ef4..0x602f18: L, stored as float.
float FrameLight(int commonRandom)
{
    constexpr int LightSpan = 30, LightBase = 70;
    return F32(static_cast<double>(commonRandom % LightSpan + LightBase) * Hundredth);
}

glm::vec3 EmberLight(float light)
{
    const auto value = static_cast<double>(light);
    return {F32(value * EmberRed), F32(value * EmberGreen), F32(value * EmberBlue)};
}

// 0x4ec110's output with 0x602ed0's offset at [ebp − 0x28], which nobody wrote: with the object posed, 0x602e90 called
// 0x6002e0 at the same stack place and its [ebp − 8] (0x6b628b), its try level (−1) and its saved ebp stayed there. y
// is NaN, and so is the output.
Core::Expected<glm::vec3, std::string> StackPoint(bool posed, std::string_view address)
{
    if (!posed)
        return Core::Unexpected(std::format("{}: el desplazamiento de 0x4ec110 es lo que dejó 0x5ffdf0 en la pila "
                                            "(el objeto no se posó), y no está leído",
                                            address));
    return glm::vec3(StackNaN);
}

Core::Expected<void, std::string> CreateSprite(const Kernel::GameObjectPass& pass, std::uint16_t texture,
                                               const glm::vec3& position, float scale, const glm::vec3& light,
                                               float rotation, std::string_view address)
{
    if (pass.sprites == nullptr)
        return Core::Unexpected(std::format("{}: falta el pool de sprites (0x5491e0)", address));
    // 0x5491e0(texture, point, scale, light, object, turn, 0): MuRet does not keep the sprite's owner (Q-C303).
    static_cast<void>(pass.sprites->Create(texture, position, scale, light, rotation, 0));
    return {};
}

// 0x6037bb/0x6038ba: ftol of clock · 0.1f from the stack, its signed remainder of 360 and fild to float.
float ClockTurn(float worldClock)
{
    return static_cast<float>(Math::FtolLow(static_cast<double>(worldClock) * TurnPerMs) % FullTurn);
}

// 0x6038ed..0x6039c3: the turn pairs r and −r on bones 15, 19 and 21.
Core::Expected<void, std::string> BoneSprites(const Kernel::GameObjectPass& pass, std::uint16_t texture,
                                              const glm::vec3& light)
{
    struct BonePair
    {
        std::size_t bone;
        float scale;
    };
    constexpr std::array<BonePair, 3> Pairs{{{15, SmallSprite}, {19, SmallSprite}, {21, LargeSprite}}};
    const float turn = ClockTurn(pass.worldClock);
    for (const BonePair& pair : Pairs)
    {
        const auto point = Kernel::ObjectBonePoint(pass, pair.bone, glm::vec3(0.0f));
        if (!point.HasValue())
            return Core::Unexpected(point.Error());
        for (const float rotation : {turn, -turn})
        {
            if (auto created = CreateSprite(pass, texture, point.Value(), pair.scale, light, rotation, "0x603907");
                !created.HasValue())
                return created;
        }
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> StepMerchantAnimalFrame(const Kernel::WorldObject& object, int commonRandom,
                                                          const Kernel::GameObjectPass& pass, bool posed)
{
    static_cast<void>(object);
    const float light = FrameLight(commonRandom);
    const float scale = F32(static_cast<double>(light) * GlowSize);
    // 0x60318a and 0x6031be: bones 48 and 57, with the same stack.
    for (int sprite = 0; sprite < 2; ++sprite)
    {
        const auto point = StackPoint(posed, "0x60318a");
        if (!point.HasValue())
            return Core::Unexpected(point.Error());
        if (auto created = CreateSprite(pass, GlowTexture, point.Value(), scale, EmberLight(light), 0.0f, "0x6031a5");
            !created.HasValue())
            return created;
    }
    return {};
}

namespace
{
// 0x603251..0x6032f2: L from the stack, the turn before 0x4ec110 and the two sprites with r and −r.
Core::Expected<void, std::string> DeviasBeams(int commonRandom, const Kernel::GameObjectPass& pass)
{
    const float light = FrameLight(commonRandom);
    const float turn = ClockTurn(pass.worldClock);
    const auto point = Kernel::ObjectBonePoint(pass, 0, DeviasBeamOffset);
    if (!point.HasValue())
        return Core::Unexpected(point.Error());
    for (const float rotation : {turn, -turn})
    {
        if (auto created =
                CreateSprite(pass, LightningTexture, point.Value(), BeamSprite, glm::vec3(light), rotation, "0x6032c7");
            !created.HasValue())
            return created;
    }
    return {};
}

// 0x4eb860 with 0x5ffdf0's frame (+0x114): ftol's short, at 0 if negative or not a key of the model's action (+0xa0,
// which 0x5ffdf0 copied from the object and 0x4eb860 leaves at 0 if the model lacks it).
std::int16_t PosedKey(const Models::Skeleton& skeleton, const Models::AnimationState& animation)
{
    const std::size_t modelAction = animation.action < skeleton.actions.size() ? animation.action : 0;
    const auto key = static_cast<std::int16_t>(Math::FtolLow(static_cast<double>(animation.frame)));
    if (key < 0 || skeleton.actions[modelAction].keyCount <= key)
        return 0;
    return key;
}

// 0x6031f7..0x603242.
Core::Expected<void, std::string> SwitchDeviasAction(Kernel::WorldObject& object, const Kernel::GameObjectPass& pass,
                                                     const Models::Skeleton* skeleton, bool posed)
{
    if (skeleton == nullptr || skeleton->actions.empty())
    {
        return Core::Unexpected(std::string("0x60320a: el modelo del 0x67 no tiene acciones, y 0x4eb860 no escribió "
                                            "su +0xa8"));
    }
    if (!posed)
    {
        return Core::Unexpected(std::string("0x60320a: el 0x67 no se posó (alpha por debajo de 0,01), y el +0xa8 "
                                            "de su modelo es el de otro dibujo"));
    }
    const std::uint8_t action = object.animation.action;
    if (action >= skeleton->actions.size())
    {
        return Core::Unexpected(std::format("0x603205: la acción {} del 0x67 está fuera de las {} del modelo, y lee "
                                            "después de la tabla",
                                            static_cast<int>(action), skeleton->actions.size()));
    }
    if (static_cast<int>(PosedKey(*skeleton, object.animation)) != skeleton->actions[action].keyCount - 1)
        return {};
    if (pass.random == nullptr)
        return Core::Unexpected(std::string("0x60321a: el 0x67 saca rand(), y el pase no lo tiene"));
    const std::uint8_t next = pass.random->Next() % SwitchOdds == 0 ? SwitchedAction : RestingAction;
    Models::SetAction(object.animation, *skeleton, next);
    return {};
}
} // namespace

Core::Expected<void, std::string> StepDeviasObjectFrame(Kernel::WorldObject& object, int commonRandom,
                                                        const Kernel::GameObjectPass& pass,
                                                        const Models::Skeleton* skeleton, bool posed)
{
    if (object.type == DeviasBeamObject)
        return DeviasBeams(commonRandom, pass);
    if (object.type == DeviasSwitchingObject)
        return SwitchDeviasAction(object, pass, skeleton, posed);
    return {};
}

Core::Expected<void, std::string> StepLostTowerObjectFrame(const Kernel::WorldObject& object, int commonRandom,
                                                           const Kernel::GameObjectPass& pass, bool posed)
{
    const float light = FrameLight(commonRandom);
    const auto value = static_cast<double>(light);
    if (object.type == 0x13)
    {
        if (auto drawn = BoneSprites(pass, MagicGroundTexture, glm::vec3(light, F32(value * MagicGreen), 0.0f));
            !drawn.HasValue())
            return drawn;
    }
    else if (object.type == 0x14)
    {
        if (auto drawn = BoneSprites(pass, LightningTexture,
                                     glm::vec3(F32(value * LightningRed), F32(value * LightningGreen), light));
            !drawn.HasValue())
            return drawn;
    }
    else if (object.type == 0x28)
    {
        // 0x6037bb..0x603864: over the object, z 260 higher stored as float.
        const float turn = ClockTurn(pass.worldClock);
        const glm::vec3 point{object.transform.position.x, object.transform.position.y,
                              F32(static_cast<double>(object.transform.position.z) + Lift)};
        for (const float rotation : {turn, -turn})
        {
            if (auto created =
                    CreateSprite(pass, LightningTexture, point, BeamSprite, glm::vec3(light), rotation, "0x60383e");
                !created.HasValue())
                return created;
        }
    }
    return StepArenaObjectFrame(object, commonRandom, pass, posed);
}

Core::Expected<void, std::string> StepArenaObjectFrame(const Kernel::WorldObject& object, int commonRandom,
                                                       const Kernel::GameObjectPass& pass, bool posed)
{
    constexpr std::int16_t GlowingObject = 9;
    if (object.type != GlowingObject)
        return {};
    const float light = FrameLight(commonRandom);
    // 0x603a0b: bone 1 (0x68b184c), with the same unwritten stack.
    const auto point = StackPoint(posed, "0x603a0b");
    if (!point.HasValue())
        return Core::Unexpected(point.Error());
    return CreateSprite(pass, GlowTexture, point.Value(), F32(static_cast<double>(light) * GlowSize), EmberLight(light),
                        0.0f, "0x603a2f");
}
} // namespace Client::WorldObjects

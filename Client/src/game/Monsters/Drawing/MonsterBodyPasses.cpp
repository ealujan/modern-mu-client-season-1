#include "Monsters/Drawing/MonsterBodyPasses.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Render/TextureSlot.h"
#include "Kernel/ActorState.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Audio/SoundId.h"

#include <cstdint>
#include <format>
#include <optional>
#include <string>

namespace Client::Monsters::Drawing
{
namespace
{
using Result = Core::Expected<void, std::string>;

// The texture of 0x4ef0c0 and 0x4ecc30: −1 keeps each mesh's own; any other negative one has no slot.
Core::Expected<std::optional<Render::TextureSlot>, std::string> TextureOf(std::int32_t texture)
{
    if (texture == -1)
        return std::optional<Render::TextureSlot>{};
    if (texture < 0 || texture > 0xffff)
        return Core::Unexpected(std::format("0x4ecc30: la textura {} no es un slot", texture));
    return std::optional<Render::TextureSlot>{Render::TextureSlot{static_cast<std::uint16_t>(texture)}};
}

Actors::Drawing::DrawnObject PassObject(const MonsterBodyModel& model, const BodyPassArgs& args)
{
    Actors::Drawing::DrawnObject object = model.object;
    object.alpha = args.alpha;
    object.state.blendMesh = static_cast<std::int16_t>(args.blendMesh);
    object.state.light = args.light;
    object.state.uv = args.uv;
    object.state.hiddenMesh = static_cast<std::int16_t>(args.hiddenMesh);
    return object;
}
} // namespace

BodyPassArgs ActorPassArgs(const Kernel::ActorState& actor)
{
    return {.alpha = actor.alpha,
            .blendMesh = actor.dword64,
            .light = actor.blendMeshLight,
            .uv = {actor.textureU, actor.textureV},
            .hiddenMesh = actor.dword58,
            .texture = -1};
}

Result DrawBodyPass(MonsterBodyModel& model, std::uint32_t flags, const BodyPassArgs& args)
{
    const auto texture = TextureOf(args.texture);
    if (!texture.HasValue())
        return Core::Unexpected(texture.Error());
    const Actors::Drawing::DrawnObject object = PassObject(model, args);
    if (flags == 2 && !texture.Value())
    {
        Actors::Drawing::DrawObjectFromMeshes(model.batch, model.models, object, model.frameClock, model.meshes);
        return {};
    }
    return Actors::Drawing::DrawItemMeshPass(model.batch, model.models, object, model.frameClock, model.meshes, -1,
                                             flags, texture.Value(), &model.object.color, model.worldClock);
}

Result DrawMeshPass(MonsterBodyModel& model, std::int16_t mesh, std::uint32_t flags, const BodyPassArgs& args)
{
    const auto texture = TextureOf(args.texture);
    if (!texture.HasValue())
        return Core::Unexpected(texture.Error());
    if (mesh < 0)
        return Core::Unexpected(std::format("0x4ecc30: la malla {} es negativa", mesh));
    BodyPassArgs meshArgs = args;
    meshArgs.hiddenMesh = -1;
    const Actors::Drawing::DrawnObject object = PassObject(model, meshArgs);
    return Actors::Drawing::DrawItemMeshPass(model.batch, model.models, object, model.frameClock, model.meshes, mesh,
                                             flags, texture.Value(), &model.object.color, model.worldClock);
}

void RequestBodySound(MonsterBodyFrame& frame, Audio::SoundId sound)
{
    // 0x41ed10 (CL10): the sound is recorded.
    if (frame.soundRequest)
    {
        frame.soundRequest(sound);
        return;
    }
    if (frame.lastSoundId != nullptr)
        *frame.lastSoundId = sound;
}

std::int32_t ReadLogicSteps(MonsterBodyFrame& frame)
{
    const std::int32_t steps = frame.cloth.logicSteps;
    if (frame.cloth.openCounterAccesses == 0)
    {
        for (int index = 0; index < 4; ++index)
            static_cast<void>(frame.random.Next());
    }
    return steps;
}
} // namespace Client::Monsters::Drawing

#include "Monsters/Drawing/MonsterBodyPasses.h"

#include "Core/Expected.h"
#include "Models/Cloth.h"
#include "Render/TextureSlot.h"
#include "Kernel/ActorState.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/SkinnedMeshDraws.h"
#include "Audio/SoundId.h"
#include "Models/Skinning.h"

#include <cstdint>
#include <format>
#include <optional>
#include <span>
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

// The meshes a pass draws: as they are with the skin, which draws those it left unskinned; on the CPU without it.
std::span<const Models::SkinnedMesh> PassMeshesOf(const MonsterBodyModel& model)
{
    return model.skin != nullptr ? model.meshes : MeshesOnTheCpu(model);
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

std::span<const Models::SkinnedMesh> MeshesOnTheCpu(const MonsterBodyModel& model)
{
    if (model.leftUnskinnedBy != nullptr)
        model.leftUnskinnedBy->SkinOnTheCpu();
    return model.meshes;
}

Result DrawBodyPass(MonsterBodyModel& model, std::uint32_t flags, const BodyPassArgs& args)
{
    const auto texture = TextureOf(args.texture);
    if (!texture.HasValue())
        return Core::Unexpected(texture.Error());
    const Actors::Drawing::DrawnObject object = PassObject(model, args);
    const std::span<const Models::SkinnedMesh> meshes = PassMeshesOf(model);
    if (flags == 2 && !texture.Value())
    {
        Actors::Drawing::DrawObjectFromMeshes(model.batch, model.models, object, model.frameClock, meshes, std::nullopt,
                                              model.skin);
        return {};
    }
    return Actors::Drawing::DrawMeshPass(model.batch, model.models, object, model.frameClock, meshes, -1, flags,
                                         texture.Value(), &model.object.color, model.worldClock, model.skin);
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
    return Actors::Drawing::DrawMeshPass(model.batch, model.models, object, model.frameClock, PassMeshesOf(model), mesh,
                                         flags, texture.Value(), &model.object.color, model.worldClock, model.skin);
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
    Models::CloseTheStepCounter(frame.cloth, frame.random);
    return steps;
}
} // namespace Client::Monsters::Drawing

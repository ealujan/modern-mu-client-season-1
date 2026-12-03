#include "Effects/WizardEffectDrawing.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Render/ModelBatch.h"
#include "Models/IModelLibrary.h"
#include "Models/Skinning.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Effects/ModelEffects.h"
#include "Effects/WizardModelEffects.h"

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Client::Effects
{
namespace
{
constexpr std::uint32_t DarkBodyFlags = 0x82;      // 0x6004d0
constexpr float VisibleAlpha = 0.01f;              // 0x6b88d4, 0x5ffdf0's
constexpr Render::TextureSlot MagicTexture{0x6e9}; // Effect\Magic_b.jpg (0x61d632)

// 0x601dbb..0x601dc7: (0x3dcccccd, 0x3dcccccd, 0x41200000).
const glm::vec3 DeepBlue{std::bit_cast<float>(0x3dcccccdu), std::bit_cast<float>(0x3dcccccdu), 10.0f};
// 0x601e09..0x601e14: (0x3f000000, 0x3f000000, edi = 0x3f800000 from 0x60043c).
constexpr glm::vec3 PaleBlue{0.5f, 0.5f, 1.0f};
// 0x60213e..0x60216b: the 0x109 (Protect2) with +0x4 at 1 (0x601095's edx), RenderBody(0x1040) without mesh 1.
constexpr std::int16_t ShieldEffect = 0x109;
constexpr std::int32_t ShieldPassSubtype = 1;
constexpr std::uint32_t ShieldPassFlags = 0x1040; // 0x602164
constexpr std::int16_t ShieldHiddenMesh = 1;      // 0x602154

// The meshes posed by the caller or, without them, those it poses here as 0x5ffdf0 with the second argument at 0
// (0x52da99 → 0x602e90(effect, 0, …)): WorldScratchOf, the normal rotated by R · s. Empty below 0.01 alpha or without
// the model, its skeleton or the pose.
std::span<const Models::SkinnedMesh> PosedOrScratch(const Models::IModelLibrary& models,
                                                    const Actors::Drawing::DrawnObject& object,
                                                    std::vector<Models::SkinnedMesh>& scratch)
{
    if (!object.retainedMeshes.empty())
        return object.retainedMeshes;
    if (object.alpha < VisibleAlpha)
        return {};
    scratch = Actors::Drawing::WorldScratchOf(models, object);
    return scratch;
}

Core::Expected<bool, std::string> DrawTheDarkBody(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                  const Actors::Drawing::DrawnObject& object, Core::Duration frameClock)
{
    std::vector<Models::SkinnedMesh> posed;
    const std::span<const Models::SkinnedMesh> meshes = PosedOrScratch(models, object, posed);
    if (meshes.empty())
        return true;
    if (auto drawn = Actors::Drawing::DrawItemMeshPass(batch, models, object, frameClock, meshes, -1, DarkBodyFlags);
        !drawn.HasValue())
        return Core::Unexpected("0x6004d7: " + drawn.Error());
    return true;
}

// 0x60213e..0x60216b: RenderBody(0x1040, +0x174, +0x64, +0x68, +0x6c, +0x70, 1, −1), the chrome 0x1000 (Chrome4, the
// pass's texture) with 0x40, additive, without mesh 1 and with the rest of the effect; then, the common pass
// (0x602170).
Core::Expected<void, std::string> DrawTheShieldChrome(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                      const Actors::Drawing::DrawnObject& object,
                                                      Core::Duration frameClock)
{
    std::vector<Models::SkinnedMesh> posed;
    const std::span<const Models::SkinnedMesh> meshes = PosedOrScratch(models, object, posed);
    if (meshes.empty())
        return {};
    Actors::Drawing::DrawnObject chromed = object;
    chromed.state.hiddenMesh = ShieldHiddenMesh;
    if (auto drawn = Actors::Drawing::DrawItemMeshPass(batch, models, chromed, frameClock, meshes, -1, ShieldPassFlags);
        !drawn.HasValue())
        return Core::Unexpected("0x60216b: " + drawn.Error());
    return {};
}
} // namespace

Core::Expected<bool, std::string> DrawTheWizardEffectBody(Render::ModelBatch& batch,
                                                          const Models::IModelLibrary& models,
                                                          const Effects::ModelEffect& effect,
                                                          Actors::Drawing::DrawnObject& object,
                                                          Core::Duration frameClock)
{
    if (effect.renderFlags == Effects::CrackRenderFlags)
        return DrawTheDarkBody(batch, models, object, frameClock);
    if (effect.type == Effects::OuterCircleEffect && (effect.subtype == 3 || effect.subtype == 4))
    {
        object.color = DeepBlue;
        return false;
    }
    if (effect.type == Effects::InnerCircleEffect && (effect.subtype == 2 || effect.subtype == 3))
    {
        object.color = PaleBlue;
        Actors::Drawing::DrawObjectWithTexture(batch, models, object, frameClock, MagicTexture);
        return true;
    }
    if (effect.type == ShieldEffect && effect.subtype == ShieldPassSubtype)
    {
        if (auto drawn = DrawTheShieldChrome(batch, models, object, frameClock); !drawn.HasValue())
            return Core::Unexpected(drawn.Error());
        return false;
    }
    return false;
}
} // namespace Client::Effects

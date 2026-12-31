#pragma once

#include "Core/IClock.h"
#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/CharacterAppearance.h"
#include "Maps/MapId.h"
#include "Render/ModelBatch.h"
#include "Models/Cloth.h"
#include "Math/HalfLifeMath.h"
#include "Models/IModelLibrary.h"
#include "Models/ItemGlow.h"
#include "Models/ObjectState.h"
#include "Math/OriginalRotation.h"
#include "Models/Pose.h"
#include "Models/Skinning.h"
#include "Models/Shine.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/CharacterCloth.h"
#include "Assets/TextureSlots.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace Client::Kernel
{
struct JointRequest;
struct ObjectModelStepState;
class StepTime;
} // namespace Client::Kernel

namespace Client::Particles
{
class FrameSprites;
} // namespace Client::Particles

namespace Client::Models
{
struct SkinningBuffers;
} // namespace Client::Models

// A character's drawing in the ModelBatch, like 0x50ba30: the posed Player.bmd body, its shadow and its cloth, and the
// draws of a world object and of an item that the parts, what hangs and the effects share (0x60cf70, 0x60b3d0 and
// 0x4ecc30). Contract: Client/docs/research/06-render-escenas-y-ui.md, "El modelo en el binario" and "La selección de
// personaje".
namespace Client::Actors::Drawing
{
class MeshSkin;

struct DrawnCharacter
{
    Kernel::CharacterAppearance appearance;
    Models::AnimationState body;
    Models::ObjectTransform object;
    glm::vec2 headAngles{};
    // The pet and the wings advance by time (Models/Animation.h).
    Models::AnimationState pet;
    Models::AnimationState wings;
    // The character's light, channel by channel: the base of 0x50ba30 plus +0xf4 (0.4, and 1.4 for the one chosen in
    // the selection; in the login, the terrain's at its place plus 0.3).
    glm::vec3 light{0.4f, 0.4f, 0.4f};
    // +0x174 and the shadow guards of 0x50bc05..0x50bcbd (CastsShadow, GameCharacters.h). `object.position` already has
    // the z of the shadow's floor (0x50bc77..0x50bcbd, ShadowGroundOf in GameCharacters.h).
    float alpha = 1.0f;
    bool castsShadow = true;
    bool safeZone = false;
    // +0x1bc, which the BA 0x28 writes: at ShadowlessState, 0x60b3d0 skips the shadow (0x60b46f).
    std::uint8_t byte1bc = 0;
    // +0x78: the cloth is neither simulated nor drawn with 0x4000; with 0x1000 the dt is 0.
    std::uint32_t objectFlags = 0;
    // The one under the mouse (DAT_006c8e30 in 0x510d00): its parts carry the outline.
    bool outlined = false;
    // +0x88 of the object: with 4 (an NPC), the outline of 0x60cf70 goes with other colors; with 1 (a player), in Chaos
    // Castle it wears the Angel (DrawChaosCastleBody).
    std::uint8_t kind = 0;
    // The cloth of class 3 or 4 (0x50d58b..0x50db57): this character's, which lives between frames, the global state it
    // reads (the wind, the counter and the rand()) and the scene's map. Without both, it goes without a cloth.
    CharacterCloth* cloth = nullptr;
    Models::ClothWorld* clothWorld = nullptr;
    // +0x376: the monster number (0xffff for a player). With 0x37, that monster's cloth (0x50c951,
    // WearsTheMonsterCloth).
    std::optional<std::uint16_t> monster;
    std::uint8_t map = 0;
    // bVar23 and the color of 0x50ba30 (0x50c929..0x50cc29) when the drawing knows them (the game, with the duel);
    // without them, WearsACloth with the class and the map, in white.
    std::optional<bool> wearsCloth{};
    glm::vec3 clothColor = PlainClothColor;
    // The frame's sprite table (0x5491e0, World/Sprites.h): the cloth's 30 flares, when drawing it. Without it, they
    // are not requested.
    Particles::FrameSprites* sprites = nullptr;
    // The time base whose share of the five steps each cloth frame takes (ADR 0030); without it, the original's.
    const Kernel::StepTime* time = nullptr;
    // Publishes matrices already computed: the body with the head (also Chaos Castle's) and what hangs, with its real
    // root. The body goes to the character's own buffer (+0x120, 0x511bf7), not to the global one: whoever receives it
    // decides where to keep it.
    std::function<void(std::uint16_t, std::span<const Math::BoneTransform>, const Models::ObjectTransform&, bool)>
        onPose{};
    std::function<std::span<const Math::BoneTransform>(std::uint16_t)> poseBones{};
    // Publishes the box after drawing the parts and outlines, before the character's body.
    std::function<void(const glm::vec3&)> onPartBox{};
    // What the draw poses and skins into, kept by whoever draws the character from frame to frame. Without them, each
    // draw uses buffers of its own.
    Models::SkinningBuffers* drawBuffers = nullptr;
};

// The two pieces of 0x50ba30 a character's draw keeps here: the shadow, before the parts (DrawPlayerParts,
// ItemDrawing.h), and the cloth after them.
enum class CharacterDrawPass : std::uint8_t
{
    Shadow,
    Cloth,
};

// The texture slots of the glow passes (06): 0x5fc for 0x8, 0x5c0 for 0x4 and 0x620 for 0x200, 0x800 and 0x1000.
inline constexpr Render::TextureSlot ShinyTextureSlot{0x5fc};
inline constexpr Render::TextureSlot ChromeTextureSlot = Assets::TextureSlots::Chrome01;
inline constexpr Render::TextureSlot MetalTextureSlot{0x620};

// A class's skin, `model + 0x98` (0x50d41c..0x50d431): 2 · (class & 7) + (class >> 3).
[[nodiscard]] constexpr std::uint8_t SkinIndexOf(std::uint8_t characterClass)
{
    return static_cast<std::uint8_t>(2 * (characterClass & 7) + (characterClass >> 3));
}

// The slot a mesh uses: the skin's (0x12e) goes to 0x12e + the skin, the hair's (0x137) to 0x12f + the skin, and the
// hidden one (0x12d) is not drawn (06 § El modelo en el binario).
[[nodiscard]] GAME_API std::optional<Render::TextureSlot> MeshSlotOf(Render::TextureSlot assigned,
                                                                     std::uint8_t characterClass);

// 0x50ba30's shadow or cloth: the body posed with the head (published with `onPose`), and with Shadow the 0x20b
// flattened on the floor (0x4eff40), or with Cloth the cloth of class 3 or 4 (0x50d58b..0x50db57). The parts go with
// DrawPlayerParts and what hangs with the game's 0x509340 (GameHanging.h), between and after them.
GAME_API void DrawCharacter(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                            const DrawnCharacter& character, Core::Duration frameClock, CharacterDrawPass pass);

// The shadow guards of 0x50ba30 (0x50bc05..0x50bc71: castsShadow and, outside the safe zone, without the ridden pets):
// with them, in Blood Castle the one that dies pushed goes down to the terrain (0x50bc77..0x50bcbd) and 0x50bcec calls
// 0x60cf70 with 0x20b, which copies the character's scale and position to it even if it does not draw it
// (WorldState::PlaceShadowModel).
[[nodiscard]] bool DrawsTheShadow(const DrawnCharacter& character);

// The +0x1bc with which 0x60b3d0 (0x60b46f..0x60b478) does not draw a character's shadow.
inline constexpr std::uint8_t ShadowlessState = 3;

// The body bones of `character` as DrawCharacter poses them (0x4eb860 with the head): the character's own buffer,
// +0x120. Without the 0x20a skeleton or if the pose fails, empty.
[[nodiscard]] GAME_API std::vector<Math::BoneTransform> PoseCharacterBody(const Models::IModelLibrary& models,
                                                                          const DrawnCharacter& character);

// A world object (0x606660): the model, its animation (+0x111 to +0x118), where it goes, what it passes to RenderBody
// and the model's color (+0x48..+0x50, the one 0x5ffce0 sets before posing).
struct DrawnObject
{
    std::uint16_t model = 0;
    Models::AnimationState animation;
    Models::ObjectTransform transform;
    Models::ObjectState state;
    glm::vec3 color{1.0f, 1.0f, 1.0f};
    // +0x174, the alpha passed to RenderBody.
    float alpha = 1.0f;
    // +0xe8: the per-vertex light, which 0x5ffce0 copies to +0x44 of the model.
    bool vertexLight = false;
    // +0x78 of the object, the state 0x60c5d1..0x60c740 draws instead of the level's color. The worn parts' and the
    // skeleton body's is the character's; 0x607b60 zeroes the UI's, the floor's, the effects' and what hangs'.
    std::uint32_t stateFlags = 0;
    // +0x98 of the model (0x50d431): the skin mesh goes on 0x12e + skin and the hair mesh on 0x12f + skin.
    std::uint8_t skin = 0;
    // +0x99 of the model, 0x60cf70's tenth argument: the skin and hair meshes are not drawn (0x4ecc30). The UI item
    // (0x5e0720), the floor item (0x608a00) and the effect items (0x52d260, 0x52d400) pass 1; the worn parts, 0.
    bool hidesSkin = false;
    // model+0x88: the shared selection the objects' step publishes, without light and with scrolled UVs.
    std::optional<std::int16_t> unlitMesh{};
    // Scratch published by the caller's pose; the specialized renderers do not pose again either.
    std::span<const Models::SkinnedMesh> retainedMeshes{};
};

// 0x602e90 with an object without per-type cases: 0x5ffdf0 does not draw it with the alpha below 0.01, and otherwise
// poses it with its scale, its angles and its position, without a head; 0x6002e0 calls RenderBody(2): the base pass of
// each mesh, without glow and without outline, with its texture's script and the object's blendMesh, light, U, V and
// hidden mesh. With the alpha below 0.99 each mesh goes with the normal blend and that alpha (0x4ecc30); with the
// per-vertex light, each corner goes with the color by the light of its normal (Models::NormalLight), except the
// blendMesh's. A model the library does not have is not drawn.
GAME_API void DrawObject(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                         Core::Duration frameClock);

// RenderBody(2, …, `texture`) (0x4ef0c0) with a world object: DrawObject's base pass with `texture` forced on each
// mesh, which has three components (like Chrome01): opaque, or with the normal blend and the alpha below 0.99, or
// additive and by the light in the blendMesh branch.
void DrawObjectWithTexture(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                           Core::Duration frameClock, Render::TextureSlot texture);

// RenderBody on the scratch 0x4ebc80 already transformed: keeps the dummies and the held vertices when another family
// does not pose again. shine picks an extra pass of 0x60b130. With `skin`, the base pass of the meshes it skins goes
// as skinned draws; a shine pass never does, and first skins on the CPU the meshes the skin left (SkinOnTheCpu).
void DrawObjectFromMeshes(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                          Core::Duration frameClock, std::span<const Models::SkinnedMesh> meshes,
                          std::optional<Models::ShinePass> shine = std::nullopt, const MeshSkin* skin = nullptr);

// 0x4ebc80 on `bones`, the bones 0x5ffdf0 posed in the own buffer (+0x120): one per mesh of `object`'s model, in its
// order, with its scale and its position; also those without texture, which 0x4eff40 does not look at. A mesh with
// indices out of range is left empty. Without the model, none. `boneScale` is the 0x6c881c that 0x5ffdf0 leaves by its
// mode: 1, or 1.2 with 2 and 1.4 with 3 (0x5fff82..0x5fffaf, Models::SkinMeshAroundBones).
[[nodiscard]] GAME_API std::vector<Models::SkinnedMesh> SkinObjectMeshes(const Models::IModelLibrary& models,
                                                                         const DrawnObject& object,
                                                                         std::span<const Math::BoneTransform> bones,
                                                                         float boneScale = 1.0f);

// SkinObjectMeshes into `buffers`, which keep their capacity from one model to the next: the meshes are valid until the
// next use of `buffers`.
[[nodiscard]] GAME_API std::span<Models::SkinnedMesh>
SkinObjectMeshesInto(Models::SkinnedMeshes& buffers, const Models::IModelLibrary& models, const DrawnObject& object,
                     std::span<const Math::BoneTransform> bones, float boneScale = 1.0f);

// The first meshes of `buffers`, emptied: one per mesh of `model`, none without it.
[[nodiscard]] std::span<Models::SkinnedMesh> ModelMeshesIn(Models::SkinnedMeshes& buffers,
                                                           const Models::IModelLibrary& models, std::uint16_t model);

// SkinObjectMeshes into `meshes`, empty, one per mesh of `object`'s model, but the meshes `skin` (made on `meshes`)
// takes: it leaves those unskinned on the CPU until a reader asks (MeshSkin::SkinOnTheCpu).
void SkinObjectMeshesInto(std::span<Models::SkinnedMesh> meshes, const Models::IModelLibrary& models,
                          const DrawnObject& object, std::span<const Math::BoneTransform> bones, float boneScale,
                          MeshSkin* skin);

// The scratch of 0x5ffdf0 with the second argument at 0 (0x602e90 of a world object at 0x604a47, of an effect at
// 0x52da99, of a helper at 0x44532e or of the raven at 0x41834e) when nobody published it: 0x4eb860 with the flag at 1
// (PoseWorldSkeleton, the dummies with the identity) and 0x4ebc80 with Translate at 0 (SkinMeshInWorld, 0x6001a1), all
// the model's meshes, the normals with the scale inside (R · s). It does not look at the alpha. One that cannot be
// posed is left empty. Without the model, the skeleton or the pose, none.
[[nodiscard]] std::vector<Models::SkinnedMesh> WorldScratchOf(const Models::IModelLibrary& models,
                                                              const DrawnObject& object);

// The meshes 0x5ffdf0 left: the scratch the pose published or, without it, all the model's meshes posed as DrawObject
// poses them (WorldScratchOf, kept in `skinned`), also those without texture (a bare 0x4ecc30 and 0x4eff40 do not look
// at the script). Without the model, the skeleton or the pose, none.
[[nodiscard]] std::span<const Models::SkinnedMesh> PosedMeshesOf(const Models::IModelLibrary& models,
                                                                 const DrawnObject& object,
                                                                 std::vector<Models::SkinnedMesh>& skinned);

// A pass of 0x60cd60: the scale 0x4ebc80 reads from 0x6c881c and the model's color (+0x48..+0x50).
struct ObjectOutlinePass
{
    float boneScale = 1.0f;
    Render::Color color;
};

// 0x60cd60(model, object, 0x40, …, scale) once per pass of `passes`, with `object` posed in `bones` (the outline of
// 0x5ffdf0 on a monster or an NPC): each mesh taken to the world around its bones at the pass's scale and
// RenderBody(0x40) without light, without texture, additive and without writing depth, except the blendMesh's, with its
// texture and by its light (like the outline of DrawCharacter's parts); without the hidden mesh. The caller checks
// +0x78 & 0x4000 (0x60cd74) and the 0xc5 case (0x60cdd9) first.
void DrawObjectOutline(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                       Core::Duration frameClock, std::span<const Math::BoneTransform> bones,
                       std::span<const ObjectOutlinePass> passes);

// The outline of 0xc5 (0x60cdd9..0x60ce55): like DrawObjectOutline, but only mesh 0 with 0x4ecc30 (0x60ce4e), without
// its texture's script (hidden, or its own blendMesh, which 0x4ef0c0 looks at) and without the hidden mesh: the +0x58
// goes as the texture, which the outline does not use except in the blendMesh branch. The caller stops with +0x58 other
// than −1.
void DrawObjectOutlineOfTheFirstMesh(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                     const DrawnObject& object, Core::Duration frameClock,
                                     std::span<const Math::BoneTransform> bones,
                                     std::span<const ObjectOutlinePass> passes);

// The shadow of 0x60b3d0 with +0x98 at 1 (0x60b41a..0x60ccee), on `meshes` (SkinObjectMeshes): no shadow on maps 10, 24
// to 29 and 36; on 7, 0x620a00(1) and glColor4f(0, 0, 0, 0.2), and on the others 0x620980 and glColor3f(0, 0, 0).
// 0x4eff40(+0x64, +0x58, −1, −1): without the hidden mesh, those without triangles and those with the blendMesh's
// texture (+2 of the mesh), each vertex flattened from the object's position (model+0x6c..+0x74, which 0x60cf70 copied)
// with the map's spread. The caller checks +0x1bc, +0x78 & 0x4000 and +0x92 (0x60b46f..0x60b49f). `skin` draws the
// meshes it takes as skinned draws.
GAME_API void DrawObjectShadow(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                               const DrawnObject& object, std::span<const Models::SkinnedMesh> meshes, Maps::MapId map,
                               const MeshSkin* skin = nullptr);

struct ItemSpecialDrawContext;
// Globals of 0x60b3d0 lent by the frame's owner.
struct ItemDrawContext
{
    const ItemSpecialDrawContext* special = nullptr;
    float glowPulse = 0;
    std::map<std::uint16_t, std::int32_t>* selections = nullptr;
    Kernel::ObjectModelStepState* modelState = nullptr;
    Maps::MapId map{};
    void* ownerContext = nullptr;
    std::function<std::span<const Math::BoneTransform>()> poseBones{};
    std::function<Core::Expected<void, std::string>(const Kernel::JointRequest&)> createJoint{};
    std::function<Core::Expected<void, std::string>(std::uint16_t, std::int32_t, const DrawnObject&)> createEffect{};
    // Gets only the native alpha stores, separate from the temporary drawing alpha.
    float* storedAlpha = nullptr;
    // 0x6c9dcc, the options' glow detail.
    std::uint8_t glowDetail = Models::DefaultGlowDetail;
    // 0x60c6a5..0x60c6d0, an object with 0x1000 in a drawn frame: 0x518ac0(0x628, object, 5) and 0x518cf0(0x628,
    // +0x10, +0x1c, light, 5, object, −1, 0, 0, 0, 0) turn off the skull stack of the object and create it again with
    // the light 0x60b3d0 received. Bound by whoever knows the object; without it, such an object stops.
    std::function<Core::Expected<void, std::string>(const glm::vec3& light)> stackTheSkull{};
    // The world's time base, for what an original frame emits once (ADR 0030); without it, the original's.
    const Kernel::StepTime* time = nullptr;
};

// The object's meshes skinned as its draw poses them, for a pass that lends them to DrawMeshPass; none with the
// alpha below 0.01.
void SkinTheDrawnObject(const Models::IModelLibrary& models, const DrawnObject& object, Core::Duration clock,
                        std::vector<Models::SkinnedMesh>& skinned);

// 0x4ecc30/0x4ef0c0: mesh < 0 walks RenderBody; mesh >= 0 asks for that mesh directly. The special passes lend the same
// meshes and compute no other pose. storedColor gets only the RGB FSTPs, also before a later error. Bit 0x20 projects
// to the floor with spread 2000 (0x4ed6f6, Kalima); it does not stand for the siege's spread 2500. 0x400 without 0x20
// is the wave of 0x4ed775: each corner shifted by its turned normal by sin((931 · vertex + ftol(T)) · 0.007f) · 28,
// with T the world clock (`worldClock`, 0x5767b88); without it, it stops. With `skin`, the meshes it skins go as
// skinned draws, except in a flattened, waved or shine pass, which first skins on the CPU the meshes the skin left.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawMeshPass(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
             Core::Duration frameClock, std::span<const Models::SkinnedMesh> meshes, std::int16_t mesh,
             std::uint32_t flags, std::optional<Render::TextureSlot> texture = std::nullopt,
             glm::vec3* storedColor = nullptr, std::optional<float> worldClock = std::nullopt,
             const MeshSkin* skin = nullptr);

// What the item draw (0x60b3d0) asks of the meshes it got, below 0x4ecc30. Spear10's RenderBody(2) before its passes:
// Effect\Chrome01 (0x5c0) forced, the color (0.5, 0.5, 1.5) and mesh 0's UVs scrolled by the object's.
void DrawChromeFirstBody(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                         Core::Duration frameClock, std::span<const Models::SkinnedMesh> meshes);

// What 0x60b3d0 does before each of its option passes (the ancient's rand()); an error stops them.
using GlowPassStep = std::function<Core::Expected<void, std::string>(const Models::GlowPass&)>;

// 0x60b3d0's option passes, in order, each a RenderBody over the meshes with its glow texture or the excellent's
// pulsing color, after `beforePass`. Each Chrome3 mesh multiplies the set's alpha `setAlpha` once more (SetAlphaAt).
[[nodiscard]] Core::Expected<void, std::string>
DrawItemGlowPasses(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                   Core::Duration frameClock, std::span<const Models::SkinnedMesh> meshes,
                   std::span<const Models::GlowPass> passes, float setAlpha, const GlowPassStep& beforePass);

// 0x60c5e4..0x60c625: DrawChromeShell's shell in one 0x4ef0c0 on the meshes 0x60b3d0 got, without a hidden mesh; each
// mesh it draws multiplies `color` by 0.5 in place.
[[nodiscard]] Core::Expected<void, std::string>
DrawChromeShellBody(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                    Core::Duration frameClock, std::span<const Models::SkinnedMesh> meshes, glm::vec3& color);

// The point `offset` of bone `bone` of `object` posed as DrawObject poses it, in the world (times the scale and plus
// the object's position, like the vertices). It is what 0x4ec110 reads, without translating, from the pose's global
// buffer (0x68b181c): 0x4eb860 leaves it in the world with its eighth argument at 1. Without the model, with fewer
// bones or with that bone a dummy (0x4eb973 does not write it), nullopt.
[[nodiscard]] GAME_API std::optional<glm::vec3> PosedBonePoint(const Models::IModelLibrary& models,
                                                               const DrawnObject& object, std::size_t bone,
                                                               const glm::vec3& offset);

// A model a drawing posed in the pose's global buffer (without its own buffer, +0x11c at 0), with the library it comes
// from.
struct PosedInTheBuffer
{
    const Models::IModelLibrary* models = nullptr;
    DrawnObject object;
};

// The point `offset` of bone `bone` as the drawings that posed `posed`, in that order, left it in the global buffer:
// that of the last one that has that bone without it being a dummy (the others do not write it). If none, nullopt.
[[nodiscard]] GAME_API std::optional<glm::vec3> LastPosedBonePoint(std::span<const PosedInTheBuffer> posed,
                                                                   std::size_t bone, const glm::vec3& offset);

// 0x602e90 with the case of map 55's whirlwind 90 in 0x6002e0: 0x620b10 and 0x4ecc30(0, 0x80, 1, blendMesh, 1, U, V,
// −1), mesh 0 alone, in white and without per-vertex light, with ModelBlend::Subtractive and the object's U and V.
// Without the blendMesh (before its first step), 0x4ecc30 binds no texture and does not change the blend (Q-C135): it
// does not draw it. A model the library does not have is not drawn.
void DrawSubtractiveMesh(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                         Core::Duration frameClock);

// 0x602e90 with the case of Lorencia's 0x69 in 0x6002e0 (0x600a4a..0x600ae6): between 0x4ecc10 and 0x4ecc20
// (glPushMatrix and glPopMatrix), four 0x4ecc30(mesh, 2, alpha, blendMesh, light, U, V, −1) without RenderBody: meshes
// 0 to 2 with the object's blendMesh and light and U = V = 0, and mesh 3 with blendMesh 3, the light and the object's U
// and V. Each one, DrawObject's base pass, without the hidden mesh (+0x58) or the R and H scripts, which RenderBody
// looks at and 0x4ecc30 does not; Waterspout01 has none. Without RenderBody's glColor: with the per-vertex light, each
// corner carries its own. A model the library does not have is not drawn.
void DrawWaterspout(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                    Core::Duration frameClock);

// 0x602e90 with Tarkan's 0x51 in 0x6002e0 (0x600c81..0x600cdc): between 0x4ecc10 and 0x4ecc20, two 0x4ecc30 on mesh 0
// without RenderBody. First the base pass (2) with the object's blendMesh, light, U and V, without the hidden mesh
// (+0x58) or the R and H scripts, which RenderBody looks at and 0x4ecc30 does not (Object82 has none); then 0x44 with
// Chrome01 (0x5c0): the chrome's UVs with the normal in the world, additive and with the model's color (that of
// 0x5ffce0, without the per-vertex light), times the alpha if it is below 0.99 (Q-C95). Without the chrome if the mesh
// has N. A model the library does not have is not drawn.
void DrawTarkanChrome(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                      Core::Duration frameClock);

// 0x425260 (from 0x602ed0) with Aida's 0x29 (0x4255f3) and 0x41/0x42 (0x42588d), between 0x4ecc10 and 0x4ecc20:
// model+0x88 at 0 (mesh 0 without per-vertex light, with the model's color and the U and the V scrolled) and one
// 0x4ecc30 on mesh 0 alone, with the object's alpha, blendMesh, light and V and the U (−ftol(T) % 100,000) · step, from
// `worldClock` (0x5767b88). The 0x29: flags 0x42 (additive), the model's color at 0.52 (0x3f051eb8, which stays in the
// model) and step 0.00001f (0x6b8a2c); the 0x41/0x42: flags 2, the color the body left and step 0.00005f (0x6b8a28).
// Then +0x88 goes back to 0xff, which is what those types have in Aida. The other types, or a model the library does
// not have, draw nothing. It draws no rand() and does not touch the object: it runs on each MuRet draw, not only on the
// original's frames.
[[nodiscard]] bool HasAnAidaMeshPass(std::int16_t type);
[[nodiscard]] Core::Expected<void, std::string> DrawAidaMeshPass(Render::ModelBatch& batch,
                                                                 const Models::IModelLibrary& models,
                                                                 const DrawnObject& object, std::int16_t type,
                                                                 float worldClock, Core::Duration frameClock);

// 0x602e90 with the dark horse's case (0xbf) of 0x6002e0: DrawObject's base pass in white (it overwrites the color of
// 0x5ffce0); then 0x44 (additive chrome, Models::ShinePass::Chrome) of meshes 12 to 15 that exist (in DarkHorse.bmd,
// 12) at (1, 0.8, 0.3), times the alpha if it is below 0.99; and, in world `map` (0x6c9dd0), mesh 8's shadow (0x4eff40
// between 8 and 9) at (0, 0, 0, 0.7), blended and flattened on the floor from its place: no shadow on maps 10, 24 to 29
// and 36, and at 0.2 on 7 (0x60073c..0x600787). The normals carry the object's scale, for the light and for the
// chrome's UVs.
GAME_API void DrawDarkHorse(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& horse,
                            Maps::MapId map, Core::Duration frameClock);

// 0x602e90 with the raven's case (0xc0) of 0x6002e0, with the pet's level at 0 (the A9 that brings it does not reach
// the login): glColor3f(1, 1, 1) and the base pass of mesh 3 (dksbody.tga) and of mesh 2 (dkonebody.jpg, the one for a
// level below 20), with the color and the per-vertex light of 0x5ffce0; then the shadow of the five meshes
// (0x4eff40(−1, −1, −1, −1), also those not drawn, Q-C132) at (0, 0, 0, 1), blended and flattened on `groundHeight`,
// the terrain height under the raven (0x600a0b). On map `map` 10, 24 to 29 and 36 there is no shadow, and on 7 it goes
// with alpha 0.2 (0x6009a9..0x6009e5).
void DrawDarkSpirit(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& spirit,
                    float groundHeight, Core::Duration frameClock, Maps::MapId map);

// 0x602e90(object, 0, 0, 10) in 0x6002e0 (0x60033c..0x600435), with `object` as 0x5ffdf0 posed it (which does not look
// at the 10): what the helper (0x445310) and the raven (0x420e11) get with the +0x78 & 0x4000 of their rider or owner.
// The model's color at 1 (0x60039d) and, from mesh 0 to the last, a bare 0x4ecc30(mesh, 0x4040, 0.5, blendMesh, light,
// U · 8, V · 2, 0x620), without RenderBody: glow pass 0x4000 (Models::ShinePass::Chrome5), which 0x4ecc30 looks at
// before the blendMesh and 0x40, with Effect\Chrome02 (0x620) forced, additive, without the per-vertex light and with
// alpha 0.5 instead of the object's. Each mesh that draws it first multiplies the model's color in place by 0.5
// (0x4ed3fd, Q-C95): the k-th one it draws, from 0, goes at 0.5 to the k + 1. As a bare 0x4ecc30, it does not skip the
// hidden mesh (+0x58) or those of script H; it does skip, without multiplying, the meshes without triangles (0x4ecc5b),
// those of the hidden texture 0x12d and those with N or the +0 of 0x60ff50 (0x4ed07a). No shadow and no per-type pass
// (DrawDarkHorse, DrawDarkSpirit, RenderBody(2), DrawFenrirBody). A model the library does not have draws nothing.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawChromeShell(Render::ModelBatch& batch,
                                                                         const Models::IModelLibrary& models,
                                                                         const DrawnObject& object,
                                                                         Core::Duration frameClock);

// 0x602e90 with the Fenrirs (0x14a to 0x14c) in 0x6002e0 (0x60277b..0x60292b), between 0x4ecc10 and 0x4ecc20: the
// model's color at 1 and +0x88 at 0 (without the per-vertex light), 0x4ecc30(0, 2, …) and 0x4ecc30(1, 2, …) with the
// object's alpha, blendMesh, light, U and V and, with `charging` (the Fenrir's action 4, +0x111), mesh 1 again with
// 0x46 (the additive chrome) and Effect\eff_lighting (0x68f). Then, except on maps 10, 24 to 29 and 36, the shadow of
// all the meshes with triangles (0x4eff40(−1, −1, −1, −1)) at (0, 0, 0, 0.7), or 0.2 on 7, blended and flattened from
// its place with the map's spread. Without the model, nothing; the error is that of 0x4ecc30.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawFenrirBody(Render::ModelBatch& batch,
                                                                        const Models::IModelLibrary& models,
                                                                        const DrawnObject& fenrir, Maps::MapId map,
                                                                        bool charging, Core::Duration frameClock);

// 0x600cf2..0x600daa, the 0x1c and 0x1d of maps 11 to 17 after their RenderBody: the shadow (0x4eff40(blendMesh, 2, −1,
// −1)) of the meshes with triangles, except mesh 2 and those with the blendMesh's texture, at (0, 0, 0, 1) (0x620a00(1)
// and glColor4f), blended and flattened on `groundHeight`, the terrain height under the object (0x600d80).
void DrawBloodCastleShadow(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                           float groundHeight, Core::Duration frameClock);

// What 0x42cc10 (the chain of 0x6002e0 on map 30, after 0x438fe0) reads from the object and from outside.
struct CastleSiegeBodyPass
{
    // +0x2: the object's type.
    std::int16_t type = 0;
    // +0x4: 0x606660 leaves it at 0; only the gates look at it.
    std::int32_t field04 = 0;
    // 0x4294b0: the siege byte (0x7239ec).
    bool siegeActive = false;
    // 0x5767b88, the world clock in ms.
    float worldClock = 0.0f;
    // 0x42cfcb: 0x4ee770(0, 0x12f, 0, 0, 0), on the vertices of the freshly posed buffer.
    std::function<Core::Expected<void, std::string>(const DrawnObject&, std::span<const Models::SkinnedMesh>)>
        emitGateVertices{};
};

// 0x42cc10 with a map 30 object that 0x6002e0 draws (+0x58 other than −2), with `object` as 0x5ffce0 left it (its
// color is the model's). Returns true with the types that have their case, which draw their own and stop the chain
// (0x6002e0 does not do its RenderBody); false with the others, which go through 0x42e3d0 (only monster types) and
// go on. The cases:
// - 0xc: the model's color at 1 and two bare 0x4ecc30 with flags 2, mesh 0 with its texture and mesh 1 with
//   Object31\Flag.tga (0x69c);
// - 0x11: the color at 0.45 (0x3ee66666), model+0x88 at 0 and RenderBody(2) with the V at
//   (ftol(T) % 10,000) · 0.0002f;
// - 0x33: model+0x88 at 0 and RenderBody(0x42) with the U at (−ftol(T) % 10,000) · 0.0002f;
// - 0x42: the color at (0.1, 0.4, 0.6) and RenderBody(0x44), the chrome, with the light at
//   sin(T · 0.001f) · 0.2f + 0.3f;
// - 0x32, 0x53, 0x54 and 0x55: RenderBody(2) and, without the siege, the black opaque shadow of 0x4eff40
//   (0x620980 and glColor3f(0, 0, 0)), without the hidden mesh or those with the blendMesh's texture, flattened
//   from its place with map 30's spread 2500;
// - 0x13, without the siege: RenderBody(2); with the color at 0.3, RenderBody(0x44) with Chrome01 (0x5c0) and
//   the blendMesh at 0; with (0.2, 0.2, 0.5), RenderBody(0x48) the same. With the siege it stops at 0x42ce09;
// - 0x3d to 0x40: with +0x4 at 0, RenderBody(2); otherwise it stops at 0x42cfcb (0x4ee770).
// After each case, model+0x88 goes back to 0xff, which on map 30 is what those types already have, and 0x5ffce0
// sets the model's color again. A model the library does not have draws nothing.
[[nodiscard]] GAME_API Core::Expected<bool, std::string>
DrawCastleSiegeBody(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                    const CastleSiegeBodyPass& pass, Core::Duration frameClock);

// The bones of `object` posed as DrawObject poses them, in the world (the rotation times the scale; the translation
// times the scale plus the position, in float, like PosedBonePoint): what 0x4eb860 leaves with its eighth argument at 1
// in its own buffer. Without the model, empty.
[[nodiscard]] std::vector<Math::OriginalMatrix> PosedWorldBones(const Models::IModelLibrary& models,
                                                                const DrawnObject& object);
} // namespace Client::Actors::Drawing

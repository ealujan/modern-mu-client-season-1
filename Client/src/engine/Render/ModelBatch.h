#pragma once

#include "Core/Expected.h"
#include "Data/Models/Model.h"
#include "EngineApi.h"
#include "Math/HalfLifeMath.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/Skin/SkinExpansion.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/TextureEnvMode.h"
#include "Render/TextureSlot.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <system_error>
#include <utility>
#include <vector>

// A pass's 3D as data, without GL. Ranges are never reordered, like the original, which sends them in the order it
// draws.
namespace Client::Render
{
// The blends of 0x4ecc30 (06 § El modelo en el binario). None touches glDepthFunc.
enum class ModelBlend : std::uint8_t
{
    // 0x620980: no blend, culling, depth write, no alpha test.
    Opaque,
    // 0x620a00(1): SRC_ALPHA / ONE_MINUS_SRC_ALPHA, no culling, alpha test, depth write.
    Alpha,
    // 0x620a90: ONE / ONE, no culling or alpha test, no depth write.
    Additive,
    // The shadow: 0x620980 with the mask 0x4eff40 turns off: no blend, culling, no alpha test, no depth write.
    Shadow,
    // A world object's shadow (the horse, 0x6002e0): 0x620a00(1) plus what 0x4eff40 turns off (mask, texture and alpha
    // test): SRC_ALPHA / ONE_MINUS_SRC_ALPHA, no culling, no alpha test, no depth write.
    BlendedShadow,
    // Whirl 90 of map 55 (0x6002e0 with 0x620b10): ZERO / ONE_MINUS_SRC_COLOR, no culling or alpha test, no depth
    // write: it darkens what is behind where its color is bright.
    Subtractive,
    // 0x620b90: ONE_MINUS_SRC_COLOR / ONE, no culling, alpha test or depth write.
    InverseColorAdditive,
    // 620c90: ZERO / SRC_COLOR, no culling, alpha test or depth write.
    Multiplicative,
};

// 621400 already yields eye coordinates; meshes still yield world coordinates.
enum class ModelCoordinateSpace : std::uint8_t
{
    World,
    Eye,
};

// Proven partial effects: they neither run the other axes nor draw vertices.
enum class ModelStateOperation : std::uint8_t
{
    Draw,
    Blend,
    Cull,
    DepthWrite,
    DepthTest,
    AlphaTest,
    Texture2d,
    Binding,
    TextureEnv,
    Fog,
};

struct ModelDrawState
{
    std::optional<TextureSlot> texture;
    ModelBlend blend = ModelBlend::Opaque;
    // false with 0x4ecc30's flag 0x2000 (0x620870 disables the depth test).
    bool depthTest = true;
    ModelCoordinateSpace space = ModelCoordinateSpace::World;

    // Absent keeps ModelBlend's legacy profile; present decouples each axis.
    std::optional<bool> cullEnabled = std::nullopt;
    std::optional<bool> depthWrite = std::nullopt;
    std::optional<bool> alphaTest = std::nullopt;
    std::optional<bool> texture2d = std::nullopt;

    // MuRet's: whether the sun's shadow map takes it (Gpu::GpuSceneEffects). The original has no such state.
    bool throwsShadow = true;

    friend bool operator==(const ModelDrawState&, const ModelDrawState&) = default;
};

// 0x620a90, 0x620b10 and 0x620a00(1) set the blend with its whole profile (culling, depth mask, alpha test and
// texture) and touch neither the depth test nor the bound texture.
[[nodiscard]] inline ModelDrawState Blended(ModelDrawState state, ModelBlend blend)
{
    state.blend = blend;
    state.cullEnabled.reset();
    state.depthWrite.reset();
    state.alphaTest.reset();
    state.texture2d.reset();
    return state;
}

// A mesh of a model, named by what the model cache calls it: the serial of its model and the mesh's index.
struct MeshKey
{
    std::uint64_t serial = 0;
    std::uint16_t mesh = 0;

    friend bool operator==(const MeshKey&, const MeshKey&) = default;
};

// A bone palette copied into the batch (ModelBatch::AddPalette), named by its place in the batch, never by pointer.
enum class PaletteId : std::uint32_t
{
};

// A skinned mesh to draw: its triangles are not in the batch, only what skins them. `mesh` is valid until the batch is
// consumed (the frame's flush).
struct SkinnedDraw
{
    MeshKey key;
    const Data::Models::Mesh* mesh = nullptr;
    PaletteId palette{};
    SkinRecipe recipe;
    SkinnedLook look;
};

struct ModelDrawCommand
{
    ModelDrawState state;
    std::size_t firstVertex = 0;
    std::size_t vertexCount = 0; // in threes
    ModelStateOperation operation = ModelStateOperation::Draw;
    // GL_FOG on with its fog, or off. Not part of the material: kept apart from `state` (ModelBatch::SetFog).
    std::optional<ModelFog> fog = std::nullopt;
    // GL_TEXTURE_ENV_MODE, not part of the material either (ModelBatch::SetTextureEnv).
    TextureEnvMode textureEnv = TextureEnvMode::Modulate;
    // Set: a skinned draw, whose vertexCount is 3 * its triangles and whose firstVertex is unused (its corners are not
    // in the batch; ExpandSkinnedDraws writes them).
    std::optional<SkinnedDraw> skinned = std::nullopt;
};

class ENGINE_API ModelBatch
{
public:
    // Empties triangles/ranges and resets to ModelDrawState{}. Only 620db0 initializes the material; a continuation
    // flush or 6213e0 keeps the current GL axes. 0x620db0, with 0x7d368a0 at 0 (06 § Cámara), also turns fog off
    // (0x620fa5): with initializeMaterial it becomes std::nullopt; without it, it is kept. Nothing touches the texture
    // env mode.
    void Begin(const Pass3D& pass, bool initializeMaterial = true);
    [[nodiscard]] bool InitializesMaterial() const
    {
        return m_initializeMaterial;
    }

    void SetState(const ModelDrawState& state);

    // State observable even without geometry: the fauna material/binder before Begin or an error. A zero-vertex range
    // changes the state in GlModelRenderer without publishing a partial quad; Triangle can continue it if its state
    // matches.
    void ApplyState(const ModelDrawState& state)
    {
        ++m_stateSerial;
        m_state = state;
        if (!ContinuesTheLastDraw())
            m_commands.push_back(NewDraw());
    }

    // Publishes a single effect, even without geometry. The serial is written before the GL sink.
    void ApplyOperation(const ModelDrawState& state, ModelStateOperation operation);

    // Authority of the deferred profile: even SetState with an equal value is a foreign intervention for the binder.
    // The serial neither observes nor restores native GL caches.
    [[nodiscard]] const ModelDrawState& State() const
    {
        return m_state;
    }
    [[nodiscard]] std::uint64_t StateSerial() const
    {
        return m_stateSerial;
    }

    // Call BEFORE Release/loads that mutate GL outside the batch. Does not modify GL or assign a name 0. The owner must
    // submit/flush pending work first and not use the backend between effects.
    [[nodiscard]] Core::Expected<void, std::error_code> InvalidateTextureKnowledge()
    {
        if (!m_commands.empty() || m_primitiveOpen)
            return Core::Unexpected(std::make_error_code(std::errc::operation_in_progress));
        ++m_stateSerial;
        m_state.texture.reset();
        return {};
    }

    // Canonical mark of the backend's single non-nested quad. Begin(pass) does not fabricate its close; a foreign
    // intervention during the quad is detected by serial and keeps the prefix open.
    [[nodiscard]] Core::Expected<void, std::error_code> BeginPrimitive()
    {
        if (m_primitiveOpen)
            return Core::Unexpected(std::make_error_code(std::errc::operation_in_progress));
        m_primitiveOpen = true;
        return {};
    }
    void EndPrimitive()
    {
        m_primitiveOpen = false;
    }
    [[nodiscard]] bool HasOpenPrimitive() const
    {
        return m_primitiveOpen;
    }

    // Goes into the last range if it has the current state, or into a new one.
    void Triangle(const std::array<ModelVertex, 3>& corners);
    // A quad, or a fan of four corners: the triangles (0, 1, 2) and (0, 2, 3).
    void QuadTriangles(const std::array<ModelVertex, 4>& corners);
    // Room for `count` triangles, as that many Triangle calls would leave them: the 3 · `count` corners to fill in
    // order, valid until the next call on the batch. With `count` at 0, nothing changes.
    [[nodiscard]] std::span<ModelVertex> Triangles(std::size_t count);

    // glEnable(GL_FOG) with 0x42b0a0's fog, or glDisable(GL_FOG) with std::nullopt (0x42b0f0): applies to the following
    // ranges, whether or not their state changes, until another SetFog or a Begin that initializes the material. Not
    // part of the material: it changes neither State() nor the serial the particle backend watches.
    void SetFog(const std::optional<ModelFog>& fog);
    [[nodiscard]] const std::optional<ModelFog>& Fog() const;

    // glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, ...) for the following ranges, until another SetTextureEnv. Not
    // part of the material either, and Begin does not touch it: in the original nothing else changes it.
    void SetTextureEnv(TextureEnvMode mode);
    [[nodiscard]] TextureEnvMode TextureEnv() const;

    // Copies `bones` into the batch's palettes, which Begin clears with the rest.
    [[nodiscard]] PaletteId AddPalette(std::span<const Math::BoneTransform> bones);
    [[nodiscard]] std::span<const Math::BoneTransform> Palette(PaletteId id) const;
    // Every palette of the frame, one after the other, in the order they were added.
    [[nodiscard]] std::span<const Math::BoneTransform> PaletteBones() const;

    // A skinned draw of `mesh` with the current state, fog and texture env mode: a command of its own that merges with
    // nothing. A mesh without triangles records nothing.
    void SkinnedTriangles(MeshKey key, const Data::Models::Mesh& mesh, PaletteId palette, const SkinRecipe& recipe,
                          const SkinnedLook& look);
    [[nodiscard]] std::size_t SkinnedDrawCount() const
    {
        return m_skinnedDraws;
    }

    // `vertices` as a range of `like`'s state, fog and texture env mode: into the last range if it is a draw with the
    // same ones, or into a new one (the same for a command that is not a draw, which takes none). The way
    // ExpandSkinnedDraws replays a batch. The ranges of `like` are not read, and `like.skinned` is dropped.
    void AppendRange(const ModelDrawCommand& like, std::span<const ModelVertex> vertices);
    // The same with `corners` vertices to fill, valid until the next call on the batch.
    [[nodiscard]] std::span<ModelVertex> AppendRange(const ModelDrawCommand& like, std::size_t corners);

    [[nodiscard]] const Pass3D& Pass() const;
    [[nodiscard]] std::span<const ModelVertex> Vertices() const;
    [[nodiscard]] std::span<const ModelDrawCommand> Commands() const;

private:
    // The last range if it is a draw with the current state, fog and texture env mode, or a new one, for `corners`.
    void OpenTheDraw(std::size_t corners);
    // Whether the last range is a draw with the current state, fog and texture env mode.
    [[nodiscard]] bool ContinuesTheLastDraw() const;
    // An empty draw range with everything current, starting at the next vertex.
    [[nodiscard]] ModelDrawCommand NewDraw() const;
    // The next `corners` vertices, to fill: they hold what an earlier frame left there.
    [[nodiscard]] std::span<ModelVertex> Room(std::size_t corners);

    Pass3D m_pass;
    ModelDrawState m_state;
    std::optional<ModelFog> m_fog;
    TextureEnvMode m_textureEnv = TextureEnvMode::Modulate;
    std::uint64_t m_stateSerial = 0;
    // The serial and the number of ranges when Triangle last found the last range open for it: while neither changes
    // (every change of the state, fog or texture env mode moves one), the next triangle goes there without comparing.
    std::uint64_t m_openSerial = 0;
    std::size_t m_openCommands = std::numeric_limits<std::size_t>::max();
    bool m_primitiveOpen = false;
    bool m_initializeMaterial = false;
    // Only the first m_vertexCount are this frame's: the rest stay built, so that no vertex is zeroed to be written.
    std::vector<ModelVertex> m_vertices;
    std::size_t m_vertexCount = 0;
    std::vector<ModelDrawCommand> m_commands;
    std::vector<Math::BoneTransform> m_paletteBones;
    // Where each palette starts in m_paletteBones and how many bones it has, indexed by PaletteId.
    std::vector<std::pair<std::size_t, std::size_t>> m_palettes;
    std::size_t m_skinnedDraws = 0;
};
} // namespace Client::Render

template <> struct std::hash<Client::Render::MeshKey>
{
    std::size_t operator()(const Client::Render::MeshKey& key) const noexcept
    {
        // The model's serial, mixed with the mesh index by the 64-bit golden ratio (Knuth).
        constexpr std::uint64_t Mix = 0x9e3779b97f4a7c15ULL;
        return std::hash<std::uint64_t>{}(key.serial ^ (static_cast<std::uint64_t>(key.mesh) * Mix));
    }
};

#pragma once

#include "Combat/DamageView.h"
#include "Core/PixelSize.h"
#include "Kernel/DrawTailState.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/TextureEnvMode.h"

#include <glm/ext/matrix_float4x4.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The damage numbers as the ported drawing drew them (over the world Task 8): data/damage/, which is not recorded
// again. Each state is reached as the game reaches it (the GameServer's D7 and 16 over the real scene; the 1A's number
// takes the stored damage of its target with golpe-0's colour and size, so it draws nothing of its own). A scene that
// reaches one again gives its inputs, the batch around the draw and what the GUI drew, and no quads.
namespace Client::Tests
{
inline constexpr std::array<Core::PixelSize, 2> DamageScreens{{{1024, 768}, {1920, 1080}}};
// At an interface size of 100 % the Hud of this screen is not capped, so the world's viewport is (0, 0, 1280, 992):
// the card cuts what goes over its top row, the screen's 32nd. It has its own states.
inline constexpr Core::PixelSize CappedViewportScreen{1280, 1024};

// The seed rand() has before each state's first packet.
inline constexpr std::uint32_t DamageSeed = 1;

// A number of the pool as the draw found it, with its place in the pool.
struct PooledNumber
{
    std::size_t slot = 0;
    Kernel::DamageNumberState number;
};

// What the draw of the damage numbers had: the pass of its batch, the view of the frame's world pass, the mode, the
// batch's fog and the pool's live numbers.
struct DamageInput
{
    Render::Pass3D pass;
    glm::mat4 worldView{1.0f};
    std::uint8_t mode = 0;
    std::optional<Render::ModelFog> fog;
    std::vector<PooledNumber> numbers;
};

// A digit's (or the miss word's) four model vertices: left-bottom, right-bottom, right-top, left-top, in eye space.
using DamageQuad = std::array<Render::ModelVertex, 4>;

// What of the batch the draw keeps from before it ("in": texture, space and depth test; it overwrites the rest) and
// what it leaves ("out": the whole state), with the fog and the texture env, which it does not touch.
struct DamageBatch
{
    Render::ModelDrawState state;
    Render::TextureEnvMode textureEnv = Render::TextureEnvMode::Modulate;
};

// How a scene drew a case: the numbers are the GUI's flushes before the scene ends.
struct DamageFrame
{
    std::size_t flushesInScene = 0;
    // Model flushes with vertices between them and the scene's end.
    std::size_t modelsAfterThem = 0;
    // Their vertices, in the order they are drawn, moved by their command's translation.
    std::vector<Render::GuiVertex> vertices;
    // Each command's scissor.
    std::vector<std::optional<Render::GuiScissor>> scissors;
};

struct DamageRecord
{
    std::string name;
    Core::PixelSize screen{};
    DamageInput input;
    std::vector<DamageQuad> quads;
    DamageBatch in;
    DamageBatch out;
    // Empty for a record read from the files.
    DamageFrame frame;
};

// A screen's recorded states, in the order they are drawn. No two of a screen draw the same quads, but for the twins.
[[nodiscard]] std::vector<std::string_view> DamageStates(Core::PixelSize screen);
// The states that draw what another one does, each with that one.
inline constexpr std::array<std::pair<std::string_view, std::string_view>, 1> DamageTwins{{{"matar", "golpe-0-otro"}}};

// Every state of DamageStates at a screen, drawn by one game scene: before each one the steps go on until the pool is
// empty. Fails the running test if the scene cannot be made or a state cannot be read.
[[nodiscard]] std::vector<DamageRecord> DrawnDamageStates(Core::PixelSize screen);

// The recording's two files, one case per state and screen, every float as the eight hex digits of its bits.
[[nodiscard]] std::vector<std::string> DamageQuadLines(const std::vector<DamageRecord>& records);
[[nodiscard]] std::vector<std::string> DamageHandOffLines(const std::vector<DamageRecord>& records);
[[nodiscard]] std::filesystem::path DamageData(std::string_view file);
// The records of data/damage/.
[[nodiscard]] std::vector<DamageRecord> ReadDamageRecords();

// The pool of a record's inputs.
[[nodiscard]] std::vector<Kernel::DamageNumberState> PoolOf(const DamageInput& input);
// A batch as the draw of the numbers gets it: what it keeps from before ("in"), and a material it overwrites.
[[nodiscard]] Render::ModelBatch BatchAtTheEntry(const DamageRecord& record);
// What Combat::FillTheDamage makes of a record's inputs, on a batch or on one of its own.
[[nodiscard]] Combat::DamageView ViewOfTheRecord(const DamageRecord& record, Render::ModelBatch& batch);
[[nodiscard]] Combat::DamageView ViewOfTheRecord(const DamageRecord& record);
// The recorded quads the card does not clip whole: in front of the near plane and before the far one (a digit's four
// corners have one depth).
[[nodiscard]] std::vector<DamageQuad> QuadsTheCardDraws(const DamageRecord& record);
} // namespace Client::Tests

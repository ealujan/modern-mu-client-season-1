#pragma once

#include "Core/PixelSize.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "support/RecordingSink.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

// What every family's parity test shares (interface step 6, S3): the vertices a ported drawing and a season1 document
// give, compared bit for bit, the batch's hand-off to the next ported piece, and the recording of both as test data,
// so the check outlives the ported drawing.
namespace Client::Tests
{
// A drawn vertex: where it lands (y from the top) and its UV as bits, its color in straight bytes, what draws it (the
// art's file, a text's pixels or nothing) and its blend.
struct DrawnVertex
{
    std::array<std::uint32_t, 4> bits{};
    std::uint32_t color = 0;
    std::string texture;
    Render::GuiBlend blend = Render::GuiBlend::Premultiplied;

    friend bool operator==(const DrawnVertex&, const DrawnVertex&) = default;
};

void PrintTo(const DrawnVertex& vertex, std::ostream* out);

// The name of what a slot draws: an art's file, a text's pixels. Empty for none. Each family names its own art.
using TextureNamer = std::function<std::string(std::optional<Render::TextureSlot>)>;

// A batch's quads as vertices, six for each quad, y from the top; a slot named by `name`.
[[nodiscard]] std::vector<DrawnVertex> VerticesOf(const Render::SpriteBatch& batch, const TextureNamer& name);

// A GUI draw list's commands as vertices, each index's vertex moved by its command's translation; a slot named by
// `name`.
[[nodiscard]] std::vector<DrawnVertex> VerticesOf(const Render::GuiDrawList& list, const TextureNamer& name);

// Fails, with the first vertex that differs, unless `drawn` and `ported` are the same vertices.
void ExpectTheSameVertices(const std::vector<DrawnVertex>& drawn, const std::vector<DrawnVertex>& ported);

// Fails for each warning the sink took, with the first.
void ExpectNoWarning(const RecordingSink& sink);

// What the batch gives the next quad after a ported piece: its color, its blend, its alpha test and whether its texture
// is on.
struct BatchHandOff
{
    Render::Color color{};
    Render::BlendMode blend = Render::BlendMode::Alpha;
    bool alphaTest = true;
    bool texture = true;

    friend bool operator==(const BatchHandOff&, const BatchHandOff&) = default;
};

void PrintTo(const BatchHandOff& handOff, std::ostream* out);

// What the batch gives a quad drawn now, read from a probe quad on a copy of it.
[[nodiscard]] BatchHandOff HandOffOf(const Render::SpriteBatch& batch);

// A ported piece recorded: its name (a state and a layer), the screen it was drawn on, its vertices as the documents
// must give them and the hand-off it left.
struct RecordedCase
{
    std::string name;
    Core::PixelSize screen{};
    std::vector<DrawnVertex> vertices{};
    BatchHandOff handOff{};
};

// The recording, one record per line: "layer" (the screen as <width>x<height> and the name), "quad" (its GUI blend, its
// color, its four corners' x, y, u and v and its texture, "-" for none) and "leaves" (the hand-off: the color's four
// channels, the blend, the alpha test and the texture switch). A float is the shortest decimals that read back the
// same, or # and its bits in hex when it is not finite. A line end of \r\n reads as \n, and a line that starts with #
// is a comment. Cases come back in the order they were written; a quad is six vertices in the batch's fan order.
[[nodiscard]] std::vector<RecordedCase> ReadRecordedCases(const std::filesystem::path& path);
void WriteRecordedCases(const std::filesystem::path& path, const std::vector<RecordedCase>& cases,
                        std::string_view header = {});

// True with MU_RECORD_GUI_DATA=1. The parity and scene tests then write their data instead of comparing, and fail, so
// that a recording never passes by mistake.
[[nodiscard]] bool RecordingGuiData();

// A test's end when it recorded: fails with the file written.
void FailBecauseRecorded(const std::filesystem::path& path);
} // namespace Client::Tests

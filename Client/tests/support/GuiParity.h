#pragma once

#include "Core/PixelSize.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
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
// A drawn vertex: where it lands (x, then y up as the batch keeps it, as GL's pixels) and its UV as bits, its straight
// color (red, green, blue, alpha) as float bits, what draws it (the art's file, a text's pixels or nothing) and its
// blend. Bits, not bytes or decimals: a color rounded to bytes or a y taken from the top hid the GUI's rounding (bar
// Task 7), and a NaN has no stable text.
struct DrawnVertex
{
    std::array<std::uint32_t, 4> bits{};
    std::array<std::uint32_t, 4> color{};
    std::string texture;
    Render::GuiBlend blend = Render::GuiBlend::Premultiplied;

    friend bool operator==(const DrawnVertex&, const DrawnVertex&) = default;
};

void PrintTo(const DrawnVertex& vertex, std::ostream* out);

// The name of what a slot draws: an art's file, a text's pixels. Empty for none. Each family names its own art.
using TextureNamer = std::function<std::string(std::optional<Render::TextureSlot>)>;

// A batch's quads as vertices, six for each quad, as the batch keeps them (y up); a slot named by `name`.
[[nodiscard]] std::vector<DrawnVertex> VerticesOf(const Render::SpriteBatch& batch, const TextureNamer& name);

// A GUI draw list's commands as vertices, each index's vertex moved by its command's translation and, for a ported
// blend (Render::UsesSpriteSpace), its mesh's -y turned back to the batch's y up; a slot named by `name`.
[[nodiscard]] std::vector<DrawnVertex> VerticesOf(const Render::GuiDrawList& list, const TextureNamer& name);

// Fails, with the first vertex that differs, unless `drawn` and `ported` are the same vertices.
void ExpectTheSameVertices(const std::vector<DrawnVertex>& drawn, const std::vector<DrawnVertex>& ported);

// How the letters a text's box shows stand in the recorded text: from its start (the tiles of a text that is cut on the
// right, the login's) or anywhere in it (a line centered in a box, which the balloons cut on both sides).
enum class ShownLetters : std::uint8_t
{
    FromTheStart,
    Anywhere,
};

// ExpectTheSameVertices, but a text the documents drew whose letters are the start of the recorded text's counts as
// it: the pixels of a text hold only the letters its box shows (front end Task 4). With `Anywhere`, the letters of a
// text's tiles, joined, need only be a non-empty piece of the recorded text; the places, the colors and the blend are
// still compared exactly (front end Task 6).
void ExpectTheSameVerticesAsTheRecordedTexts(std::vector<DrawnVertex> drawn, const std::vector<DrawnVertex>& ported,
                                             ShownLetters shown = ShownLetters::FromTheStart);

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

// A hand-off as a line of handoff.txt holds it: the color's four channels (the bits), the blend, the alpha test and
// the texture switch.
[[nodiscard]] std::string HandOffText(const BatchHandOff& handOff);

// A ported piece recorded: its name (a state and a layer), the screen it was drawn on, its vertices as the documents
// must give them and the hand-off it left.
struct RecordedCase
{
    std::string name;
    Core::PixelSize screen{};
    std::vector<DrawnVertex> vertices{};
    BatchHandOff handOff{};
};

// The recording, one record per line, every float as the eight hex digits of its bits: "layer" (the screen as
// <width>x<height> and the name), "quad" (its GUI blend, its color's four channels, its four corners' x, y up, u and v
// and its texture, "-" for none) and "leaves" (the hand-off: the color's four channels, the blend, the alpha test and
// the texture switch). A line end of \r\n reads as \n, and a line that starts with # or is empty is skipped. Cases come
// back in the order they were written; a quad is six vertices in the batch's fan order. A record the format does not
// know, a quad before any layer, a token that is not eight hex digits and a short record each fail the test.
[[nodiscard]] std::vector<RecordedCase> ReadRecordedCases(const std::filesystem::path& path);
// A quad that the format would write lossily (six vertices that are not one quad's fan, or that differ in color,
// texture or blend) fails the test.
void WriteRecordedCases(const std::filesystem::path& path, const std::vector<RecordedCase>& cases,
                        std::string_view header = {});

// The recording of frames or lines, one each: a line that starts with # is a comment, and a line end of \r\n reads as
// \n.
[[nodiscard]] std::vector<std::string> ReadLines(const std::filesystem::path& path);
void WriteLines(const std::filesystem::path& path, const std::vector<std::string>& lines, std::string_view header = {});

// The environment variable that switches a recording on.
inline constexpr const char* RecordVariable = "MU_RECORD_GUI_DATA";

// True with MU_RECORD_GUI_DATA=1. The parity and scene tests then write their data instead of comparing, and fail, so
// that a recording never passes by mistake.
[[nodiscard]] bool RecordingGuiData();

// A test's end when it recorded: fails with the file written.
void FailBecauseRecorded(const std::filesystem::path& path);

// What `played` differs from in the recording at `path`, line by line (the first line that differs, each with the
// played and the recorded). With MU_RECORD_GUI_DATA=1 it writes the recording, under `header`, fails in place of
// comparing and returns nothing.
[[nodiscard]] std::vector<std::string> CompareOrRecord(const std::filesystem::path& path,
                                                       const std::vector<std::string>& played,
                                                       std::string_view header = {});
// The same for recorded cases (ReadRecordedCases, WriteRecordedCases): a case that differs says its name.
[[nodiscard]] std::vector<std::string> CompareOrRecord(const std::filesystem::path& path,
                                                       const std::vector<RecordedCase>& played,
                                                       std::string_view header = {});

// Whether a test that compares a part of a recording takes a record's line, or its case's name.
using RecordedPart = std::function<bool(std::string_view)>;

// What `played` differs from in the part of the recording at `path`, for a test split to stay short. It never records:
// a part would write over the whole file.
[[nodiscard]] std::vector<std::string> DifferencesFromTheRecorded(const std::filesystem::path& path,
                                                                  const std::vector<std::string>& played,
                                                                  const RecordedPart& part);
[[nodiscard]] std::vector<std::string> DifferencesFromTheRecorded(const std::filesystem::path& path,
                                                                  const std::vector<RecordedCase>& played,
                                                                  const RecordedPart& part);
} // namespace Client::Tests

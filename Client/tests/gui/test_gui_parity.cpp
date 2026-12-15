#include "support/GuiParity.h"

#include "Core/Environment.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest-spi.h>
#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <ios>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <stdlib.h>
#else
#include <cstdlib>
#endif

// The parity harness (interface step 6, S3): the recording of ported vertices and the batch's hand-off, which every
// family's parity test reads, and the switch that records them.
namespace Client::Tests
{
namespace
{
void SetRecording(const std::optional<std::string>& value)
{
#ifdef _WIN32
    _putenv_s(RecordVariable, value.has_value() ? value->c_str() : "");
#else
    if (value.has_value())
        setenv(RecordVariable, value->c_str(), 1);
    else
        unsetenv(RecordVariable);
#endif
}

// The switch set for the test's scope, and as it was before (a run that records sets it) after.
class ScopedRecording
{
public:
    explicit ScopedRecording(const char* value) : m_before(Core::ReadEnvironmentVariable(RecordVariable))
    {
        SetRecording(std::string(value));
    }

    ~ScopedRecording()
    {
        SetRecording(m_before);
    }

    ScopedRecording(const ScopedRecording&) = delete;
    ScopedRecording& operator=(const ScopedRecording&) = delete;

private:
    std::optional<std::string> m_before;
};

std::array<std::uint32_t, 4> BitsOf(float x, float y, float u, float v)
{
    return {std::bit_cast<std::uint32_t>(x), std::bit_cast<std::uint32_t>(y), std::bit_cast<std::uint32_t>(u),
            std::bit_cast<std::uint32_t>(v)};
}

std::array<std::uint32_t, 4> ColorBits(float red, float green, float blue, float alpha)
{
    return BitsOf(red, green, blue, alpha);
}

// Six vertices of a quad whose corners carry the given floats.
std::vector<DrawnVertex> AQuad(float x, float y, float u, float v, const std::array<std::uint32_t, 4>& color,
                               const std::string& texture, Render::GuiBlend blend)
{
    const std::array<std::array<std::uint32_t, 4>, 4> corners{
        BitsOf(x, y, u, v), BitsOf(x + 1.0f, y, u, v), BitsOf(x + 1.0f, y + 1.0f, u, v), BitsOf(x, y + 1.0f, u, v)};
    std::vector<DrawnVertex> vertices;
    for (const std::size_t corner : std::array<std::size_t, 6>{0, 1, 2, 0, 2, 3})
        vertices.push_back(DrawnVertex{.bits = corners[corner], .color = color, .texture = texture, .blend = blend});
    return vertices;
}

RecordedCase ACase()
{
    RecordedCase recorded{.name = "a state Fondo", .screen = {1024, 768}};
    recorded.vertices = AQuad(std::numeric_limits<float>::quiet_NaN(), -0.0f, std::nextafter(0.1f, 1.0f), 0.1f,
                              ColorBits(0.95f, -0.0f, 0.5f, 1.0f), "Data/Interface/a.jpg", Render::GuiBlend::Additive);
    const std::vector<DrawnVertex> text =
        AQuad(1.5f, 2.5f, 0.0f, 1.0f, ColorBits(1.0f, 1.0f, 1.0f, 1.0f), "", Render::GuiBlend::Alpha);
    recorded.vertices.insert(recorded.vertices.end(), text.begin(), text.end());
    recorded.handOff = {
        .color = {0.25f, 0.5f, 0.75f, 1.0f}, .blend = Render::BlendMode::Additive, .alphaTest = false, .texture = true};
    return recorded;
}

void ExpectTheSameCase(const RecordedCase& read, const RecordedCase& written)
{
    EXPECT_EQ(read.name, written.name);
    EXPECT_EQ(read.screen, written.screen);
    ExpectTheSameVertices(read.vertices, written.vertices);
    EXPECT_EQ(read.handOff, written.handOff);
}

class GuiParityTest : public ::testing::Test
{
protected:
    TemporaryFolder m_folder{"gui-parity"};
    std::filesystem::path m_file = m_folder.Path() / "cases.txt";
};

TEST_F(GuiParityTest, ARecordedCaseReadsBackBitForBit)
{
    const RecordedCase written = ACase();
    WriteRecordedCases(m_file, {written, written}, "a header\nof two lines");

    const std::vector<RecordedCase> read = ReadRecordedCases(m_file);

    ASSERT_EQ(read.size(), 2u);
    ExpectTheSameCase(read[0], written);
    ExpectTheSameCase(read[1], written);
    // The NaN and the negative zero keep their bits, which == on floats would not tell.
    EXPECT_EQ(read[0].vertices[0].bits[0], std::bit_cast<std::uint32_t>(std::numeric_limits<float>::quiet_NaN()));
    EXPECT_EQ(read[0].vertices[0].bits[1], std::bit_cast<std::uint32_t>(-0.0f));
    EXPECT_EQ(read[0].vertices[0].bits[2], std::bit_cast<std::uint32_t>(std::nextafter(0.1f, 1.0f)));
}

TEST_F(GuiParityTest, ACrlfRecordingReadsTheSame)
{
    const RecordedCase written = ACase();
    WriteRecordedCases(m_file, {written}, "a header");
    std::ifstream lf(m_file, std::ios::binary);
    const std::filesystem::path crlf = m_folder.Path() / "crlf.txt";
    {
        std::ofstream out(crlf, std::ios::binary);
        for (std::string line; std::getline(lf, line);)
            out << line << "\r\n";
    }

    const std::vector<RecordedCase> read = ReadRecordedCases(crlf);

    ASSERT_EQ(read.size(), 1u);
    ExpectTheSameCase(read[0], written);
}

TEST_F(GuiParityTest, ARecordedFrameReadsBackAlsoFromACrlfFile)
{
    const std::vector<std::string> frames{"a move step rand=00000001+2 | sent -",
                                          "a hover step rand=00000003+4 | sent -"};
    WriteLines(m_file, frames, "a header\nof two lines");
    std::ifstream lf(m_file, std::ios::binary);
    const std::filesystem::path crlf = m_folder.Path() / "crlf.txt";
    {
        std::ofstream out(crlf, std::ios::binary);
        for (std::string line; std::getline(lf, line);)
            out << line << "\r\n";
    }

    EXPECT_EQ(ReadLines(m_file), frames);
    EXPECT_EQ(ReadLines(crlf), frames);
}

TEST(GuiParityHandOffTest, TheHandOffIsTheBatchsState)
{
    Render::SpriteBatch batch;
    batch.Begin({640, 480});
    batch.SetBlend(Render::BlendMode::Additive);
    batch.SetColor({0.25f, 0.5f, 0.75f, 0.5f});

    const BatchHandOff handOff = HandOffOf(batch);

    EXPECT_EQ(handOff, (BatchHandOff{.color = {0.25f, 0.5f, 0.75f, 0.5f},
                                     .blend = Render::BlendMode::Additive,
                                     .alphaTest = false,
                                     .texture = true}));
    // An untextured quad turns the texture and the alpha test off, and they stay off.
    batch.SetBlend(Render::BlendMode::Alpha);
    batch.ColorQuad(0.0f, 0.0f, 1.0f, 1.0f);
    const BatchHandOff after = HandOffOf(batch);
    EXPECT_FALSE(after.texture);
    EXPECT_FALSE(after.alphaTest);
}

TEST(GuiParityHandOffTest, TheHandOffDoesNotTouchTheBatch)
{
    Render::SpriteBatch batch;
    batch.Begin({640, 480});

    static_cast<void>(HandOffOf(batch));

    EXPECT_TRUE(batch.Commands().empty());
}

// A -0 and a +0 draw the same pixel, and the GUI's mesh gives a -0 where the batch has a 0 (a ported blend's y negated
// at the top row of a canvas), so both overloads keep them as the same bits.
TEST(GuiParityVerticesTest, ANegativeZeroIsZeroInTheMeshAndInTheBatch)
{
    Render::GuiDrawList list;
    const Render::GuiMeshId mesh =
        list.AddMesh({{{-0.0f, 0.0f}, {}, {-0.0f, 1.0f}}, {{2.0f, 0.0f}, {}, {}}, {{2.0f, 3.0f}, {}, {}}}, {0, 1, 2});
    list.Draw({.mesh = mesh,
               .translation = {0.0f, 0.0f},
               .texture = std::nullopt,
               .scissor = std::nullopt,
               .blend = Render::GuiBlend::Alpha});
    const auto unnamed = [](std::optional<Render::TextureSlot>) { return std::string(); };

    const std::vector<DrawnVertex> drawn = VerticesOf(list, unnamed);

    ASSERT_EQ(drawn.size(), 3u);
    // The ported blend turns y: 0 becomes -0 and must come back as 0, and the -0 of x and u as 0 too.
    EXPECT_EQ(drawn[0].bits[0], 0u);
    EXPECT_EQ(drawn[0].bits[1], 0u);
    EXPECT_EQ(drawn[0].bits[2], 0u);
    EXPECT_EQ(drawn[1].bits[1], 0u);
    EXPECT_EQ(drawn[2].bits[1], std::bit_cast<std::uint32_t>(-3.0f));

    Render::SpriteBatch batch;
    batch.Begin({640, 480});
    batch.ColorQuad(-0.0f, 0.0f, 10.0f, 10.0f);
    const std::vector<DrawnVertex> ported = VerticesOf(batch, unnamed);
    ASSERT_FALSE(ported.empty());
    EXPECT_EQ(ported[0].bits[0], 0u);
}

// A comparison with the switch on writes the data and fails, so that a recording never passes by mistake.
TEST_F(GuiParityTest, ARecordingRunFails)
{
    EXPECT_FALSE(RecordingGuiData());
    {
        const ScopedRecording recording("1");
        EXPECT_TRUE(RecordingGuiData());
        EXPECT_NONFATAL_FAILURE(FailBecauseRecorded(m_file), "wrote");
    }
    EXPECT_FALSE(RecordingGuiData());
}

std::string TextOfFile(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

void WriteText(const std::filesystem::path& path, const std::string& text)
{
    std::ofstream(path, std::ios::binary) << text;
}

// A recording of one case, whose "quad" line and "leaves" line the test replaces.
std::string Recording(const std::string& quad,
                      const std::string& leaves = "leaves 3f800000 3f800000 3f800000 3f800000 alpha 1 1")
{
    return "layer 1024x768 a state\n" + quad + "\n" + leaves + "\n";
}

constexpr const char* WholeQuad =
    "quad alpha 3f800000 3f800000 3f800000 3f800000 00000000 00000000 00000000 00000000 3f800000 00000000 3f800000 "
    "00000000 3f800000 3f800000 3f800000 3f800000 00000000 3f800000 00000000 3f800000 Data/a.jpg";

TEST_F(GuiParityTest, AWholeQuadReadsAndAFloatWrittenAsDecimalsIsRefused)
{
    WriteText(m_file, Recording(WholeQuad));
    const std::vector<RecordedCase> read = ReadRecordedCases(m_file);
    ASSERT_EQ(read.size(), 1u);
    ASSERT_EQ(read[0].vertices.size(), 6u);
    EXPECT_EQ(read[0].vertices[1].bits[0], std::bit_cast<std::uint32_t>(1.0f));

    // "1.5" starts like a hex number: it is not read as 1.
    std::string decimal = WholeQuad;
    decimal.replace(decimal.find("3f800000 00000000"), 8, "1.5");
    WriteText(m_file, Recording(decimal));
    EXPECT_NONFATAL_FAILURE(static_cast<void>(ReadRecordedCases(m_file)), "eight hex digits");
}

TEST_F(GuiParityTest, APartialTokenIsNotReadAsTheNumberItStartsWith)
{
    std::string partial = WholeQuad;
    partial.replace(partial.find("3f800000 00000000"), 8, "3f80zzzz");
    WriteText(m_file, Recording(partial));
    EXPECT_NONFATAL_FAILURE(static_cast<void>(ReadRecordedCases(m_file)), "3f80zzzz");

    std::string shortToken = WholeQuad;
    shortToken.replace(shortToken.find("3f800000 00000000"), 8, "3f8");
    WriteText(m_file, Recording(shortToken));
    EXPECT_NONFATAL_FAILURE(static_cast<void>(ReadRecordedCases(m_file)), "3f8");
}

TEST_F(GuiParityTest, AnUnknownRecordFails)
{
    WriteText(m_file, Recording(WholeQuad) + "frobnicate 1 2 3\n");
    EXPECT_NONFATAL_FAILURE(static_cast<void>(ReadRecordedCases(m_file)), "an unknown record: frobnicate");
}

TEST_F(GuiParityTest, AQuadBeforeAnyLayerFails)
{
    WriteText(m_file, std::string(WholeQuad) + "\n");
    EXPECT_NONFATAL_FAILURE(static_cast<void>(ReadRecordedCases(m_file)), "a record before any layer");
}

TEST_F(GuiParityTest, ACommentAndABlankLineAreSkipped)
{
    WriteText(m_file, "# a note\n\n" + Recording(WholeQuad));
    EXPECT_EQ(ReadRecordedCases(m_file).size(), 1u);
}

TEST_F(GuiParityTest, AShortLeavesRecordFails)
{
    WriteText(m_file, Recording(WholeQuad, "leaves 3f800000 3f800000"));
    EXPECT_NONFATAL_FAILURE(static_cast<void>(ReadRecordedCases(m_file)), "a short or long \"leaves\" record");
}

TEST_F(GuiParityTest, AQuadWithPerCornerColorsIsNotWrittenLossily)
{
    RecordedCase recorded = ACase();
    recorded.vertices[2].color = ColorBits(0.0f, 0.0f, 0.0f, 0.0f);

    EXPECT_NONFATAL_FAILURE(WriteRecordedCases(m_file, {recorded}), "not one quad's fan of one color");
}

TEST_F(GuiParityTest, ASixVertexRunThatIsNotAFanIsNotWrittenLossily)
{
    RecordedCase recorded = ACase();
    std::swap(recorded.vertices[3], recorded.vertices[5]);

    EXPECT_NONFATAL_FAILURE(WriteRecordedCases(m_file, {recorded}), "not one quad's fan");
}

TEST_F(GuiParityTest, AWholeQuadDoesNotFailWhenWritten)
{
    WriteRecordedCases(m_file, {ACase()});
    EXPECT_EQ(ReadRecordedCases(m_file).size(), 1u);
}

TEST(GuiParityVerticesTest, ABatchGivesItsFloatsAsItKeepsThem)
{
    Render::SpriteBatch batch;
    batch.Begin({640, 480});
    batch.SetColor({0.95f, 0.5f, 0.25f, 0.75f});
    batch.ColorQuad(10.0f, 20.0f, 30.0f, 40.0f);

    const std::vector<DrawnVertex> drawn =
        VerticesOf(batch, [](std::optional<Render::TextureSlot>) { return std::string(); });

    ASSERT_EQ(drawn.size(), 6u);
    // 0.95 is not 242 / 255, and y is not from the top.
    EXPECT_EQ(drawn[0].color, ColorBits(0.95f, 0.5f, 0.25f, 0.75f));
    EXPECT_EQ(drawn[0].bits[0], std::bit_cast<std::uint32_t>(batch.Vertices()[0].x));
    EXPECT_EQ(drawn[0].bits[1], std::bit_cast<std::uint32_t>(batch.Vertices()[0].y));
}

// A list with one mesh of one triangle, drawn with `blend`.
Render::GuiDrawList AListOf(Render::GuiBlend blend)
{
    Render::GuiDrawList list;
    const Render::GuiMeshId mesh = list.AddMesh({{{1.0f, -20.0f}, {0.95f, 0.5f, 0.25f, 0.75f}, {0.0f, 1.0f}},
                                                 {{2.0f, -20.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {}},
                                                 {{2.0f, -30.0f}, {}, {}}},
                                                {0, 1, 2});
    list.Draw(
        {.mesh = mesh, .translation = {10.0f, 0.0f}, .texture = std::nullopt, .scissor = std::nullopt, .blend = blend});
    return list;
}

TEST(GuiParityVerticesTest, AGuiMeshOfAPortedBlendGivesTheBatchsYUp)
{
    const Render::GuiDrawList list = AListOf(Render::GuiBlend::Alpha);

    const std::vector<DrawnVertex> drawn =
        VerticesOf(list, [](std::optional<Render::TextureSlot>) { return std::string(); });

    ASSERT_EQ(drawn.size(), 3u);
    EXPECT_EQ(drawn[0].bits[0], std::bit_cast<std::uint32_t>(11.0f));
    EXPECT_EQ(drawn[0].bits[1], std::bit_cast<std::uint32_t>(20.0f));
    EXPECT_EQ(drawn[0].color, ColorBits(0.95f, 0.5f, 0.25f, 0.75f));
}

TEST(GuiParityVerticesTest, AGuiMeshOfThePremultipliedBlendKeepsItsY)
{
    const Render::GuiDrawList list = AListOf(Render::GuiBlend::Premultiplied);

    const std::vector<DrawnVertex> drawn =
        VerticesOf(list, [](std::optional<Render::TextureSlot>) { return std::string(); });

    ASSERT_EQ(drawn.size(), 3u);
    EXPECT_EQ(drawn[0].bits[1], std::bit_cast<std::uint32_t>(-20.0f));
}

// A comparison with the switch on writes the data and fails, so that a recording never passes by mistake.
TEST_F(GuiParityTest, ACaseRecordingRunWritesTheFileAndFails)
{
    const std::vector<RecordedCase> played{ACase()};
    const ScopedRecording recording("1");

    std::vector<std::string> differ{"not set"};
    EXPECT_NONFATAL_FAILURE(differ = CompareOrRecord(m_file, played, "a header"), "wrote");

    EXPECT_TRUE(differ.empty());
    const std::vector<RecordedCase> read = ReadRecordedCases(m_file);
    ASSERT_EQ(read.size(), 1u);
    ExpectTheSameCase(read[0], played[0]);
}

TEST_F(GuiParityTest, ALinesRecordingRunWritesTheFileAndFails)
{
    const std::vector<std::string> played{"a move step | sent -", "a hover step | sent -"};
    const ScopedRecording recording("1");

    std::vector<std::string> differ{"not set"};
    EXPECT_NONFATAL_FAILURE(differ = CompareOrRecord(m_file, played, "a header"), "wrote");

    EXPECT_TRUE(differ.empty());
    EXPECT_EQ(ReadLines(m_file), played);
}

TEST_F(GuiParityTest, WithoutTheSwitchTheLinesAreComparedAndTheFileIsNotWritten)
{
    WriteLines(m_file, {"one", "two"});
    const std::string before = TextOfFile(m_file);

    EXPECT_TRUE(CompareOrRecord(m_file, std::vector<std::string>{"one", "two"}).empty());
    const std::vector<std::string> differ = CompareOrRecord(m_file, std::vector<std::string>{"one", "three"});

    ASSERT_EQ(differ.size(), 1u);
    EXPECT_NE(differ[0].find("played   three"), std::string::npos);
    EXPECT_NE(differ[0].find("recorded two"), std::string::npos);
    EXPECT_EQ(TextOfFile(m_file), before);
}

TEST_F(GuiParityTest, WithoutTheSwitchTheCasesAreComparedAndTheFileIsNotWritten)
{
    WriteRecordedCases(m_file, {ACase()});
    const std::string before = TextOfFile(m_file);
    RecordedCase other = ACase();
    other.vertices[0].bits[0] = std::bit_cast<std::uint32_t>(7.0f);
    other.vertices[3].bits[0] = other.vertices[0].bits[0];

    EXPECT_TRUE(CompareOrRecord(m_file, std::vector<RecordedCase>{ACase()}).empty());
    EXPECT_FALSE(CompareOrRecord(m_file, std::vector<RecordedCase>{other}).empty());
    EXPECT_EQ(TextOfFile(m_file), before);
}

TEST_F(GuiParityTest, TheSwitchIsPutBackAsItWas)
{
    {
        const ScopedRecording outer("1");
        {
            const ScopedRecording inner("0");
            EXPECT_FALSE(RecordingGuiData());
        }
        EXPECT_TRUE(RecordingGuiData());
    }
}
} // namespace
} // namespace Client::Tests

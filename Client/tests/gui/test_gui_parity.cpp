#include "support/GuiParity.h"

#include "Core/Environment.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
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
#include <ios>
#include <limits>
#include <optional>
#include <string>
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
constexpr const char* RecordVariable = "MU_RECORD_GUI_DATA";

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
} // namespace
} // namespace Client::Tests

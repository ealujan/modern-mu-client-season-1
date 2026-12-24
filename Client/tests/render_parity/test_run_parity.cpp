#include "Core/Environment.h"
#include "Core/PixelSize.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/IRenderBackend.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/ScriptedClientRun.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// OpenGL and SDL GPU draw the behavior golden's recorded runs the same (ADR 0034): a scene of
// tests/characterization/scenes is played once through each backend, with the golden's clock and seeds both times, and
// the screen is read after the draw of the chosen frames, as a screenshot reads it, and compared pixel by pixel. The
// frames come from test_characterization's trace (MU_CHARACTERIZATION_TRACE=1).
namespace Client::Tests
{
namespace
{
// tests/characterization, or the folder in MU_CLIENT_CHARACTERIZATION_DIR: a package of the tests runs away from the
// repo (Client/tools/windows/build.ps1 -GraphicsTests).
std::filesystem::path CharacterizationDir()
{
    return GoldenDirFromValue(Core::ReadEnvironmentVariable("MU_CLIENT_CHARACTERIZATION_DIR"))
        .value_or(std::filesystem::path(MU_CHARACTERIZATION_DIR));
}

// The golden's screen, which the scenes' mouse positions are in.
constexpr Core::PixelSize GoldenScreen{.width = 640, .height = 480};
constexpr Core::PixelSize FullHdScreen{.width = 1920, .height = 1080};
constexpr std::size_t RgbBytes = 3;

std::size_t PictureBytes(Core::PixelSize screen)
{
    return static_cast<std::size_t>(screen.width) * static_cast<std::size_t>(screen.height) * RgbBytes;
}

// What one backend drew at each chosen frame.
using RunPictures = std::map<int, std::vector<std::uint8_t>>;

// `script` until the frame before its first mouse event.
Script BeforeTheFirstMouseEvent(Script script)
{
    const auto mouse = std::ranges::find(script.rows, std::string("mouse"), &ScriptRow::event);
    if (mouse != script.rows.end())
    {
        script.frames = mouse->frame - 1;
        script.rows.erase(mouse, script.rows.end());
    }
    return script;
}

class RunParityTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        ASSERT_NO_FATAL_FAILURE(GoldenDataTest::SetUp());
        auto data = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(data.HasValue()) << data.Error();
        m_data = std::make_unique<Tables::GameData>(std::move(data).Value());
    }

    void TearDown() override
    {
        if (m_targets.has_value())
        {
            m_targets->Close();
        }
    }

    // scenes/<scene>.tsv, or nothing after failing the test.
    static std::optional<Script> SceneScript(std::string_view scene)
    {
        auto script = ReadScript(CharacterizationDir() / "scenes" / std::format("{}.tsv", scene));
        EXPECT_TRUE(script.HasValue()) << script.Error();
        if (!script.HasValue())
        {
            return std::nullopt;
        }
        return std::move(script).Value();
    }

    // `script` played on each backend at `screen`, and their pictures of `frames` within ParityTolerance, with the
    // animated models as skinned draws that each backend skinned in its shaders.
    void ExpectParity(const Script& script, Core::PixelSize screen, std::span<const int> frames)
    {
        m_targets.emplace(screen);
        m_targets->Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        // Exact parity needs OpenGL on Vulkan's conventions: without them, edge pixels differ by up to 255 levels.
        m_targets->RequireVulkanConventions();
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        const RunPictures openGl = PicturesOf(m_targets->OpenGl(), m_targets->OpenGlFrame(), script, screen, frames);
        const std::uint64_t openGlSkinned = m_targets->OpenGl().TakeCounts().skinnedDraws;
        const RunPictures sdlGpu = PicturesOf(m_targets->SdlGpu(), m_targets->SdlGpuFrame(), script, screen, frames);
        const std::uint64_t sdlGpuSkinned = m_targets->SdlGpu().TakeCounts().skinnedDraws;
        for (const int frame : frames)
        {
            ExpectTheSame(frame, screen, openGl, sdlGpu);
        }
        ExpectSkinnedInTheShaders(openGlSkinned, sdlGpuSkinned);
    }

private:
    // `script` played on `backend`, drawing on `target` at `screen`, and the screen read after the draw of each of
    // `frames`.
    RunPictures PicturesOf(Render::IRenderBackend& backend, Render::Frame::IFrameTarget& target, const Script& script,
                           Core::PixelSize screen, std::span<const int> frames)
    {
        RunPictures pictures;
        const auto read = [&](int frame, Render::Frame::SceneCanvas& canvas)
        {
            if (std::ranges::find(frames, frame) == frames.end())
            {
                return;
            }
            canvas.flushModels();
            canvas.flushSprites();
            pictures[frame] = backend.ScreenReader().ReadTheScreen(screen);
        };
        ScriptedClientRun run(m_dataRoot, *m_data,
                              ScriptedClientDevices{.frame = target,
                                                    .textures = backend.Textures(),
                                                    .screenReader = backend.ScreenReader(),
                                                    .screen = screen},
                              read);
        static_cast<void>(run.Play(script));
        return pictures;
    }

    // Both backends drew skinned draws (the characters of the selection, then the world's monsters, NPCs and
    // characters), and neither warned, as each does once when a flush's skinned draws do not fit its shaders and go
    // expanded on the CPU.
    void ExpectSkinnedInTheShaders(std::uint64_t openGlSkinned, std::uint64_t sdlGpuSkinned)
    {
        EXPECT_GT(openGlSkinned, 0u);
        EXPECT_GT(sdlGpuSkinned, 0u);
        RecordProperty("openGlSkinnedDraws", std::to_string(openGlSkinned));
        RecordProperty("sdlGpuSkinnedDraws", std::to_string(sdlGpuSkinned));
        EXPECT_TRUE(m_targets->BackendWarnings().empty()) << ::testing::PrintToString(
            std::vector<std::string>(m_targets->BackendWarnings().begin(), m_targets->BackendWarnings().end()));
    }

    // Both backends drew `frame`, something, and within ParityTolerance.
    void ExpectTheSame(int frame, Core::PixelSize screen, const RunPictures& openGl, const RunPictures& sdlGpu)
    {
        SCOPED_TRACE(std::format("frame {}", frame));
        const auto gl = openGl.find(frame);
        const auto gpu = sdlGpu.find(frame);
        ASSERT_NE(gl, openGl.end()) << "OpenGL no dibujó el frame";
        ASSERT_NE(gpu, sdlGpu.end()) << "SDL GPU no dibujó el frame";
        ASSERT_EQ(gl->second.size(), PictureBytes(screen));
        ASSERT_EQ(gpu->second.size(), PictureBytes(screen));
        EXPECT_FALSE(std::ranges::all_of(gl->second, [](std::uint8_t byte) { return byte == 0; }));
        EXPECT_FALSE(std::ranges::all_of(gpu->second, [](std::uint8_t byte) { return byte == 0; }));
        const ParityPictures pictures{.openGl = gl->second, .sdlGpu = gpu->second};
        m_targets->WriteWhenTheyDiffer(pictures, frame);
        const PictureDifference difference = ComparePictures(pictures.openGl, pictures.sdlGpu);
        EXPECT_TRUE(IsWithin(difference, ParityTolerance)) << ::testing::PrintToString(difference);
    }

    std::unique_ptr<Tables::GameData> m_data;
    // Before the targets: the fonts read their file until the frames close.
    TemporaryFolder m_folder{"run-parity"};
    std::optional<ParityTargets> m_targets;
};

// Frame 15: the login, waiting for the GameServer's address. Frame 29: the character selection with char0001, before
// the click on it. Frame 138: Lorencia, 100 frames after the world entry.
TEST_F(RunParityTest, LoginToLorencia)
{
    const std::optional<Script> script = SceneScript("LoginToLorencia");
    ASSERT_TRUE(script.has_value());
    constexpr std::array Frames{15, 29, 138};
    ExpectParity(*script, GoldenScreen, Frames);
}

// Frame 96: the crowd, the most living actors of the scene (the hero and the spider, frames 85 to 139), with the
// Energy Ball cast at the spider.
TEST_F(RunParityTest, WalkAndFight)
{
    const std::optional<Script> script = SceneScript("WalkAndFight");
    ASSERT_TRUE(script.has_value());
    constexpr std::array Frames{96};
    ExpectParity(*script, GoldenScreen, Frames);
}

// Frame 101: the inventory and Amy's shop open (frames 94 to 109), with the pointer on the potion since frame 100.
TEST_F(RunParityTest, InventoryShopAndChat)
{
    const std::optional<Script> script = SceneScript("InventoryShopAndChat");
    ASSERT_TRUE(script.has_value());
    constexpr std::array Frames{101};
    ExpectParity(*script, GoldenScreen, Frames);
}

// LoginToLorencia until frame 29, the last before its first mouse event (frame 30), whose position is the 640 × 480
// screen's. Frame 15: the login. Frame 29: the character selection.
TEST_F(RunParityTest, LoginToLorenciaAt1920x1080)
{
    const std::optional<Script> script = SceneScript("LoginToLorencia");
    ASSERT_TRUE(script.has_value());
    constexpr std::array Frames{15, 29};
    ExpectParity(BeforeTheFirstMouseEvent(*script), FullHdScreen, Frames);
}
} // namespace
} // namespace Client::Tests

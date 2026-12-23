#include "support/FrameDigest.h"

#include "App/GameClient.h"
#include "Kernel/SceneId.h"
#include "Core/Environment.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Tables/GameData.h"
#include "support/BlackScreenReader.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingFrameTarget.h"
#include "support/ScenePrinters.h"
#include "support/ScriptedClientRun.h"
#include "support/TemporaryFolder.h"
#include "Assets/FaunaModels.h"
#include "Assets/ModelTextureTable.h"
#include "Data/Models/Model.h"
#include "Data/Models/ModelTextures.h"
#include "Models/ModelId.h"
#include "Models/ModelTextureSlots.h"
#include "Render/TextureSlot.h"
#include "Session/ModuleStates.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The behavior golden (refactor plan, AR0.3): a scene script drives the whole client, App::GameClient, frame by
// frame, and each frame's FrameDigest must match golden/<scene>.tsv. README.md says how to write a scene and when a
// golden may change.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Screen{.width = 640, .height = 480};

std::filesystem::path CharacterizationDir()
{
    return MU_CHARACTERIZATION_DIR;
}

bool EnvironmentFlag(const char* name)
{
    return Core::ReadEnvironmentVariable(name).value_or("") == "1";
}

// The golden's client: ScriptedClientRun drawing into a frame target that records each frame, with a texture store
// that keeps what was loaded and a black screen, at 640 × 480. Each frame's FrameDigest is the one the golden keeps.
class GoldenClient
{
public:
    GoldenClient(const std::filesystem::path& dataRoot, const Tables::GameData& data,
                 const std::filesystem::path& screenshotFolder = {})
        : m_run(dataRoot, data,
                ScriptedClientDevices{
                    .frame = m_target, .textures = m_textures, .screenReader = m_screenReader, .screen = Screen},
                {}, screenshotFolder)
    {
    }

    GoldenClient(const GoldenClient&) = delete;
    GoldenClient& operator=(const GoldenClient&) = delete;
    ~GoldenClient() = default;

    // One frame (ScriptedClientRun::RunFrame) and its digest.
    FrameDigest RunFrame()
    {
        m_run.RunFrame();
        return TakeTheDigest();
    }

    // One frame, and how many GUI commands it flushed.
    [[nodiscard]] std::size_t GuiCommandsOfNextFrame()
    {
        m_run.RunFrame();
        std::size_t commands = 0;
        for (const RecordedFrame& frame : m_target.frames)
            for (const FrameEvent& event : frame.events)
                if (event.kind == FrameEvent::Kind::GuiFlush)
                    commands += event.guiCommands.size();
        m_target.frames.clear();
        return commands;
    }

    // ScriptedClientRun::Play, with each frame's number and digest for `afterTheFrame`.
    bool Play(const Script& script, const std::function<void(int frame, const FrameDigest& digest)>& afterTheFrame = {})
    {
        return m_run.Play(script,
                          [&](int frame)
                          {
                              const FrameDigest digest = TakeTheDigest();
                              if (afterTheFrame)
                              {
                                  afterTheFrame(frame, digest);
                              }
                          });
    }

    [[nodiscard]] ScriptedClientRun& Run()
    {
        return m_run;
    }

    [[nodiscard]] const FakeTextureStore& Textures() const
    {
        return m_textures;
    }

    [[nodiscard]] int ScreenReads() const
    {
        return m_screenReader.reads;
    }

private:
    // The digest of the frame that just ran, from the last frame it drew; the next frame records from nothing.
    FrameDigest TakeTheDigest()
    {
        static const RecordedFrame NoDraw{};
        const RecordedFrame& drawn = m_target.frames.empty() ? NoDraw : m_target.frames.back();
        const FrameDigest digest =
            DigestOf(drawn, m_run.SentThisFrame(), m_run.Client().RandomState(), m_run.Client().World());
        m_target.frames.clear();
        return digest;
    }

    RecordingFrameTarget m_target{Screen};
    FakeTextureStore m_textures;
    BlackScreenReader m_screenReader;
    ScriptedClientRun m_run;
};

std::string GoldenText(const std::vector<FrameDigest>& digests)
{
    std::string text = "frame\tdraw\tsent\trand\tstate\n";
    for (std::size_t frame = 0; frame < digests.size(); ++frame)
    {
        const FrameDigest& digest = digests[frame];
        text += std::format("{}\t{:016x}\t{:016x}\t{:08x}\t{:016x}\n", frame, digest.draw, digest.sent,
                            digest.randState, digest.state);
    }
    return text;
}

Core::Expected<std::vector<FrameDigest>, std::string> ReadGolden(const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file)
    {
        return Core::Unexpected(
            std::format("{} does not open: write it with MU_CHARACTERIZATION_WRITE=1", path.string()));
    }
    std::vector<FrameDigest> digests;
    std::string line;
    std::getline(file, line);
    while (std::getline(file, line))
    {
        const std::vector<std::string> fields = SplitTabs(line);
        if (fields.size() != 5)
        {
            return Core::Unexpected(std::format("{}: a row without five fields: {}", path.string(), line));
        }
        digests.push_back(FrameDigest{.draw = std::stoull(fields[1], nullptr, 16),
                                      .sent = std::stoull(fields[2], nullptr, 16),
                                      .randState = static_cast<std::uint32_t>(std::stoul(fields[3], nullptr, 16)),
                                      .state = std::stoull(fields[4], nullptr, 16)});
    }
    return digests;
}

std::string AudioText(const std::vector<std::string>& rows)
{
    std::string text = "frame\tevent\tvalue\n";
    for (const std::string& row : rows)
    {
        text += row + "\n";
    }
    return text;
}

Core::Expected<std::vector<std::string>, std::string> ReadAudioGolden(const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file)
    {
        return Core::Unexpected(
            std::format("{} does not open: write it with MU_CHARACTERIZATION_WRITE=1", path.string()));
    }
    std::vector<std::string> rows;
    std::string line;
    std::getline(file, line);
    while (std::getline(file, line))
    {
        rows.push_back(line);
    }
    return rows;
}

std::optional<std::string> FirstAudioDifference(const std::vector<std::string>& expected,
                                                const std::vector<std::string>& actual)
{
    for (std::size_t row = 0; row < std::min(expected.size(), actual.size()); ++row)
    {
        if (expected[row] != actual[row])
        {
            return std::format("audio row {} is \"{}\" instead of \"{}\"", row + 1, actual[row], expected[row]);
        }
    }
    if (expected.size() != actual.size())
    {
        return std::format("{} audio rows instead of {}", actual.size(), expected.size());
    }
    return std::nullopt;
}

// The first frame that differs and which of its fields, or nothing if both lists are the same.
std::optional<std::string> FirstDifference(const std::vector<FrameDigest>& expected,
                                           const std::vector<FrameDigest>& actual)
{
    for (std::size_t frame = 0; frame < std::min(expected.size(), actual.size()); ++frame)
    {
        const FrameDigest& was = expected[frame];
        const FrameDigest& is = actual[frame];
        if (was == is)
        {
            continue;
        }
        std::string fields;
        for (const auto& [name, differs] : {std::pair{"draw", was.draw != is.draw},
                                            {"sent", was.sent != is.sent},
                                            {"rand", was.randState != is.randState},
                                            {"state", was.state != is.state}})
        {
            if (differs)
            {
                fields += std::format("{}{}", fields.empty() ? "" : ", ", name);
            }
        }
        return std::format("frame {} differs in {}", frame, fields);
    }
    if (expected.size() != actual.size())
    {
        return std::format("{} frames instead of {}", actual.size(), expected.size());
    }
    return std::nullopt;
}

struct SceneRun
{
    std::vector<FrameDigest> digests;
    std::vector<std::string> audio;
};

class CharacterizationTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        ASSERT_NO_FATAL_FAILURE(GoldenDataTest::SetUp());
        auto data = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(data.HasValue()) << data.Error();
        m_data = std::make_unique<Tables::GameData>(std::move(data).Value());
    }

    // The digest of every frame of `scene`, from 0 to its end row, and every call to the audio device.
    SceneRun Run(std::string_view scene)
    {
        const auto script = ReadScript(CharacterizationDir() / "scenes" / std::format("{}.tsv", scene));
        EXPECT_TRUE(script.HasValue()) << script.Error();
        if (!script.HasValue())
        {
            return {};
        }
        const bool trace = EnvironmentFlag("MU_CHARACTERIZATION_TRACE");
        auto client = std::make_unique<GoldenClient>(m_dataRoot, *m_data);
        SceneRun run;
        static_cast<void>(client->Play(script.Value(),
                                       [&](int frame, const FrameDigest& digest)
                                       {
                                           run.digests.push_back(digest);
                                           if (trace)
                                           {
                                               std::printf("frame %d: %s\n", frame, client->Run().Trace().c_str());
                                           }
                                       }));
        run.audio = client->Run().AudioRows();
        return run;
    }

    // Compares `scene` with its goldens, or writes them with MU_CHARACTERIZATION_WRITE=1.
    void ExpectTheGolden(std::string_view scene)
    {
        const SceneRun run = Run(scene);
        const std::filesystem::path golden = CharacterizationDir() / "golden" / std::format("{}.tsv", scene);
        const std::filesystem::path audioGolden = CharacterizationDir() / "golden" / std::format("{}.audio.tsv", scene);
        if (EnvironmentFlag("MU_CHARACTERIZATION_WRITE"))
        {
            std::ofstream(golden, std::ios::binary) << GoldenText(run.digests);
            std::ofstream(audioGolden, std::ios::binary) << AudioText(run.audio);
            std::printf("wrote %s and %s\n", golden.string().c_str(), audioGolden.string().c_str());
            return;
        }
        const auto expected = ReadGolden(golden);
        ASSERT_TRUE(expected.HasValue()) << expected.Error();
        const std::optional<std::string> difference = FirstDifference(expected.Value(), run.digests);
        EXPECT_FALSE(difference.has_value()) << scene << ": " << difference.value_or("");
        const auto expectedAudio = ReadAudioGolden(audioGolden);
        ASSERT_TRUE(expectedAudio.HasValue()) << expectedAudio.Error();
        const std::optional<std::string> audioDifference = FirstAudioDifference(expectedAudio.Value(), run.audio);
        EXPECT_FALSE(audioDifference.has_value()) << scene << ": " << audioDifference.value_or("");
    }

    // LoginToLorencia with `extra` rows, played to its end: the client, or nullptr after a failure.
    std::unique_ptr<GoldenClient> PlayLoginToLorenciaWith(const std::vector<ScriptRow>& extra)
    {
        auto script = ReadScript(CharacterizationDir() / "scenes" / "LoginToLorencia.tsv");
        EXPECT_TRUE(script.HasValue()) << script.Error();
        if (!script.HasValue())
            return nullptr;
        std::vector<ScriptRow>& rows = script.Value().rows;
        rows.insert(rows.end(), extra.begin(), extra.end());
        std::ranges::stable_sort(rows, {}, &ScriptRow::frame);
        auto client = std::make_unique<GoldenClient>(m_dataRoot, *m_data);
        if (!client->Play(script.Value()))
            return nullptr;
        return client;
    }

    std::unique_ptr<Tables::GameData> m_data;
};

TEST_F(CharacterizationTest, LoginToLorencia)
{
    ExpectTheGolden("LoginToLorencia");
}

TEST_F(CharacterizationTest, WalkAndFight)
{
    ExpectTheGolden("WalkAndFight");
}

TEST_F(CharacterizationTest, InventoryShopAndChat)
{
    ExpectTheGolden("InventoryShopAndChat");
}

TEST_F(CharacterizationTest, EventEntry)
{
    ExpectTheGolden("EventEntry");
}

TEST_F(CharacterizationTest, IdleKeepalive)
{
    ExpectTheGolden("IdleKeepalive");
}

// Not a golden scene: the JPEG goes to a file. The ConnectServer stays silent, so the session waits for its hello.
// Hovering a button of the bar shows its help (a GUI command of the bar's help box): only when the host has been told
// where the mouse is, as Main tells it by offering every event. No scene puts the mouse on the bar, so no golden says
// it.
TEST_F(CharacterizationTest, TheMouseOverTheBarShowsItsHelp)
{
    // One GUI host per process: the runs go one after the other.
    const auto commandsAfterMovingTo = [this](const char* mouse)
    {
        const auto client = PlayLoginToLorenciaWith({});
        EXPECT_NE(client, nullptr);
        if (client == nullptr)
            return std::size_t{0};
        EXPECT_TRUE(client->Run().Apply(ScriptRow{.frame = 0, .event = "mouse", .value = mouse}).HasValue());
        return client->GuiCommandsOfNextFrame();
    };
    const std::size_t overTheCommands = commandsAfterMovingTo("30 444");
    const std::size_t awayFromTheBar = commandsAfterMovingTo("30 300");

    EXPECT_GT(overTheCommands, awayFromTheBar);
}

TEST_F(CharacterizationTest, PrintScreenReadsTheScreenOnce)
{
    const TemporaryFolder folder("print-screen");
    GoldenClient client(m_dataRoot, *m_data, folder.Path());
    const auto started = client.Run().Start();
    ASSERT_TRUE(started.HasValue()) << started.Error();
    for (int frame = 0; frame < 12; ++frame)
    {
        static_cast<void>(client.RunFrame());
    }
    ASSERT_EQ(client.Run().CurrentScene(), Kernel::SceneId::Login);
    for (const char* event : {"key-down", "key-up", "end", "end"})
    {
        const auto applied = client.Run().Apply(ScriptRow{.frame = 0, .event = event, .value = "PrintScreen"});
        ASSERT_TRUE(applied.HasValue()) << applied.Error();
        static_cast<void>(client.RunFrame());
    }
    EXPECT_EQ(client.Run().Failure(), std::nullopt);
    EXPECT_EQ(client.ScreenReads(), 1);
    EXPECT_TRUE(std::filesystem::exists(folder.Path() / "Screen(11_26-12_00)-0000.jpg"));
}

TEST_F(CharacterizationTest, IsDeterministic)
{
    const SceneRun first = Run("LoginToLorencia");
    const SceneRun second = Run("LoginToLorencia");
    ASSERT_FALSE(first.digests.empty());
    ASSERT_FALSE(first.audio.empty());
    const std::optional<std::string> difference = FirstDifference(first.digests, second.digests);
    EXPECT_FALSE(difference.has_value()) << difference.value_or("");
    const std::optional<std::string> audioDifference = FirstAudioDifference(first.audio, second.audio);
    EXPECT_FALSE(audioDifference.has_value()) << audioDifference.value_or("");
}

// Each mesh of `model` whose slot does not hold its texture's name or whose texture is not uploaded.
std::vector<std::string> MisplacedTextures(GoldenClient& client, std::uint16_t model)
{
    Assets::FaunaModels& fauna = client.Run().Client().States().assets.fauna;
    const Models::ModelTextureSlots& slots = fauna.TextureTable().Slots();
    const Data::Models::Model* found = fauna.Find(Models::ModelId{model});
    if (found == nullptr || found->meshes.empty())
        return {std::format("model {:#x} is not loaded", model)};
    const std::span<const Render::TextureSlot> textures = fauna.MeshTextures(Models::ModelId{model});
    std::vector<std::string> misplaced;
    for (std::size_t mesh = 0; mesh < found->meshes.size(); ++mesh)
    {
        const std::string& name = found->meshes[mesh].textureName;
        if (Data::Models::SkinSlotOf(name).has_value())
            continue;
        const Render::TextureSlot slot = textures[mesh];
        if (slots.NameOf(slot) != name || !client.Textures().Find(slot).has_value())
            misplaced.push_back(std::format("model {:#x} mesh {} wants {} and slot {:#x} holds {}", model, mesh, name,
                                            slot.value, slots.NameOf(slot)));
    }
    return misplaced;
}

// 0x4c41d4 → 0x61a560 → 0x616ec0: the world entry loads the map's object models and their textures (0x60d5f0) before
// the next packet, so NPCs that arrive in the same read take their slots after the objects'.
TEST_F(CharacterizationTest, NpcsThatArriveWithTheWorldEntryKeepTheirTextures)
{
    constexpr int WorldEntryFrame = 38;
    constexpr std::uint16_t SmithModel = 0x1ce;
    constexpr std::uint16_t ChaosGoblinModel = 0x1d8;
    // The smith (251) on (116, 141) and the Chaos Goblin (238) on (130, 121), both new.
    const auto client = PlayLoginToLorenciaWith({{WorldEntryFrame, "gs",
                                                  "c2 00 25 13 02 80 10 00 fb 00 00 00 00 74 8d 74 8d 30 00 00 00 "
                                                  "80 11 00 ee 00 00 00 00 82 79 82 79 30 00 00 00"}});
    ASSERT_NE(client, nullptr);
    EXPECT_EQ(MisplacedTextures(*client, SmithModel), std::vector<std::string>{});
    EXPECT_EQ(MisplacedTextures(*client, ChaosGoblinModel), std::vector<std::string>{});
}

// 0x4c4eab → 0x61a560: a map change loads them before the next packet too. Devias's objects take fewer slots than
// Lorencia's, so the way back is where Lorencia's would land on the NPCs'.
TEST_F(CharacterizationTest, NpcsThatArriveWithAMapChangeKeepTheirTextures)
{
    constexpr int ToDeviasFrame = 60;
    constexpr int BackToLorenciaFrame = 100;
    constexpr std::uint16_t SmithModel = 0x1ce;
    constexpr std::uint16_t ChaosGoblinModel = 0x1d8;
    const auto client = PlayLoginToLorenciaWith({{ToDeviasFrame, "gs-encrypted", "c1 08 1c 16 02 db 18 01"},
                                                 {BackToLorenciaFrame, "gs-encrypted", "c1 08 1c 11 00 85 7f 01"},
                                                 {BackToLorenciaFrame, "gs",
                                                  "c2 00 25 13 02 80 10 00 fb 00 00 00 00 74 8d 74 8d 30 00 00 00 "
                                                  "80 11 00 ee 00 00 00 00 82 79 82 79 30 00 00 00"}});
    ASSERT_NE(client, nullptr);
    EXPECT_EQ(MisplacedTextures(*client, SmithModel), std::vector<std::string>{});
    EXPECT_EQ(MisplacedTextures(*client, ChaosGoblinModel), std::vector<std::string>{});
}
} // namespace
} // namespace Client::Tests

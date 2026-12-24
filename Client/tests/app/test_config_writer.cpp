#include "App/ConfigWriter.h"

#include "App/Config.h"
#include "Platform/VSyncMode.h"

#include <gtest/gtest.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <ostream>
#include <random>
#include <string>
#include <string_view>
#include <system_error>

namespace Client::App
{
// gtest finds this by ADL: a failure or a listing reads "[Video] Width = "1024"" and not "120-byte object".
void PrintTo(const ConfigChange& change, std::ostream* out)
{
    *out << '[' << change.section << "] " << change.key << " = \"" << change.value << '"';
}
} // namespace Client::App

// Client::App::WriteConfigChanges: the file keeps every byte but the changed keys.
namespace
{
using Client::App::ConfigChange;
using Client::App::ParseConfig;
using Client::App::WriteConfigChanges;

// The name carries a random number: the tests run in parallel.
class TempFolder
{
public:
    TempFolder()
        : m_path(std::filesystem::temp_directory_path() / ("muret-writer-" + std::to_string(std::random_device{}())))
    {
        std::filesystem::create_directories(m_path);
    }
    ~TempFolder()
    {
        std::error_code error;
        std::filesystem::permissions(m_path, std::filesystem::perms::owner_all, std::filesystem::perm_options::add,
                                     error);
        std::filesystem::remove_all(m_path, error);
    }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    [[nodiscard]] const std::filesystem::path& Path() const
    {
        return m_path;
    }

    [[nodiscard]] std::filesystem::path File() const
    {
        return m_path / "config.ini";
    }

private:
    std::filesystem::path m_path;
};

void WriteText(const std::filesystem::path& file, std::string_view text)
{
    std::ofstream(file, std::ios::binary) << text;
}

std::string ReadText(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

TEST(ConfigWriter, ChangesOnlyTheNamedKey)
{
    const TempFolder folder;
    WriteText(folder.File(), "; the client\n"
                             "\n"
                             "[Server]\n"
                             "Host = 10.0.0.1   ; where\n"
                             "[Video]\n"
                             "Width=800\n"
                             "vsync   =   on   ; the swap\n"
                             "\n"
                             "[Audio]\n"
                             "SoundOnOff = 1\n");
    const std::array changes{ConfigChange{"video", "VSync", "off"}};

    ASSERT_TRUE(WriteConfigChanges(folder.File(), changes).HasValue());

    EXPECT_EQ(ReadText(folder.File()), "; the client\n"
                                       "\n"
                                       "[Server]\n"
                                       "Host = 10.0.0.1   ; where\n"
                                       "[Video]\n"
                                       "Width=800\n"
                                       "vsync   =   off   ; the swap\n"
                                       "\n"
                                       "[Audio]\n"
                                       "SoundOnOff = 1\n");
}

TEST(ConfigWriter, KeepsCrLfLineEndings)
{
    const TempFolder folder;
    WriteText(folder.File(), "\xEF\xBB\xBF[Video]\r\nWidth = 800\r\n\r\n[Audio]\r\nSoundOnOff = 1");
    const std::array changes{ConfigChange{"Video", "Width", "1024"}, ConfigChange{"Video", "Height", "768"},
                             ConfigChange{"Audio", "MusicOnOff", "0"}};

    ASSERT_TRUE(WriteConfigChanges(folder.File(), changes).HasValue());

    EXPECT_EQ(ReadText(folder.File()), "\xEF\xBB\xBF[Video]\r\nWidth = 1024\r\nHeight=768\r\n\r\n[Audio]\r\n"
                                       "SoundOnOff = 1\r\nMusicOnOff=0");
}

TEST(ConfigWriter, AddsAMissingKeyToItsSection)
{
    const TempFolder folder;
    WriteText(folder.File(), "[Video]\n; size\nWidth = 800\n\n; audio next\n[Audio]\nSoundOnOff = 1\n");
    const std::array changes{ConfigChange{"Video", "VSync", "adaptive"}};

    ASSERT_TRUE(WriteConfigChanges(folder.File(), changes).HasValue());

    EXPECT_EQ(ReadText(folder.File()),
              "[Video]\n; size\nWidth = 800\nVSync=adaptive\n\n; audio next\n[Audio]\nSoundOnOff = 1\n");
}

TEST(ConfigWriter, AddsAMissingSection)
{
    const TempFolder folder;
    WriteText(folder.File(), "[Video]\nWidth = 800\n");
    const std::array changes{ConfigChange{"Audio", "SoundOnOff", "0"}, ConfigChange{"Audio", "MusicOnOff", "0"}};

    ASSERT_TRUE(WriteConfigChanges(folder.File(), changes).HasValue());

    EXPECT_EQ(ReadText(folder.File()), "[Video]\nWidth = 800\n\n[Audio]\nSoundOnOff=0\nMusicOnOff=0\n");
}

TEST(ConfigWriter, CreatesAFileThatDoesNotExist)
{
    const TempFolder folder;
    const std::array changes{ConfigChange{"Video", "Width", "800"}};

    ASSERT_TRUE(WriteConfigChanges(folder.File(), changes).HasValue());

#ifdef _WIN32
    EXPECT_EQ(ReadText(folder.File()), "[Video]\r\nWidth=800\r\n");
#else
    EXPECT_EQ(ReadText(folder.File()), "[Video]\nWidth=800\n");
#endif
}

TEST(ConfigWriter, LeavesAUtf16FileAsItWas)
{
    const TempFolder folder;
    const std::string_view utf16("\xFF\xFE[\0V\0i\0d\0e\0o\0]\0\n\0", 18);
    WriteText(folder.File(), utf16);
    const std::array changes{ConfigChange{"Video", "Width", "800"}};

    const auto result = WriteConfigChanges(folder.File(), changes);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), "el archivo está en UTF-16: guardalo como UTF-8");
    EXPECT_EQ(ReadText(folder.File()), utf16);
    auto temporary = folder.File();
    temporary += ".tmp";
    EXPECT_FALSE(std::filesystem::exists(temporary));
}

TEST(ConfigWriter, TheResultReadsBackWithTheSameValues)
{
    const TempFolder folder;
    WriteText(folder.File(), "; settings\r\n[video]\r\nWIDTH = 800 ; px\r\nheight = 600\r\n[Login]\r\nID = old\r\n");
    const std::array changes{ConfigChange{"Video", "Width", "1280"}, ConfigChange{"VIDEO", "VSync", "off"},
                             ConfigChange{"Audio", "MusicOnOff", "0"}, ConfigChange{"login", "id", "new"}};

    ASSERT_TRUE(WriteConfigChanges(folder.File(), changes).HasValue());

    const auto parsed = ParseConfig(ReadText(folder.File()));
    ASSERT_TRUE(parsed.HasValue());
    EXPECT_EQ(parsed.Value().width, 1280);
    EXPECT_EQ(parsed.Value().height, 600);
    EXPECT_EQ(parsed.Value().vsync, Client::Platform::VSyncMode::Off);
    EXPECT_FALSE(parsed.Value().musicOnOff);
    EXPECT_EQ(parsed.Value().savedAccount, "new");
}

TEST(ConfigWriter, AFileThatCannotBeWrittenIsAnErrorAndStaysAsItWas)
{
    const TempFolder folder;
    const std::string original = "[Video]\nWidth = 800\n";
    WriteText(folder.File(), original);
    // A folder at the writer's temporary name (file + ".tmp") makes the temporary write fail on every system and
    // user; folder permissions do not stop Windows or root.
    auto temporary = folder.File();
    temporary += ".tmp";
    std::filesystem::create_directory(temporary);
    const std::array changes{ConfigChange{"Video", "Width", "1024"}};

    const auto result = WriteConfigChanges(folder.File(), changes);

    EXPECT_FALSE(result.HasValue());
    EXPECT_EQ(ReadText(folder.File()), original);
}

// A folder where the file should be is an error, not a read that throws.
TEST(ConfigWriter, AFolderInPlaceOfTheFileIsAnError)
{
    const TempFolder folder;
    std::filesystem::create_directory(folder.File());
    const std::array changes{ConfigChange{"Video", "Width", "1024"}};

    const auto result = WriteConfigChanges(folder.File(), changes);

    EXPECT_FALSE(result.HasValue());
    EXPECT_TRUE(std::filesystem::is_directory(folder.File()));
}

TEST(ConfigWriter, ASectionWrittenTwiceTakesTheKeyWhereItIs)
{
    const TempFolder folder;
    WriteText(folder.File(), "[Video]\nWidth = 800\n[Audio]\nMusicOnOff = 1\n[Video]\nVSync = adaptive\n");
    const std::array changes{ConfigChange{"Video", "VSync", "off"}};

    ASSERT_TRUE(WriteConfigChanges(folder.File(), changes).HasValue());

    EXPECT_EQ(ReadText(folder.File()), "[Video]\nWidth = 800\n[Audio]\nMusicOnOff = 1\n[Video]\nVSync = off\n");
    EXPECT_TRUE(ParseConfig(ReadText(folder.File())).HasValue());
}

TEST(ConfigWriter, AMissingKeyGoesToTheLastBlockOfASectionWrittenTwice)
{
    const TempFolder folder;
    WriteText(folder.File(), "[Video]\nWidth = 800\n[Audio]\nMusicOnOff = 1\n[Video]\nHeight = 600\n\n");
    const std::array changes{ConfigChange{"Video", "VSync", "off"}};

    ASSERT_TRUE(WriteConfigChanges(folder.File(), changes).HasValue());

    EXPECT_EQ(ReadText(folder.File()),
              "[Video]\nWidth = 800\n[Audio]\nMusicOnOff = 1\n[Video]\nHeight = 600\nVSync=off\n\n");
    EXPECT_TRUE(ParseConfig(ReadText(folder.File())).HasValue());
}

class ConfigWriterRefusal : public testing::TestWithParam<ConfigChange>
{
};

TEST_P(ConfigWriterRefusal, AChangeTheReaderWouldReadDifferentlyLeavesTheFileAsItWas)
{
    const TempFolder folder;
    const std::string original = "[Video]\nWidth = 800\n";
    WriteText(folder.File(), original);
    const std::array changes{GetParam()};

    EXPECT_FALSE(WriteConfigChanges(folder.File(), changes).HasValue());
    EXPECT_EQ(ReadText(folder.File()), original);
}

INSTANTIATE_TEST_SUITE_P(
    Cases, ConfigWriterRefusal,
    testing::Values(ConfigChange{"Video", "Width", ";1024"}, ConfigChange{"Video", "Width", "a ;b"},
                    ConfigChange{"Video", "Width", "a\t;b"}, ConfigChange{"Video", "Width", " 1024"},
                    ConfigChange{"Video", "Width", "1024 "}, ConfigChange{"Video", " Width", "1"},
                    ConfigChange{"Video", "Width ", "1"}, ConfigChange{" Video", "Width", "1"},
                    ConfigChange{"Video ", "Width", "1"}, ConfigChange{"Video", "[Width", "1"}),
    [](const testing::TestParamInfo<ConfigChange>& instance) { return std::to_string(instance.index); });
} // namespace

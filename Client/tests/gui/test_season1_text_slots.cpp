#include "Gui/GuiHost.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiModel.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "support/CodedLetters.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// More texts in a draw list than the GUI's cache has slots (over the world Task 2): as the ported drawing does, the
// first 256 are drawn with their own letters, the rest are not drawn, and the log says it once.
namespace Client::Gui
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
// Render::GuiTextTextureSlotCount.
constexpr std::size_t Slots = 256;
constexpr std::size_t Columns = 10;

std::string TextOf(std::size_t at)
{
    return std::format("t{:03}", at);
}

std::vector<std::string> TextsFrom(std::size_t first, std::size_t count)
{
    std::vector<std::string> texts;
    texts.reserve(count);
    for (std::size_t at = 0; at < count; ++at)
        texts.push_back(TextOf(first + at));
    return texts;
}

// `mode` is the mu-text's: "alpha", as season1's labels, draws through the cache of the straight letters, and none
// through the other one.
std::vector<GuiRecord> RecordsOf(const std::vector<std::string>& texts, const std::string& mode,
                                 const std::string& cache)
{
    std::vector<GuiRecord> records;
    records.reserve(texts.size());
    for (std::size_t at = 0; at < texts.size(); ++at)
    {
        records.push_back(GuiRecord{.fields = {{"texto", texts[at]},
                                               {"mode", mode},
                                               {"cache", cache},
                                               {"kind", std::string("blanco")},
                                               {"bold", false},
                                               {"left", static_cast<int>(10 + 60 * (at % Columns))},
                                               {"top", static_cast<int>(5 + 15 * (at / Columns))}}});
    }
    return records;
}

// A window of registros-de-texto.rml over its own list.
struct Labels
{
    Labels()
    {
        model.Bind("registros", &records, {"texto", "mode", "cache", "kind", "bold", "left", "top"});
    }

    void Show(const std::vector<std::string>& texts)
    {
        records = RecordsOf(texts, mode, cache);
        model.Changed("registros");
    }

    std::string mode = "alpha";
    // The mu-text's: "labels" for the cache of the labels over the world, none for the documents' own.
    std::string cache;
    std::vector<GuiRecord> records;
    GuiModel model{"registros"};
    WindowId window{};
};

class Season1TextSlotsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins,
                                                .fonts = Render::Frame::RasterizerFactory(Tests::CodedLettersFor)},
                                    Xga);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
    }

    void TearDown() override
    {
        m_host.reset();
    }

    void Open(Labels& labels)
    {
        const auto window = m_host->Open("registros-de-texto", labels.model);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        labels.window = window.Value();
    }

    void Draw(const Labels& labels)
    {
        m_host->Update();
        m_host->Render(labels.window, Render::ScreenLayout::For(Xga).Transform(Render::Canvas::Hud), m_list);
    }

    // What the list would draw now: each command's text, read from what its slot holds now.
    [[nodiscard]] std::vector<std::string> Drawn() const
    {
        std::vector<std::string> texts;
        for (const Render::GuiDrawCommand& command : m_list.Commands())
        {
            std::string text = "no texture";
            if (command.texture.has_value())
            {
                if (const auto loaded = m_store.Find(*command.texture); loaded.has_value())
                    text = Tests::DecodedText(loaded->texture);
            }
            texts.push_back(std::move(text));
        }
        return texts;
    }

    [[nodiscard]] std::ptrdiff_t Refusals() const
    {
        return std::ranges::count_if(m_sink.lines, [](const std::string& line)
                                     { return line.find("un texto no se dibuja") != std::string::npos; });
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    Labels m_first;
    Labels m_second;
    Render::GuiDrawList m_list;
    std::unique_ptr<GuiHost> m_host;
};

// The two caches of the letters, one for each of these.
class Season1TextSlotsModeTest : public Season1TextSlotsTest, public ::testing::WithParamInterface<const char*>
{
};

INSTANTIATE_TEST_SUITE_P(BothCaches, Season1TextSlotsModeTest, ::testing::Values("alpha", ""),
                         [](const auto& mode) { return *mode.param == '\0' ? "Premultiplied" : "Straight"; });

TEST_P(Season1TextSlotsModeTest, PastTheSlotsTheRestIsNotDrawn)
{
    m_first.mode = GetParam();
    Open(m_first);
    m_first.Show(TextsFrom(0, 300));

    Draw(m_first);

    EXPECT_EQ(Drawn(), TextsFrom(0, Slots));
    EXPECT_EQ(Refusals(), 1);
}

// The last window to close takes the caches with it, and what was already logged: the next one is a new scene's.
TEST_P(Season1TextSlotsModeTest, TheCachesMadeAgainKeepTheSlotsAndLogAgain)
{
    m_first.mode = GetParam();
    Open(m_first);
    m_first.Show(TextsFrom(0, 300));
    Draw(m_first);
    m_list.ClearCommands();
    m_host->Close(m_first.window);

    Open(m_first);
    Draw(m_first);

    EXPECT_EQ(Drawn(), TextsFrom(0, Slots));
    EXPECT_EQ(Refusals(), 2);
}

// The labels over the world have a cache of their own, as the ported names had one apart from the documents': a frame
// with them and another document's texts, more than 256 in all, uploads nothing again.
TEST_F(Season1TextSlotsTest, TheLabelsCacheIsApartFromTheOtherDocuments)
{
    m_first.cache = "labels";
    Open(m_first);
    Open(m_second);
    m_first.Show(TextsFrom(0, Slots));
    m_second.Show(TextsFrom(300, 60));
    const auto frame = [this]
    {
        m_list.ClearCommands();
        Draw(m_first);
        EXPECT_EQ(Drawn(), TextsFrom(0, Slots));
        m_list.ClearCommands();
        Draw(m_second);
        EXPECT_EQ(Drawn(), TextsFrom(300, 60));
    };
    frame();
    const int loads = m_store.loadCalls;

    frame();

    EXPECT_EQ(m_store.loadCalls, loads);
    EXPECT_EQ(Refusals(), 0);
}

// A window that draws two documents into one list (the options and their question): the second takes the slots that
// are left, and the first keeps its letters.
TEST_F(Season1TextSlotsTest, ASecondDocumentInTheSameListGetsOnlyTheSlotsThatAreLeft)
{
    Open(m_first);
    Open(m_second);
    m_first.Show(TextsFrom(0, 200));
    m_second.Show(TextsFrom(500, 200));

    Draw(m_first);
    Draw(m_second);

    std::vector<std::string> expected = TextsFrom(0, 200);
    const std::vector<std::string> left = TextsFrom(500, Slots - 200);
    expected.insert(expected.end(), left.begin(), left.end());
    EXPECT_EQ(Drawn(), expected);
    EXPECT_EQ(Refusals(), 1);
}

TEST_F(Season1TextSlotsTest, TheNextFrameDrawsAgain)
{
    Open(m_first);
    m_first.Show(TextsFrom(0, 300));
    Draw(m_first);
    m_list.ClearCommands();

    Draw(m_first);
    EXPECT_EQ(Drawn(), TextsFrom(0, Slots));
    m_list.ClearCommands();

    // Other names: the slots of the frame before are free to be taken again.
    m_first.Show(TextsFrom(500, 300));
    Draw(m_first);
    EXPECT_EQ(Drawn(), TextsFrom(500, Slots));
    EXPECT_EQ(Refusals(), 1);
}

// Most windows of the game flush after their document: the next one may take its slots.
TEST_F(Season1TextSlotsTest, TwoDocumentsInAFrameEachHaveTheSlots)
{
    Open(m_first);
    Open(m_second);
    m_first.Show(TextsFrom(0, 200));
    m_second.Show(TextsFrom(500, 200));

    Draw(m_first);
    EXPECT_EQ(Drawn(), TextsFrom(0, 200));
    m_list.ClearCommands();
    Draw(m_second);
    EXPECT_EQ(Drawn(), TextsFrom(500, 200));
    EXPECT_EQ(Refusals(), 0);
}
} // namespace
} // namespace Client::Gui

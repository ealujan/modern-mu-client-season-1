#include "Gui/GuiHost.h"

#include "Core/Environment.h"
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
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iostream>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What a data-for of records that all move costs a frame (over the world Task 2): registros-de-texto.rml, in season1's
// form, with 60 and 300 records, every left and top changed each frame, 600 frames, with no screen: the GPU's part is
// not in it, so each time is a lower bound. One row has 300 different names, past the cache's slots, and a second
// document of 60 texts after the flush, as the HUD's: then both rasterize their texts again in every frame. The medians
// of the fill (the records written), the update (the data model and the layout), the draw (the draw list) and the
// second document are printed, with the boxes uploaded per frame. It measures only with MU_MEASURE_CROWD=1: a time is
// not a result a test run may fail on.
namespace Client::Gui
{
namespace
{
constexpr const char* MeasureVariable = "MU_MEASURE_CROWD";
constexpr int Frames = 600;
constexpr Core::PixelSize FullHd{1920, 1080};
// Render::GuiStraightTextTextureSlotCount: the texts past it are not drawn.
constexpr std::size_t Slots = 256;

// The records of one measure: `count` of them over `names` different texts, and `others` texts in the second document.
struct Row
{
    std::size_t count = 0;
    std::size_t names = 0;
    std::size_t others = 0;
    // The mu-text's cache of the records: "labels" keeps them apart from the second document's.
    std::string_view cache{};
};

std::vector<GuiRecord> RecordsAt(std::string_view text, std::size_t count, std::size_t names, int frame,
                                 std::string_view cache)
{
    constexpr std::size_t Columns = 10;
    std::vector<GuiRecord> records;
    records.reserve(count);
    for (std::size_t at = 0; at < count; ++at)
    {
        // The kind and the font go with the name: a font of its own would be another text for the cache.
        const std::size_t name = at % names;
        records.push_back(GuiRecord{.fields = {{"texto", std::format("{} +{}", text, name)},
                                               {"mode", std::string("alpha")},
                                               {"cache", std::string(cache)},
                                               {"kind", std::string(name % 2 == 0 ? "blanco" : "dorado")},
                                               {"bold", name % 3 == 0},
                                               {"left", static_cast<int>(10 + 60 * (at % Columns)) + frame % 20},
                                               {"top", static_cast<int>(5 + 15 * (at / Columns)) + frame % 20}}});
    }
    return records;
}

// A window of registros-de-texto.rml over its own list.
struct Document
{
    Document()
    {
        model.Bind("registros", &records, {"texto", "mode", "cache", "kind", "bold", "left", "top"});
    }

    std::vector<GuiRecord> records;
    GuiModel model{"registros"};
    WindowId window{};
};

using Clock = std::chrono::steady_clock;

double Milliseconds(Clock::time_point from, Clock::time_point to)
{
    return std::chrono::duration<double, std::milli>(to - from).count();
}

double MedianOf(std::vector<double> values)
{
    std::ranges::sort(values);
    return values[values.size() / 2];
}

// The milliseconds of each frame's parts.
struct FrameParts
{
    std::vector<double> fill;
    std::vector<double> update;
    std::vector<double> draw;
    std::vector<double> second;
    std::vector<double> whole;
};

// The host and what it draws into. It lives no longer than the documents it opens.
struct Bench
{
    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Warning};
    Tests::FakeClock clock;
    Tests::FakeTextureStore store;
    FolderSkinFiles skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    Render::GuiDrawList list;
    std::unique_ptr<GuiHost> host;
    Render::CanvasTransform canvas = Render::ScreenLayout::For(FullHd).Transform(Render::Canvas::Hud);

    void Open(Document& document)
    {
        const auto window = host->Open("registros-de-texto", document.model);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        document.window = window.Value();
    }

    // The document drawn into the emptied list, as after a flush.
    void DrawAlone(const Document& document, std::size_t expected)
    {
        list.ClearCommands();
        host->Render(document.window, canvas, list);
        ASSERT_EQ(list.Commands().size(), expected);
    }
};

void Frame(Bench& bench, Document& names, const Document& hud, const Row& row, int frame, FrameParts& parts)
{
    const Clock::time_point began = Clock::now();
    names.records = RecordsAt("Jewel of Bless", row.count, row.names, frame, row.cache);
    names.model.Changed("registros");
    const Clock::time_point filled = Clock::now();
    bench.host->Update(names.window);
    const Clock::time_point updated = Clock::now();
    bench.DrawAlone(names, row.names > Slots ? Slots : row.count);
    const Clock::time_point drawn = Clock::now();
    if (row.others > 0)
    {
        bench.host->Update(hud.window);
        bench.DrawAlone(hud, row.others);
    }
    const Clock::time_point ended = Clock::now();
    parts.fill.push_back(Milliseconds(began, filled));
    parts.update.push_back(Milliseconds(filled, updated));
    parts.draw.push_back(Milliseconds(updated, drawn));
    parts.second.push_back(Milliseconds(drawn, ended));
    parts.whole.push_back(Milliseconds(began, ended));
}

void Measure(const Row& row)
{
    Bench bench;
    Document names;
    Document hud;
    auto created = GuiHost::Create(GuiServices{.textures = bench.store,
                                               .clock = bench.clock,
                                               .log = bench.log,
                                               .dataRoot = Tests::RepoDataDir(),
                                               .skins = bench.skins,
                                               .fonts = Render::Frame::RasterizerFactory(Tests::CodedLettersFor)},
                                   FullHd);
    ASSERT_TRUE(created.HasValue()) << created.Error();
    bench.host = std::move(created).Value();
    bench.Open(names);
    bench.Open(hud);
    hud.records = RecordsAt("HUD", row.others, Slots, 0, "");
    hud.model.Changed("registros");

    FrameParts parts;
    // Frame 0 opens the letters and is not counted.
    Frame(bench, names, hud, row, 0, parts);
    parts = {};
    const int loadsBefore = bench.store.loadCalls;
    for (int frame = 1; frame <= Frames; ++frame)
        Frame(bench, names, hud, row, frame, parts);
    std::cout << std::format("records={} names={} others={} cache={} frames={} median_ms: fill={:.3f} update={:.3f} "
                             "draw={:.3f} second={:.3f} whole={:.3f} uploads_per_frame={:.1f}\n",
                             row.count, row.names, row.others, row.cache, Frames, MedianOf(parts.fill),
                             MedianOf(parts.update), MedianOf(parts.draw), MedianOf(parts.second),
                             MedianOf(parts.whole), static_cast<double>(bench.store.loadCalls - loadsBefore) / Frames);
    bench.host.reset();
}

TEST(RecordCostTest, RecordsThatMoveCostThis)
{
    const std::optional<std::string> asked = Core::ReadEnvironmentVariable(MeasureVariable);
    if (!asked.has_value() || *asked != "1")
        GTEST_SKIP() << "set " << MeasureVariable << "=1 to measure what moving records cost";
    for (const Row row :
         {Row{60, 200, 0}, Row{300, 200, 0}, Row{300, 300, 0}, Row{300, 300, 60}, Row{300, 300, 60, "labels"}})
        Measure(row);
}
} // namespace
} // namespace Client::Gui

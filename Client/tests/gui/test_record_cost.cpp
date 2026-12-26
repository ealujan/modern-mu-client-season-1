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
#include <utility>
#include <vector>

// What a data-for of records that all move costs a frame (over the world Task 2): registros-de-texto.rml with 60 and
// 300 records, every left and top changed each frame, 600 frames, with no screen (the GPU's part is not in it). The
// medians of the fill (the records written), the update (the data model and the layout) and the draw (the draw list)
// are printed. It measures only with MU_MEASURE_CROWD=1: a time is not a result a test run may fail on.
namespace Client::Gui
{
namespace
{
constexpr const char* MeasureVariable = "MU_MEASURE_CROWD";
constexpr int Frames = 600;
constexpr Core::PixelSize FullHd{1920, 1080};
// Fewer names than the text cache has slots, so that every record is drawn.
constexpr std::size_t Names = 200;

std::vector<GuiRecord> RecordsAt(std::size_t count, int frame)
{
    constexpr std::size_t Columns = 10;
    std::vector<GuiRecord> records;
    records.reserve(count);
    for (std::size_t at = 0; at < count; ++at)
    {
        records.push_back(GuiRecord{.fields = {{"texto", std::format("Jewel of Bless +{}", at % Names)},
                                               {"left", static_cast<int>(10 + 60 * (at % Columns)) + frame % 20},
                                               {"top", static_cast<int>(5 + 15 * (at / Columns)) + frame % 20}}});
    }
    return records;
}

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
    std::vector<double> whole;
};

void Measure(std::size_t count)
{
    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Warning};
    Tests::FakeClock clock;
    Tests::FakeTextureStore store;
    const FolderSkinFiles skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    std::vector<GuiRecord> records;
    GuiModel model{"registros"};
    model.Bind("registros", &records, {"texto", "left", "top"});
    Render::GuiDrawList list;
    auto created = GuiHost::Create(GuiServices{.textures = store,
                                               .clock = clock,
                                               .log = log,
                                               .dataRoot = Tests::RepoDataDir(),
                                               .skins = skins,
                                               .fonts = Render::Frame::RasterizerFactory(Tests::CodedLettersFor)},
                                   FullHd);
    ASSERT_TRUE(created.HasValue()) << created.Error();
    const std::unique_ptr<GuiHost> host = std::move(created).Value();
    const auto window = host->Open("registros-de-texto", model);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    const Render::CanvasTransform canvas = Render::ScreenLayout::For(FullHd).Transform(Render::Canvas::Hud);

    FrameParts parts;
    // Frame 0 opens the letters and is not counted.
    for (int frame = 0; frame <= Frames; ++frame)
    {
        list.ClearCommands();
        const Clock::time_point began = Clock::now();
        records = RecordsAt(count, frame);
        model.Changed("registros");
        const Clock::time_point filled = Clock::now();
        host->Update(window.Value());
        const Clock::time_point updated = Clock::now();
        host->Render(window.Value(), canvas, list);
        const Clock::time_point drawn = Clock::now();
        ASSERT_EQ(list.Commands().size(), count);
        if (frame == 0)
            continue;
        parts.fill.push_back(Milliseconds(began, filled));
        parts.update.push_back(Milliseconds(filled, updated));
        parts.draw.push_back(Milliseconds(updated, drawn));
        parts.whole.push_back(Milliseconds(began, drawn));
    }
    std::cout << std::format("records={} frames={} median_ms: fill={:.3f} update={:.3f} draw={:.3f} whole={:.3f}\n",
                             count, Frames, MedianOf(parts.fill), MedianOf(parts.update), MedianOf(parts.draw),
                             MedianOf(parts.whole));
}

TEST(RecordCostTest, RecordsThatMoveCostThis)
{
    const std::optional<std::string> asked = Core::ReadEnvironmentVariable(MeasureVariable);
    if (!asked.has_value() || *asked != "1")
        GTEST_SKIP() << "set " << MeasureVariable << "=1 to measure what moving records cost";
    for (const std::size_t count : {std::size_t{60}, std::size_t{300}})
        Measure(count);
}
} // namespace
} // namespace Client::Gui

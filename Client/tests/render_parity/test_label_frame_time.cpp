#include "Core/Environment.h"
#include "Core/PixelSize.h"
#include "Gui/BubbleWindows.h"
#include "Gui/WorldLabelWindows.h"
#include "Chat/BubblesView.h"
#include "Chat/ChatRuntime.h"
#include "Core/Windows1252BestFit.h"
#include "Hud/GameHover.h"
#include "Hud/WorldLabelsDrawing.h"
#include "Hud/WorldLabelsView.h"
#include "Kernel/WorldState.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "Tables/ItemCode.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "support/GoldenDir.h"
#include "support/GuiPieces.h"
#include "support/HudNoticeScenes.h"
#include "support/ParityPictures.h"
#include "support/SkinDocuments.h"
#include "support/TemporaryFolder.h"
#include "support/WorldLabelScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iostream>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// What the floor items' names cost with Alt (over the world Task 4's gate): the HUD of a small crowd (12 players saying
// two lines and 8 shop signs, with season1's bubbles and signs) and then stage 2 with N named items, all moving each
// frame, at 1920 x 1080 on OpenGL and on SDL GPU. 600 pairs of frames, one drawing the names as ported and the next
// with season1's documents. With the documents, the medians of the whole frame and of the names' CPU part (the hover,
// the show, the draw and the flush, without Present) stay within 1.0 ms of the ported ones with 60 names and within 3.0
// ms with 300; data/world-labels/crowd.txt keeps what they cost. It measures only with MU_MEASURE_CROWD=1: a time is
// not a result a test run may fail on.
namespace Client::Tests
{
namespace
{
constexpr const char* MeasureVariable = "MU_MEASURE_CROWD";
constexpr int Pairs = 600;
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr auto FrameClock = std::chrono::milliseconds{40};

enum class Backend
{
    OpenGl,
    SdlGpu,
};

using Clock = std::chrono::steady_clock;

double Milliseconds(Clock::time_point from, Clock::time_point to)
{
    return std::chrono::duration<double, std::milli>(to - from).count();
}

double ShareOf(std::vector<double> values, double share)
{
    std::ranges::sort(values);
    return values[std::min(values.size() - 1, static_cast<std::size_t>(share * static_cast<double>(values.size())))];
}

// The frames of one drawing of the names.
struct Times
{
    std::vector<double> whole;
    std::vector<double> cpu;
};

// The ports the game scene sets for the heads: each view shown, drawn on the batch's canvas and flushed at its point.
PersonalShop::ShopSignsPorts SetHeadPorts(HudScene& crowd, GameGui::BubbleWindows& windows,
                                          Render::Frame::SceneCanvas& canvas)
{
    const auto flush = [&canvas]
    {
        if (canvas.gui.Commands().empty())
            return;
        canvas.flushSprites();
        canvas.flushGui();
    };
    crowd.world.States().chat.bubblePorts.show = [&windows, &canvas, flush](const Chat::BubblesView& view)
    {
        const Render::CanvasTransform on = canvas.sprites.ActiveCanvas();
        windows.ShowTheBubbles(view, on);
        windows.DrawTheBubbles(on, canvas.gui);
        flush();
    };
    PersonalShop::ShopSignsPorts signs;
    signs.show = [&windows, &canvas, flush](const PersonalShop::ShopSignsView& view)
    {
        const Render::CanvasTransform on = canvas.sprites.ActiveCanvas();
        windows.ShowTheSigns(view, canvas.sprites.CurrentColor(), canvas.sprites.Blend(), on);
        windows.DrawTheSigns(on, canvas.gui);
        flush();
    };
    return signs;
}

// As Scenes::WorldLabelPortsOf, which the game library does not export, for the names alone.
Hud::WorldLabelPorts DocumentPorts(GameGui::WorldLabelWindows& windows, Render::Frame::SceneCanvas& canvas)
{
    return {.showTheNames = [&windows, &canvas](const Hud::WorldNamesView& view)
            {
                const Render::CanvasTransform on =
                    Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Projected);
                windows.ShowTheNames(view, on);
                canvas.flushSprites();
                windows.Draw(GameGui::WorldLabelLayer::Names, on, canvas.gui);
                canvas.flushGui();
            }};
}

// `count` items on the floor: one in ten of another colour, the rest zen piles of different amounts.
void DropTheNames(HudScene& crowd, int count)
{
    std::vector<DroppedItem> items;
    for (int at = 0; at < count; ++at)
    {
        DroppedItem item{.item = static_cast<std::uint16_t>(Tables::Word(Tables::ItemCodes::Zen)),
                         .zen = 1000u + static_cast<std::uint32_t>(at),
                         .x = 8 + (at % 10) * 16,
                         .y = 4 + (at / 10) * 4};
        if (at % 10 == 9)
        {
            const int kind = at / 10;
            const auto sword = Tables::Word(Tables::ItemCodeOf(Tables::ItemGroup::Swords, 0));
            const std::array<DroppedItem, 6> others{{
                {.item = Tables::Word(Tables::ItemCodes::JewelOfBless), .x = item.x, .y = item.y},
                {.item = Tables::Word(Tables::ItemCodes::AbsoluteWeaponOfArchangel), .x = item.x, .y = item.y},
                {.item = sword, .x = item.x, .y = item.y, .excellent = 1},
                {.item = sword, .x = item.x, .y = item.y},
                {.item = sword, .level = 3, .x = item.x, .y = item.y},
                {.item = sword, .level = 7, .x = item.x, .y = item.y},
            }};
            item = others[static_cast<std::size_t>(kind) % others.size()];
        }
        items.push_back(item);
    }
    HudWorld world = crowd.AsWorld();
    DropFloorItems(world, items);
}

// The items' places on the screen, in reference units, one unit to a side on the frames of an odd `frame`.
void PlaceTheNames(HudScene& crowd, int count, int frame)
{
    auto& items = crowd.world.DrawTail().floorItems;
    for (int at = 0; at < count; ++at)
    {
        items[static_cast<std::size_t>(at)].screenX = static_cast<std::int16_t>(40 + 60 * (at % 10) + frame % 2);
        items[static_cast<std::size_t>(at)].screenY = static_cast<std::int16_t>(30 + 14 * (at / 10));
    }
}

// The game's stage 2 with Alt, drawn through `ports` on the Projected canvas.
void DrawTheNames(HudScene& crowd, Render::Frame::SceneCanvas& canvas, const Hud::WorldLabelPorts& ports)
{
    Ui::GameHudContext context = crowd.Context();
    Kernel::WorldState& world = crowd.world;
    context.sprites.SetCanvas(Render::ScreenLayout::For(crowd.screen).Transform(Render::Canvas::Projected));
    canvas.sprites.SetCanvas(Render::ScreenLayout::For(crowd.screen).Transform(Render::Canvas::Projected));
    Ui::GameHudContext names = context;
    names.setOptions = &crowd.data.itemSets->options;
    names.setTypes = &crowd.data.itemSets->types;
    Hud::GameHoverContext hover{.world = world,
                                .chat = world.States().chat,
                                .tail = world.DrawTail(),
                                .random = crowd.random,
                                .targets = world.SelectedTargets(),
                                .hud = world.Hud(),
                                .altLatch = world.GameUi().keyLatches[Ui::AltVirtualKey],
                                .altNames = world.GameUi().altNames,
                                .altDown = true,
                                .sprites = canvas.sprites,
                                .text = canvas.text,
                                .texts = &*crowd.data.text,
                                .names = &names};
    const auto drawn = Hud::ShowTheHover(hover, &ports);
    EXPECT_TRUE(drawn.HasValue()) << (drawn.HasValue() ? "" : drawn.Error());
}

struct Measured
{
    Times ported;
    Times documents;
    // What the ported side pays to turn the view's texts back into bytes, which the drawing did not before the split.
    double turnBackMs = 0.0;
};

// The median time of turning `count` names of 17 letters back into bytes, as Hud/WorldLabelsDrawing does each frame.
double TurnBackMilliseconds(int count)
{
    const std::string name = "Zen 1000000 (+15)";
    std::vector<double> times;
    std::size_t letters = 0;
    for (int frame = 0; frame < Pairs; ++frame)
    {
        const Clock::time_point from = Clock::now();
        for (int at = 0; at < count; ++at)
            letters += Core::EncodeWindows1252Xp(name).value_or(std::string()).size();
        times.push_back(Milliseconds(from, Clock::now()));
    }
    EXPECT_EQ(letters, name.size() * static_cast<std::size_t>(count) * static_cast<std::size_t>(Pairs));
    return ShareOf(times, 0.5);
}

std::optional<Measured> MeasureOn(ParityTargets& targets, Backend backend, int count, const Tables::GameData& data,
                                  const Render::Frame::RasterizerFactory& letters)
{
    Render::Frame::IFrameTarget& target = backend == Backend::OpenGl ? targets.OpenGlFrame() : targets.SdlGpuFrame();
    const std::unique_ptr<HudScene> crowd = CrowdScene(12, 8, data, FullHd);
    DropTheNames(*crowd, count);
    SkinDocuments documents(crowd->screen, letters);
    const std::unique_ptr<GameGui::BubbleWindows> heads = documents.OpenWindows<GameGui::BubbleWindows>();
    const std::unique_ptr<GameGui::WorldLabelWindows> labels = documents.OpenWindows<GameGui::WorldLabelWindows>();
    if (heads == nullptr || labels == nullptr)
        return std::nullopt;
    Measured measured;
    std::size_t uploaded = 0;
    // Pair 0 makes the letters' textures and is not counted.
    for (int pair = 0; pair <= Pairs; ++pair)
    {
        PlaceTheNames(*crowd, count, pair);
        for (const bool fromDocuments : {false, true})
        {
            const Clock::time_point began = Clock::now();
            Render::Frame::SceneCanvas& canvas = target.BeginFrame(FrameClock);
            crowd->shopSigns = SetHeadPorts(*crowd, *heads, canvas);
            DrawTheCrowdInto(*crowd, canvas.sprites, canvas.text);
            canvas.flushSprites();
            const Hud::WorldLabelPorts ports =
                fromDocuments ? DocumentPorts(*labels, canvas) : Hud::PortedWorldLabels(canvas.sprites, canvas.text);
            const Clock::time_point names = Clock::now();
            DrawTheNames(*crowd, canvas, ports);
            canvas.flushSprites();
            const Clock::time_point drawn = Clock::now();
            canvas.flushModels();
            target.Present();
            const Clock::time_point ended = Clock::now();
            if (pair == 0)
                continue;
            Times& times = fromDocuments ? measured.documents : measured.ported;
            times.whole.push_back(Milliseconds(began, ended));
            times.cpu.push_back(Milliseconds(names, drawn));
        }
        if (pair == 0)
        {
            uploaded = documents.store.loaded.size();
            EXPECT_TRUE(targets.Load(UploadedTo(documents.store)).HasValue());
        }
    }
    measured.turnBackMs = TurnBackMilliseconds(count);
    crowd->world.States().chat.bubblePorts = {};
    crowd->shopSigns = {};
    EXPECT_EQ(documents.store.loaded.size(), uploaded) << "the letters are made in the first frames";
    return measured;
}

class LabelFrameTimeTest : public testing::TestWithParam<std::tuple<Backend, int>>
{
};

TEST_P(LabelFrameTimeTest, TheNamesCostWhatTheGateAllows)
{
    const std::optional<std::string> asked = Core::ReadEnvironmentVariable(MeasureVariable);
    if (!asked.has_value() || *asked != "1")
        GTEST_SKIP() << "set " << MeasureVariable << "=1 to measure the floor's names";
    const auto [backend, count] = GetParam();
    auto loaded = Tables::LoadGameData(GoldenDir());
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const Tables::GameData data = std::move(loaded).Value();
    TemporaryFolder folder{"label-frame-time"};
    const Render::Frame::RasterizerFactory letters = TinyFonts(folder.Path());
    ParityTargets targets(FullHd);
    targets.Open(letters);
    if (IsSkipped() || HasFatalFailure())
        return;
    ASSERT_TRUE(targets.Load({}).HasValue());
    const std::optional<Measured> measured = MeasureOn(targets, backend, count, data, letters);
    targets.Close();
    ASSERT_TRUE(measured.has_value());
    const auto& [ported, documents, turnBack] = *measured;
    const auto half = static_cast<std::ptrdiff_t>(ported.whole.size() / 2);
    const std::vector<double> firstHalf(ported.whole.begin(), ported.whole.begin() + half);
    const std::vector<double> secondHalf(ported.whole.begin() + half, ported.whole.end());
    const auto line = [](std::string_view which, const Times& times)
    {
        return std::format("{} frame_median_ms={:.3f} frame_p95_ms={:.3f} cpu_median_ms={:.3f}", which,
                           ShareOf(times.whole, 0.5), ShareOf(times.whole, 0.95), ShareOf(times.cpu, 0.5));
    };
    const std::string_view name = backend == Backend::OpenGl ? "opengl" : "gpu";
    std::cout << std::format("{} names={} {}\n", name, count, line("ported", ported))
              << std::format("{} names={} {}\n", name, count, line("documents", documents))
              << std::format("{} names={} ported_halves_apart_ms={:.3f}\n", name, count,
                             std::abs(ShareOf(firstHalf, 0.5) - ShareOf(secondHalf, 0.5)));
    const double allowed = count <= 60 ? 1.0 : 3.0;
    const double cpu = ShareOf(documents.cpu, 0.5) - (ShareOf(ported.cpu, 0.5) - turnBack);
    const double whole = ShareOf(documents.whole, 0.5) - ShareOf(ported.whole, 0.5);
    const double noise = std::abs(ShareOf(firstHalf, 0.5) - ShareOf(secondHalf, 0.5));
    std::cout << std::format("{} names={} turn_back_ms={:.3f} frame_diff_ms={:.3f} cpu_diff_ms={:.3f}\n", name, count,
                             turnBack, whole, cpu);
    EXPECT_LE(cpu, allowed) << "the CPU part";
    // A whole frame's difference under the run's own noise says nothing: the CPU's median decides.
    if (std::abs(whole) > noise)
    {
        EXPECT_LE(whole, allowed) << "the whole frame";
    }
}

INSTANTIATE_TEST_SUITE_P(Names, LabelFrameTimeTest,
                         ::testing::Combine(::testing::Values(Backend::OpenGl, Backend::SdlGpu),
                                            ::testing::Values(60, 300)),
                         [](const auto& row)
                         {
                             return std::format("{}{}", std::get<0>(row.param) == Backend::OpenGl ? "OpenGl" : "SdlGpu",
                                                std::get<1>(row.param));
                         });
} // namespace
} // namespace Client::Tests

#include "Gui/TooltipWindows.h"

#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Tooltips/TooltipBox.h"
#include "Ui/TooltipView.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"
#include "support/TooltipDocuments.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The tooltips' season1 documents against the recorded ported box (data/tooltips/box-quads.txt), their words, their
// models and their wiring of kinds to colours (tooltips Task 6).
namespace Client::GameGui
{
namespace
{
using Tests::DrawnVertex;
using Tests::RecordedCase;
using Tests::TooltipHost;
using Tests::TooltipScene;
using Tests::TooltipState;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize Hd900{1600, 900};
constexpr Core::PixelSize FullHd{1920, 1080};

std::vector<RecordedCase> RecordedBoxes()
{
    return Tests::ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / "box-quads.txt");
}

TooltipState StateNamed(std::string_view name)
{
    for (TooltipState& state : Tests::BoxStates())
    {
        if (state.name == name)
            return state;
    }
    ADD_FAILURE() << name;
    return {};
}

// What today's box draws into the sprites for `state`: the ported side.
std::vector<DrawnVertex> Ported(const TooltipState& state, Core::PixelSize screen)
{
    return Tests::DrawnTooltip(state, screen).quads.vertices;
}

TEST(Season1TooltipsTest, EachDocumentDrawsTheRecordedBoxes)
{
    const std::vector<RecordedCase> recorded = RecordedBoxes();
    const std::vector<TooltipState> states = Tests::BoxStates();
    ASSERT_EQ(recorded.size(), states.size() * Tests::TooltipScreens.size());
    for (const Core::PixelSize screen : Tests::TooltipScreens)
    {
        TooltipHost host(screen);
        ASSERT_NE(host.windows, nullptr);
        for (const TooltipState& state : states)
        {
            const auto box = std::ranges::find_if(recorded, [&](const RecordedCase& one)
                                                  { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(box, recorded.end()) << state.name;
            for (const TooltipDocument document : Tests::AllTooltipDocuments)
            {
                SCOPED_TRACE(std::format("{} at {} on {}", state.name, screen.width,
                                         TooltipDocuments.at(static_cast<std::size_t>(document))));
                Tests::ExpectTheSameVertices(
                    Tests::DrawnByTheDocuments(host, state, screen, Tests::PutTheBoxOf(Tests::SourceOn(document))),
                    box->vertices);
            }
        }
        Tests::ExpectNoWarning(host.documents.sink);
    }
}

// The floats of 0x5af368 for each kind, and its backgrounds, which are in the text's pixels: the whole drawing is
// today's.
TEST(Season1TooltipsTest, EachKindHasItsColours)
{
    struct Colour
    {
        std::string_view word;
        std::array<float, 3> rgb;
    };
    constexpr std::array<float, 3> White{1.0f, 1.0f, 1.0f};
    constexpr std::array<Colour, 11> Colours{{{"normal", White},
                                              {"opcion", {0.5f, 0.7f, 1.0f}},
                                              {"falta", {1.0f, 0.2f, 0.1f}},
                                              {"dorado", {1.0f, 0.8f, 0.1f}},
                                              {"excelente", {0.1f, 1.0f, 0.5f}},
                                              {"aviso", White},
                                              {"arcangel", {1.0f, 0.1f, 1.0f}},
                                              {"nota", White},
                                              {"tu-fila", White},
                                              {"conjunto", White},
                                              {"apagado", {0.4f, 0.4f, 0.4f}}}};
    TooltipHost host(FullHd);
    ASSERT_NE(host.windows, nullptr);
    for (std::size_t kind = 0; kind < Colours.size(); ++kind)
    {
        SCOPED_TRACE(Colours[kind].word);
        EXPECT_EQ(WordOf(static_cast<Ui::TooltipKind>(kind)), Colours[kind].word);
        TooltipState state = Tests::BoxState("kind",
                                             [kind](TooltipScene& scene)
                                             {
                                                 Tests::PutLines(scene, {{"a line", static_cast<std::int32_t>(kind)}});
                                                 scene.box.framed = false;
                                             });
        const std::vector<DrawnVertex> drawn =
            Tests::DrawnByTheDocuments(host, state, FullHd, Tests::PutTheBoxOf(Ui::TooltipSource::Item));
        ASSERT_FALSE(drawn.empty());
        for (std::size_t channel = 0; channel < 3; ++channel)
            EXPECT_EQ(drawn.front().color[channel], std::bit_cast<std::uint32_t>(Colours[kind].rgb[channel]));
        Tests::ExpectTheSameVertices(drawn, Ported(state, FullHd));
    }
}

TEST(Season1TooltipsTest, EverySourceHasItsDocument)
{
    using enum Ui::TooltipSource;
    struct Source
    {
        Ui::TooltipSource source;
        std::string_view word;
        TooltipDocument document;
    };
    constexpr std::array<Source, 11> Sources{{{Item, "objeto", TooltipDocument::Item},
                                              {Repair, "reparar", TooltipDocument::Item},
                                              {Pet, "mascota", TooltipDocument::Item},
                                              {Ui::TooltipSource::Skill, "habilidad", TooltipDocument::Skill},
                                              {Order, "orden", TooltipDocument::Skill},
                                              {Status, "estado", TooltipDocument::Skill},
                                              {SetWindow, "conjunto", TooltipDocument::Set},
                                              {SetLabel, "cartel", TooltipDocument::Set},
                                              {FunctionHelp, "teclas", TooltipDocument::Helps},
                                              {ItemHelp, "ayuda-objeto", TooltipDocument::Helps},
                                              {Portrait, "retrato", TooltipDocument::Helps}}};
    for (const Source& one : Sources)
    {
        EXPECT_EQ(WordOf(one.source), one.word);
        EXPECT_EQ(DocumentOf(one.source), one.document) << one.word;
    }
}

Ui::TooltipLineView LineAt(std::string text, std::int32_t left, std::int32_t top)
{
    return {.text = std::move(text), .left = left, .top = top, .firstColumn = 0, .columns = 80};
}

Ui::TooltipView ViewAt(std::int32_t left, std::int32_t top)
{
    return {.source = Ui::TooltipSource::FunctionHelp,
            .left = left,
            .top = top,
            .width = 90.25f,
            .height = 40.5f,
            .lines = {LineAt("a line", left + 1, top)}};
}

// The repository's skins, and the GUI tests' own (gui/data/skins: movida) for what they lack.
class WithTestSkins final : public Gui::ISkinFiles
{
public:
    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        std::optional<std::string> text = m_repository.Read(path);
        return text.has_value() ? text : m_tests.Read(path);
    }
    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        const std::optional<std::int64_t> stamp = m_repository.Stamp(path);
        return stamp.has_value() ? stamp : m_tests.Stamp(path);
    }
    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_repository.HasFolder(path) || m_tests.HasFolder(path);
    }

private:
    Gui::FolderSkinFiles m_repository{Tests::RepoDataDir().parent_path() / "Interface"};
    Gui::FolderSkinFiles m_tests{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
};

// The vertices of `view` drawn by today's drawing from the view, on `canvas`.
std::vector<DrawnVertex> PortedView(const Ui::TooltipView& view, Render::Canvas canvas, Core::PixelSize screen)
{
    const TooltipState state{.name = "view",
                             .sameAs = {},
                             .prepare = [canvas](TooltipScene& scene) { scene.canvas = canvas; },
                             .draw = [&view](TooltipScene& scene) { Tooltips::ShowTheTooltip(scene.context, view); }};
    return Ported(state, screen);
}

// The cells are drawn after the lines and with the alpha test, though the frame before the lines turned it off.
TEST(Season1TooltipsTest, TheCellsComeAfterTheLinesWithTheAlphaTest)
{
    TooltipHost host(FullHd);
    ASSERT_NE(host.windows, nullptr);
    Ui::TooltipView view = ViewAt(10, 10);
    view.cells = {LineAt("a cell", 120, 10), LineAt("another", 120, 30)};
    const Render::CanvasTransform hud = Tests::HudOf(FullHd);
    ASSERT_TRUE(host.windows->Show(view, hud));
    host.windows->Draw(view.source, hud, host.documents.list);
    const std::vector<DrawnVertex> drawn = Tests::TooltipVertices(host.documents.list, host.documents.store);
    constexpr std::size_t Quad = 6;
    constexpr std::size_t CellQuads = 2;
    ASSERT_GT(drawn.size(), CellQuads * Quad);
    for (std::size_t i = drawn.size() - CellQuads * Quad; i < drawn.size(); ++i)
        EXPECT_EQ(drawn[i].blend, Render::GuiBlend::Alpha) << i;
    EXPECT_EQ(drawn[drawn.size() - CellQuads * Quad - 1].blend, Render::GuiBlend::AlphaNoTest);
}

TEST(Season1TooltipsTest, AnUnchangedTooltipMarksNothing)
{
    TooltipModel model(TooltipDocument::Helps);
    Ui::TooltipView view = ViewAt(10, 10);
    view.cells = {LineAt("a cell", 120, 10)};
    model.Fill(view);
    EXPECT_FALSE(model.Model().TakeChanged().empty());
    model.Fill(view);
    EXPECT_TRUE(model.Model().TakeChanged().empty());
}

TEST(Season1TooltipsTest, TheSameDocumentServesTwoTooltipsInAFrame)
{
    // Wide, so that the two canvases are apart.
    constexpr Core::PixelSize Wide{2560, 1080};
    TooltipHost host(Wide);
    ASSERT_NE(host.windows, nullptr);
    const std::array<std::pair<Ui::TooltipView, Render::Canvas>, 2> boxes{
        {{ViewAt(10, 10), Render::Canvas::Hud}, {ViewAt(200, 100), Render::Canvas::LeftTop}}};
    // Each box is read and flushed before the next one, as the port does: the document's meshes are the last shown.
    std::vector<DrawnVertex> drawn;
    std::vector<DrawnVertex> ported;
    for (const auto& [view, canvas] : boxes)
    {
        const Render::CanvasTransform on = Render::ScreenLayout::For(Wide).Transform(canvas);
        ASSERT_TRUE(host.windows->Show(view, on));
        host.documents.list.ClearCommands();
        host.windows->Draw(view.source, on, host.documents.list);
        const std::vector<DrawnVertex> shown = Tests::TooltipVertices(host.documents.list, host.documents.store);
        drawn.insert(drawn.end(), shown.begin(), shown.end());
        const std::vector<DrawnVertex> one = PortedView(view, canvas, Wide);
        ported.insert(ported.end(), one.begin(), one.end());
    }
    Tests::ExpectTheSameVertices(drawn, ported);
}

// The lines' columns are the area's pixels: after a resize or another interface size, the view is the new frame's and
// so is the drawing.
TEST(Season1TooltipsTest, TheBoxFollowsAResizeAndAnInterfaceSize)
{
    TooltipHost host(Xga);
    ASSERT_NE(host.windows, nullptr);
    const TooltipState state = StateNamed("centro");
    const auto expectAt = [&](Core::PixelSize screen, int percent)
    {
        SCOPED_TRACE(std::format("{} at {} %", screen.width, percent));
        TooltipState sized = state;
        sized.prepare = [&state, percent](TooltipScene& scene)
        {
            state.prepare(scene);
            scene.interfacePercent = percent;
        };
        const Tests::ScopedInterfaceScale scale(percent);
        host.documents.host->Resize(screen);
        Tests::ExpectTheSameVertices(
            Tests::DrawnByTheDocuments(host, sized, screen, Tests::PutTheBoxOf(Ui::TooltipSource::Item)),
            Ported(sized, screen));
    };
    expectAt(Xga, 100);
    expectAt(Hd900, 100);
    expectAt(FullHd, 75);
    expectAt(FullHd, 150);
}

TEST(Season1TooltipsTest, AMovedTooltipIsDrawnWhereTheSkinPutsIt)
{
    const WithTestSkins files;
    TooltipHost host(FullHd, Tests::AllTooltipDocuments, &files, "movida");
    ASSERT_NE(host.windows, nullptr);
    const Ui::TooltipView view = ViewAt(10, 10);
    Ui::TooltipView moved = view;
    moved.source = Ui::TooltipSource::Item;
    moved.left += 30;
    moved.lines.front().left += 30;
    Ui::TooltipView shown = view;
    shown.source = Ui::TooltipSource::Item;
    const Render::CanvasTransform hud = Tests::HudOf(FullHd);
    ASSERT_TRUE(host.windows->Show(shown, hud));
    host.windows->Draw(shown.source, hud, host.documents.list);
    Tests::ExpectTheSameVertices(Tests::TooltipVertices(host.documents.list, host.documents.store),
                                 PortedView(moved, Render::Canvas::Hud, FullHd));
}

TEST(Season1TooltipsTest, AClosedDocumentShowsNothing)
{
    constexpr std::array<TooltipDocument, 1> Only{TooltipDocument::Item};
    TooltipHost host(FullHd, Only);
    ASSERT_NE(host.windows, nullptr);
    Ui::TooltipView view = ViewAt(10, 10);
    const Render::CanvasTransform hud = Tests::HudOf(FullHd);
    EXPECT_FALSE(host.windows->Show(view, hud));
    host.windows->Draw(view.source, hud, host.documents.list);
    EXPECT_TRUE(host.documents.list.Commands().empty());
    view.source = Ui::TooltipSource::Pet;
    EXPECT_TRUE(host.windows->Show(view, hud));
}
} // namespace
} // namespace Client::GameGui

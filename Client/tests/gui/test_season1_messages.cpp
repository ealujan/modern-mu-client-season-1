#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/MessageWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/TextStyle.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/ChatScenes.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/MessageDocuments.h"
#include "Ui/MessageViews.h"
#include "Render/Text/FontSet.h"
#include "Render/TextureSlot.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <functional>

// season1's message documents against the ported drawing (chat Task 7): each state of the message area and the centred
// notices, in the game, the login and the selection, gives the quads, the hand-off and the writes that chat Task 1
// recorded before the drawing was deleted (data/messages/quads.txt, handoff.txt and after.txt).
namespace Client::GameGui
{
namespace
{
using Tests::ChatState;
using Tests::DrawnChat;
using Tests::RecordedCase;

std::filesystem::path MessagesData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "messages" / name;
}

// The open window whose document read the file `document`.
Gui::WindowId WindowOf(const Gui::GuiHost& host, std::string_view document)
{
    for (const Gui::GuiWindowFiles& window : host.OpenFiles())
    {
        if (std::ranges::any_of(window.skinFiles,
                                [document](const std::string& file) { return file.ends_with(document); }))
            return window.window;
    }
    ADD_FAILURE() << "no window read " << document;
    return {};
}

// The lines of `name`, by their state and size.
std::map<std::string, std::string> LinesByCase(std::string_view name)
{
    std::map<std::string, std::string> lines;
    for (const std::string& line : Tests::ReadLines(MessagesData(name)))
        lines.emplace(line.substr(0, line.find(' ', line.find(' ') + 1)), line);
    return lines;
}

class Season1MessagesTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::ChatArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(MessagesData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_quads.empty());
        m_handOffs = LinesByCase("handoff.txt");
        m_afters = LinesByCase("after.txt");
    }

    static std::string Key(Core::PixelSize screen, std::string_view name)
    {
        return std::format("{} {}x{}", name, screen.width, screen.height);
    }

    void ExpectTheStatesOn(Core::PixelSize screen, std::size_t& drawn)
    {
        Tests::MessageDocuments messages(screen);
        ASSERT_TRUE(messages.Opened());
        for (const ChatState& state : Tests::MessageStates())
        {
            const std::string key = Key(screen, state.name);
            SCOPED_TRACE(key);
            const DrawnChat one =
                Tests::DrawnChatState(state, screen, m_data, [this, &messages](Tests::ChatScene& scene)
                                      { scene.world.States().chat.messagePorts = messages.Ports(scene, *m_art); });
            const auto quads = m_quads.find(key);
            ASSERT_NE(quads, m_quads.end());
            // The documents drew, not the batch.
            EXPECT_TRUE(one.drawn.vertices.empty());
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(messages.drawn, quads->second.vertices);
            drawn += quads->second.vertices.empty() ? 0U : 1U;
            EXPECT_EQ(one.drawn.handOff, quads->second.handOff);
            EXPECT_EQ(std::format("{} in - | out {}", key, Tests::HandOffText(one.drawn.handOff)), m_handOffs[key]);
            EXPECT_EQ(std::format("{} {}", key, one.after), m_afters[key]);
        }
        Tests::ExpectNoWarning(messages.documents.sink);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, std::string> m_handOffs;
    std::map<std::string, std::string> m_afters;
};

// The colors 0x5554e0 gives each kind of row, text and background, 0xAABBGGRR.
struct KindColors
{
    const char* kind;
    std::uint32_t text;
    std::uint32_t background;
};

constexpr std::uint32_t InheritedText = 0xff123456u;
constexpr std::uint32_t InheritedBackground = 0x80654321u;
constexpr std::array<KindColors, 7> PortedKindColors{{{"susurro", 0xff000000u, 0x9632c8ffu},
                                                      {"sistema", 0xffff9664u, 0x96000000u},
                                                      {"error", 0xff001effu, 0x96000000u},
                                                      {"charla", 0xffc8dce6u, 0x96000000u},
                                                      {"grupo", 0xff000000u, 0x96ffc800u},
                                                      {"gremio", 0xff000000u, 0xc896ff00u},
                                                      {"heredado", InheritedText, InheritedBackground}}};

// The recorded states swap only some kinds: every kind, as it is and swapped by the mouse, gets the text the ported
// drawing made with its colors.
TEST_F(Season1MessagesTest, EveryKindOfRowHasItsColorsSwappedOrNot)
{
    constexpr Core::PixelSize Screen{1024, 768};
    Tests::MessageDocuments messages(Screen);
    ASSERT_TRUE(messages.Opened());
    for (const KindColors& colors : PortedKindColors)
    {
        for (const bool swapped : {false, true})
        {
            SCOPED_TRACE(std::format("{} swapped={}", colors.kind, swapped));
            Tests::ChatScene scene(m_data, Screen);
            scene.sprites.Begin(Screen);
            const Ui::MessagesView view{.notices = {},
                                        .areaShown = true,
                                        .area = {{.top = 13,
                                                  .text = "Zorzal: hola",
                                                  .kind = colors.kind,
                                                  .swapped = swapped,
                                                  .inheritedText = InheritedText,
                                                  .inheritedBackground = InheritedBackground}}};
            messages.Ports(scene, *m_art).show(Ui::MessageLayer::Area, view);
            const Render::PackedColor text{swapped ? colors.background : colors.text};
            const Render::PackedColor background{swapped ? colors.text : colors.background};
            scene.drawer.Draw(0, 13, "Zorzal: hola",
                              Render::Text::TextStyle{.font = Render::Text::FontKind::Normal,
                                                      .colors = {.text = text, .background = background}});
            const std::vector<Tests::DrawnVertex> ported =
                Tests::VerticesOf(scene.sprites, [&scene](std::optional<Render::TextureSlot> slot)
                                  { return Tests::ChatTextureName(scene.store, slot); });
            ASSERT_FALSE(ported.empty());
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(messages.Take(), ported);
        }
    }
}

// The two type 6 rows of ui/test_message_views (AnInheritedRowTakesTheColoursItFindsHoveredOrAfterASwappedOne), with
// the colours that view holds: the hovered one swaps the chat's it found, and the next one takes them swapped. The
// documents give what the ported drawing gave with those colours.
TEST_F(Season1MessagesTest, AnInheritedRowDrawsHoveredAndAfterASwappedOne)
{
    constexpr Core::PixelSize Screen{1024, 768};
    constexpr std::uint32_t ChatText = 0xffc8dce6u;
    constexpr std::uint32_t ChatBackground = 0x96000000u;
    Tests::MessageDocuments messages(Screen);
    ASSERT_TRUE(messages.Opened());
    Tests::ChatScene scene(m_data, Screen);
    scene.sprites.Begin(Screen);
    const Ui::MessagesView view{.notices = {},
                                .areaShown = true,
                                .area = {{.top = 26,
                                          .text = "Zorzal: fila 2",
                                          .kind = "heredado",
                                          .swapped = true,
                                          .inheritedText = ChatText,
                                          .inheritedBackground = ChatBackground},
                                         {.top = 39,
                                          .text = "Zorzal: fila 3",
                                          .kind = "heredado",
                                          .swapped = false,
                                          .inheritedText = ChatBackground,
                                          .inheritedBackground = ChatText}}};
    messages.Ports(scene, *m_art).show(Ui::MessageLayer::Area, view);
    // Both rows come out with the chat's colours swapped.
    const Render::Text::TextStyle style{
        .font = Render::Text::FontKind::Normal,
        .colors = {.text = Render::PackedColor{ChatBackground}, .background = Render::PackedColor{ChatText}}};
    scene.drawer.Draw(0, 26, "Zorzal: fila 2", style);
    scene.drawer.Draw(0, 39, "Zorzal: fila 3", style);
    const std::vector<Tests::DrawnVertex> ported =
        Tests::VerticesOf(scene.sprites, [&scene](std::optional<Render::TextureSlot> slot)
                          { return Tests::ChatTextureName(scene.store, slot); });
    ASSERT_FALSE(ported.empty());
    Tests::ExpectTheSameVerticesAsTheRecordedTexts(messages.Take(), ported);
}

// A show fills only its layer's rows: the notices' show, which the fill hands an area still empty, marks none of the
// area's as changed.
TEST_F(Season1MessagesTest, ALayerFillsOnlyItsOwnFields)
{
    MessagesModel model;
    const Ui::MessagesView area{
        .notices = {}, .areaShown = true, .area = {{.top = 13, .text = "Zorzal: hola", .kind = "charla"}}};
    model.Fill(Ui::MessageLayer::Area, area);
    EXPECT_EQ(model.Model().TakeChanged(), (std::vector<std::string>{"areaShown", "area"}));
    model.Fill(Ui::MessageLayer::Notices,
               {.notices = {{.top = 300, .text = "Aviso", .kind = "resaltado"}}, .areaShown = true, .area = {}});
    EXPECT_EQ(model.Model().TakeChanged(), std::vector<std::string>{"notices"});
}

// `areaShown` is the frame's, not the area's: once the area is not drawn it has no show, so the notices' one says so.
TEST_F(Season1MessagesTest, TheNoticesShowSaysTheAreaIsNoLongerShown)
{
    MessagesModel model;
    model.Fill(Ui::MessageLayer::Area,
               {.notices = {}, .areaShown = true, .area = {{.top = 13, .text = "Zorzal: hola", .kind = "charla"}}});
    static_cast<void>(model.Model().TakeChanged());

    model.Fill(Ui::MessageLayer::Notices, {.notices = {}, .areaShown = false, .area = {}});

    EXPECT_EQ(model.Model().TakeChanged(), std::vector<std::string>{"areaShown"});
}

// The notices lie on one canvas and the area on another: showing one layer leaves the other's document where it was,
// so the same view shown again places neither of them, and a frame with messages lays nothing out again.
TEST_F(Season1MessagesTest, EachDocumentStaysOnItsOwnCanvas)
{
    constexpr Core::PixelSize Screen{1920, 1080};
    Tests::MessageDocuments messages(Screen);
    ASSERT_TRUE(messages.Opened());
    const auto layout = Render::ScreenLayout::For(Screen);
    const Render::CanvasTransform notices = layout.Transform(Render::Canvas::Hud);
    const Render::CanvasTransform area = layout.Transform(Render::Canvas::LeftTop);
    ASSERT_NE(notices, area);
    Gui::GuiHost& host = *messages.documents.host;
    const Ui::MessagesView view{.notices = {{.top = 300, .text = "Aviso", .kind = "resaltado"}},
                                .areaShown = true,
                                .area = {{.top = 13, .text = "Zorzal: hola", .kind = "charla"}}};

    for (int frame = 0; frame < 2; ++frame)
    {
        messages.windows->Show(Ui::MessageLayer::Notices, view, notices);
        messages.windows->Show(Ui::MessageLayer::Area, view, area);

        EXPECT_EQ(host.CanvasOf(WindowOf(host, "avisos-centro.rml")), notices);
        EXPECT_EQ(host.CanvasOf(WindowOf(host, "mensajes.rml")), area);
    }
}

// Every state of the area and the notices at both sizes and in the three scenes: the same vertices, colors and blends
// as the ported drawing, and the batch and the frame left as it left them for the next piece.
TEST_F(Season1MessagesTest, EachLayerDrawsAsThePortedMessages)
{
    std::size_t drawn = 0;
    ExpectTheStatesOn({1024, 768}, drawn);
    ExpectTheStatesOn({1920, 1080}, drawn);
    // Not vacuous: only the empty states draw nothing.
    EXPECT_GT(drawn, Tests::MessageStates().size());
}

// The recorded states that the documents are held to are each a case of their own.
TEST(Season1MessagesStatesTest, NoTwoStatesDrawTheSame)
{
    Tests::ExpectNoTwinStates(Tests::MessageStates(), MessagesData("").parent_path());
}
} // namespace
} // namespace Client::GameGui

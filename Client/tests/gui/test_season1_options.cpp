#include "Gui/OptionsPanel.h"

#include "Core/Expected.h"
#include "Core/Environment.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/KeepScreen.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Gui/SkinFiles.h"
#include "Input/Key.h"
#include "Platform/Resolution.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gl/GlFramebuffer.h"
#include "Render/Gl/GlGuiRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/GuiDrawList.h"
#include "Render/InterfaceScale.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/FreeTypeRasterizer.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/SizedRasterizerFactory.h"
#include "Render/Text/TextBox.h"
#include "gui/support/ManySizes.h"
#include "gui/support/SkinWindows.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GlTestContext.h"
#include "support/GoldenDir.h"
#include "support/GuiColors.h"
#include "support/LetterCount.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/TemporaryFolder.h"

#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_surface.h>
#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_int2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <fstream>
#include <ios>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace Client::GameGui
{
namespace
{
// The mockups' words are Spanish; the documents are written in English, which the client starts in.
constexpr std::string_view MockupLanguage = "es";
constexpr std::string_view English = "en";
constexpr std::array<std::string_view, 2> BothLanguages{MockupLanguage, English};

// A text of the documents in each of them.
struct Worded
{
    std::string_view spanish;
    std::string_view english;

    [[nodiscard]] std::string_view In(std::string_view language) const
    {
        return language == English ? english : spanish;
    }
};

// RGBA.
constexpr std::size_t Channels = 4;

// The panel's art is in texels of 5/6 of a reference unit, on the Hud canvas: at 1920 × 1080 and 100 % a reference
// unit is 2 pixels, so a texel is 5/3, and the panel's top left is (170, 190 / 2.25) units into the canvas, which
// starts at (320, 120).
constexpr float TexelPixels = 5.0f / 3.0f;
constexpr glm::vec2 PanelTopLeft{660.0f, 120.0f + 2.0f * (190.0f / 2.25f)};
constexpr float PanelWidth = 600.0f;
constexpr float PanelHeight = 442.0f;
// The art is placed to the fraction of a pixel, and the panel's height is 441 2/3 pixels.
constexpr float PixelTolerance = 0.5f;

// Where things are in the mockup (maqueta_tamano.py), in texels from the panel's top left.
constexpr glm::vec2 ResolutionField{268.0f, 82.5f};
constexpr float FirstChoiceY = 103.0f;
constexpr float ChoiceHeight = 16.0f;
// The resolution list shows this many rows, the rest scroll.
constexpr int ListRows = 9;
constexpr glm::vec2 SoundsCheck{326.0f, 109.0f};
constexpr glm::vec2 SonidoTab{196.0f, 47.0f};
// The language, in the fourth row of Juego, and the second row of its list.
constexpr glm::vec2 LanguageField{268.0f, 163.5f};
constexpr glm::vec2 SpanishChoice{268.0f, 200.0f};
// Experimental's checks: the first row's, and the two of the row below.
constexpr glm::vec2 ModernGraphicsCheck{326.0f, 82.0f};
constexpr glm::vec2 SmoothEdgesCheck{158.0f, 109.0f};
constexpr glm::vec2 SharpTexturesCheck{326.0f, 109.0f};
// The panel's buttons (maqueta_aceptar.py's Window.buttons): 92 × 24 texels, 14 apart, centered, their top 41 texels
// above the panel's bottom. Their middles, then the texels they cover.
constexpr glm::vec2 AceptarButton{127.0f, 236.0f};
constexpr glm::vec2 CancelarButton{233.0f, 236.0f};
constexpr std::array<glm::vec4, 2> PanelButtons{{{81.0f, 224.0f, 173.0f, 248.0f}, {187.0f, 224.0f, 279.0f, 248.0f}}};
// The tabs, drawn from the buttons' art too, end here.
constexpr float TabsBottomTexels = 58.0f;
constexpr glm::vec2 CloseMark{297.0f, 14.0f};
constexpr glm::vec2 EmptyStone{40.0f, 230.0f};
// The volume's slider: its track from x 205 for 82 texels, the thumb centered 3.5 texels after the fill's end.
constexpr float VolumeFillLeft = 205.0f;
constexpr float VolumeTrack = 82.0f;
constexpr float VolumeY = 82.5f;
constexpr float ThumbHalf = 0.5f;

OptionsView TabView(OptionsTab tab)
{
    OptionsView view = FullHdView();
    view.tab = static_cast<int>(tab);
    return view;
}

glm::vec2 PixelOf(glm::vec2 texel)
{
    return PanelTopLeft + texel * TexelPixels;
}

template <typename T> T FieldOf(const Gui::GuiModel& model, std::string_view field)
{
    const auto binding = std::ranges::find(model.Bindings(), field, &Gui::GuiBinding::field);
    if (binding == model.Bindings().end())
    {
        ADD_FAILURE() << field << " is not bound";
        return T{};
    }
    return *std::get<T*>(binding->pointer);
}

struct Bounds
{
    glm::vec2 min{std::numeric_limits<float>::max()};
    glm::vec2 max{std::numeric_limits<float>::lowest()};
};

Bounds DrawnBounds(const Render::GuiDrawList& list)
{
    Bounds bounds;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        for (const Render::GuiVertex& vertex : list.Vertices(command.mesh))
        {
            bounds.min = glm::min(bounds.min, vertex.position + command.translation);
            bounds.max = glm::max(bounds.max, vertex.position + command.translation);
        }
    }
    return bounds;
}

// What each command drawn with a texture of width × height pixels covers, left to right.
std::vector<Bounds> TexturedBounds(const Render::GuiDrawList& list, const Tests::FakeTextureStore& store,
                                   glm::ivec2 size)
{
    std::vector<Bounds> found;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto texture = command.texture ? store.Find(*command.texture) : std::nullopt;
        if (!texture || texture->texture.width != size.x || texture->texture.height != size.y)
            continue;
        Bounds bounds;
        for (const Render::GuiVertex& vertex : list.Vertices(command.mesh))
        {
            bounds.min = glm::min(bounds.min, vertex.position + command.translation);
            bounds.max = glm::max(bounds.max, vertex.position + command.translation);
        }
        found.push_back(bounds);
    }
    std::ranges::sort(found, {}, [](const Bounds& bounds) { return bounds.min.x; });
    return found;
}

// The art of the buttons (op1_b_all.tga), 108 × 120 pixels.
constexpr glm::ivec2 ButtonArt{108, 120};
// RmlUi places a decorated box at whole pixels.
constexpr float BoxTolerance = 1.0f;

// That `drawn` covers the texels from texels.xy to texels.zw of the art whose top left is at `origin`, in pixels at
// 1920 × 1080 and 100 %.
void ExpectCovers(const Bounds& drawn, glm::vec2 origin, glm::vec4 texels)
{
    EXPECT_NEAR(drawn.min.x, origin.x + texels.x * TexelPixels, BoxTolerance);
    EXPECT_NEAR(drawn.min.y, origin.y + texels.y * TexelPixels, BoxTolerance);
    EXPECT_NEAR(drawn.max.x, origin.x + texels.z * TexelPixels, BoxTolerance);
    EXPECT_NEAR(drawn.max.y, origin.y + texels.w * TexelPixels, BoxTolerance);
}

// A left click at a texel of the panel at 1920 x 1080 and 100 %.
void PressAndRelease(Gui::GuiHost& host, glm::vec2 texel)
{
    static_cast<void>(host.MouseMove(PixelOf(texel)));
    static_cast<void>(host.MouseButton(Input::MouseButton::Left, true));
    static_cast<void>(host.MouseButton(Input::MouseButton::Left, false));
}

// The season1 options panel at 1920 × 1080 and 100 %, opened with its model and drawn on the Hud canvas.
class Season1Options : public ::testing::Test
{
protected:
    void Open(const OptionsView& view, std::span<const Platform::Resolution> sizes = Sizes)
    {
        auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = m_store,
                                                          .clock = m_clock,
                                                          .log = m_log,
                                                          .dataRoot = Tests::RepoDataDir(),
                                                          .skins = m_skins.emplace(m_skinRoot),
                                                          .fonts = RecordingFonts(m_texts),
                                                          .letters = RecordingSizedFonts(m_texts, m_ems)},
                                         FullHd);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        m_host->SetLanguage(m_language);
        m_panel.emplace(m_model, view, view, sizes, FullHd, m_target, m_log);
        const auto window = m_host->Open(OptionsWindow, m_model);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        m_window = window.Value();
        Draw();
    }

    void Draw()
    {
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(m_window, Render::ScreenLayout::For(FullHd).Transform(Render::Canvas::Hud), m_list);
    }

    // A left click at a texel of the panel, then the panel's step.
    OptionsOutcome Click(glm::vec2 texel)
    {
        PressAndRelease(*m_host, texel);
        return m_panel->Step();
    }

    // A click on the resolution's field, as the player opens its list, and the document drawn again.
    void OpenResolutionList()
    {
        (void)Click(ResolutionField);
        Draw();
    }

    // Wheel notches toward the player over a texel of the panel, the panel's step, and the document drawn again.
    void WheelDown(glm::vec2 texel, int notches)
    {
        static_cast<void>(m_host->MouseMove(PixelOf(texel)));
        for (int notch = 0; notch < notches; ++notch)
            static_cast<void>(m_host->Wheel(-1.0f));
        (void)m_panel->Step();
        Draw();
    }

    // A press at one texel, a move to another and the release there, then the panel's step.
    OptionsOutcome Drag(glm::vec2 from, glm::vec2 to)
    {
        static_cast<void>(m_host->MouseMove(PixelOf(from)));
        static_cast<void>(m_host->MouseButton(Input::MouseButton::Left, true));
        static_cast<void>(m_host->MouseMove(PixelOf(to)));
        static_cast<void>(m_host->MouseButton(Input::MouseButton::Left, false));
        return m_panel->Step();
    }

    // The sounds turned on, the audio without them: the restart line shows, and the document is drawn again.
    void TurnOnSoundsThatWait()
    {
        m_target.audioLive = false;
        m_model.Queue(Gui::GuiAction{.name = "set", .arguments = {std::string("sounds"), true}});
        (void)m_panel->Step();
        Draw();
    }

    [[nodiscard]] bool Drew(std::string_view utf8) const
    {
        return std::ranges::find(m_texts, utf8) != m_texts.end();
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    // The language Open shows the panel in.
    std::string_view m_language = MockupLanguage;
    // The folder of the skins Open reads, with season1's in skins/season1.
    std::filesystem::path m_skinRoot = InterfaceRoot();
    std::optional<Gui::FolderSkinFiles> m_skins;
    std::vector<std::string> m_texts;
    // The em each text drawn in a skin's letters was drawn at, by its Windows-1252 bytes.
    std::map<std::string, int> m_ems;
    Render::GuiDrawList m_list;
    CountingTarget m_target;
    Gui::GuiModel m_model{std::string(OptionsModelName)};
    std::optional<OptionsPanel> m_panel;
    // Last, so it goes first: it holds the model and its fields.
    std::unique_ptr<Gui::GuiHost> m_host;
    Gui::WindowId m_window{};
};

TEST_F(Season1Options, ThePanelIs600By442At1080p)
{
    ASSERT_NO_FATAL_FAILURE(Open(FullHdView()));

    const Bounds bounds = DrawnBounds(m_list);
    EXPECT_NEAR(bounds.min.x, PanelTopLeft.x, PixelTolerance);
    EXPECT_NEAR(bounds.min.y, PanelTopLeft.y, PixelTolerance);
    EXPECT_NEAR(bounds.max.x - bounds.min.x, PanelWidth, PixelTolerance);
    EXPECT_NEAR(bounds.max.y - bounds.min.y, PanelHeight, PixelTolerance);
}

// A tab and the labels of its rows, top to bottom and left to right.
struct TabRows
{
    std::string_view name;
    OptionsTab tab;
    std::vector<Worded> labels;
};

void PrintTo(const TabRows& rows, std::ostream* out)
{
    *out << rows.name;
}

const std::vector<TabRows>& EveryTab()
{
    static const std::vector<TabRows> tabs{
        {"Pantalla",
         OptionsTab::Pantalla,
         {{"Resolución", "Resolution"},
          {"Modo de pantalla", "Display mode"},
          {"Tamaño de la interfaz", "Interface size"},
          {"Sincronía vertical", "Vertical sync"},
          {"Límite de FPS", "FPS limit"}}},
        {"Graficos",
         OptionsTab::Graficos,
         {{"Escala del 3D", "3D scale"}, {"Nitidez", "Sharpness"}, {"Brillo de ítems (+Cor)", "Item glow (+Cor)"}}},
        {"Sonido",
         OptionsTab::Sonido,
         {{"Volumen", "Volume"},
          {"Efectos de sonido", "Sound effects"},
          {"Música", "Music"},
          {"Aviso de mensaje privado", "Whisper alert"}}},
        {"Juego",
         OptionsTab::Juego,
         {{"Ataque automático", "Auto attack"},
          {"Barra de ayuda", "Help bar"},
          {"Dragones de la barra", "Bar dragons"},
          {"Idioma", "Language"}}},
        {"Experimental",
         OptionsTab::Experimental,
         {{"Gráficos modernos (experimental)", "Modern graphics (experimental)"},
          {"Bordes suaves", "Smooth edges"},
          {"Texturas nítidas", "Sharp textures"},
          {"Resplandor", "Light glow"},
          {"Sombras reales", "Real shadows"},
          {"Luz detallada", "Detailed light"},
          {"Sombra al pie", "Contact shadows"},
          {"Efectos suaves", "Soft effects"},
          {"Color por mapa", "Map colors"}}},
    };
    return tabs;
}

class Season1OptionsTabs : public Season1Options,
                           public ::testing::WithParamInterface<std::tuple<TabRows, std::string_view>>
{
};

TEST_P(Season1OptionsTabs, EachTabShowsItsRows)
{
    const auto& [shown, language] = GetParam();
    m_language = language;
    ASSERT_NO_FATAL_FAILURE(Open(TabView(shown.tab)));

    std::vector<std::string> rowLabels;
    for (const TabRows& tab : EveryTab())
    {
        for (const Worded& label : tab.labels)
            rowLabels.emplace_back(label.In(m_language));
    }
    std::vector<std::string> drawn;
    std::ranges::copy_if(m_texts, std::back_inserter(drawn), [&](const std::string& text)
                         { return std::ranges::find(rowLabels, text) != rowLabels.end(); });
    std::vector<std::string> expected;
    for (const Worded& label : shown.labels)
        expected.emplace_back(label.In(m_language));
    EXPECT_EQ(drawn, expected);
}

INSTANTIATE_TEST_SUITE_P(Season1Options, Season1OptionsTabs,
                         ::testing::Combine(::testing::ValuesIn(EveryTab()), ::testing::ValuesIn(BothLanguages)),
                         [](const ::testing::TestParamInfo<Season1OptionsTabs::ParamType>& tab)
                         { return std::format("{}_{}", std::get<0>(tab.param).name, std::get<1>(tab.param)); });

// The interface size and whether the hint under the size slider shows at 1920 × 1080, whose top is 115 %.
struct HintCase
{
    int interfaceSize = 100;
    bool shown = false;
};

void PrintTo(const HintCase& hint, std::ostream* out)
{
    *out << hint.interfaceSize;
}

class Season1OptionsHint : public Season1Options, public ::testing::WithParamInterface<HintCase>
{
};

TEST_P(Season1OptionsHint, TheHintShowsOnlyPastTheTop)
{
    OptionsView view = FullHdView();
    view.interfaceSize = GetParam().interfaceSize;
    ASSERT_NO_FATAL_FAILURE(Open(view));

    EXPECT_EQ(Drew("En 1920 x 1080 la interfaz no crece más allá de 115 %."), GetParam().shown);
}

INSTANTIATE_TEST_SUITE_P(Season1Options, Season1OptionsHint,
                         ::testing::Values(HintCase{.interfaceSize = 150, .shown = true},
                                           HintCase{.interfaceSize = 100, .shown = false}),
                         [](const ::testing::TestParamInfo<HintCase>& hint)
                         { return std::format("At{}", hint.param.interfaceSize); });

// The resolution chosen waits for Aceptar: the hint is about the screen the Hud is on.
TEST_F(Season1Options, TheHintNamesTheCurrentScreenNotTheChosenOne)
{
    OptionsView view;
    view.resolution = 0;
    view.interfaceSize = Render::MaxInterfaceScalePercent;
    ASSERT_NO_FATAL_FAILURE(Open(view));

    EXPECT_TRUE(Drew("En 1920 x 1080 la interfaz no crece más allá de 115 %."));
}

// The line above Aceptar and Cancelar: Aceptar closes the panel, so it shows before it for the sounds or the music
// turned on that the audio cannot start now.
constexpr std::string_view RestartLine = "Se aplica al reiniciar el juego.";

TEST_F(Season1Options, SoundsTurnedOnThatWaitShowTheRestartLineBeforeAceptar)
{
    OptionsView view = TabView(OptionsTab::Sonido);
    view.sounds = false;
    ASSERT_NO_FATAL_FAILURE(Open(view));
    m_target.audioLive = false;

    (void)Click(SoundsCheck);
    Draw();

    EXPECT_TRUE(Drew(RestartLine));
}

TEST_F(Season1Options, AResolutionChosenShowsNoRestartLine)
{
    OptionsView view = FullHdView();
    view.dropdown = "resolution";
    ASSERT_NO_FATAL_FAILURE(Open(view));
    (void)Click({ResolutionField.x, FirstChoiceY});
    ASSERT_EQ(FieldOf<int>(m_model, "resolution"), 0);

    Draw();

    EXPECT_FALSE(Drew(RestartLine));
}

TEST_F(Season1Options, AVolumeChangedShowsNoRestartLine)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Sonido)));
    (void)Click({VolumeFillLeft + ThumbHalf, VolumeY});
    ASSERT_EQ(FieldOf<int>(m_model, "volume"), 0);

    Draw();

    EXPECT_FALSE(Drew(RestartLine));
}

// The mockup's letters at an interface size, in pixels per em: its title, the rest (tabs, labels, values, lists and
// the buttons) and its small lines (the hint and the restart line). They follow the windows' scale, which stops growing
// at 1080p past 100 %.
struct MockupLetters
{
    int percent = 100;
    int title = 0;
    int normal = 0;
    int small = 0;
    // The item glow's numbers, smaller to sit inside their buttons.
    int glow = 0;
};

void PrintTo(const MockupLetters& letters, std::ostream* out)
{
    *out << letters.percent;
}

class Season1OptionsLetters : public Season1Options, public ::testing::WithParamInterface<MockupLetters>
{
};

TEST_P(Season1OptionsLetters, TheLettersAreTheMockupsSize)
{
    const Tests::ScopedInterfaceScale scale(GetParam().percent);
    OptionsView view = FullHdView();
    view.interfaceSize = Render::MaxInterfaceScalePercent;
    view.dropdown = "displayMode";
    view.sounds = false;
    ASSERT_NO_FATAL_FAILURE(Open(view));
    TurnOnSoundsThatWait();

    const int title = GetParam().title;
    const int normal = GetParam().normal;
    const int small = GetParam().small;
    const std::map<std::string, int> expected{
        {"Opciones", title},
        {"Gráficos", normal},
        {"Tamaño de la interfaz", normal},
        {"1920 x 1080", normal},
        {"150 %", normal},
        {"Pantalla completa", normal},
        {"Aceptar", normal},
        {"Cancelar", normal},
        {"En 1920 x 1080 la interfaz no crece más allá de 115 %.", small},
        {std::string(RestartLine), small},
    };
    std::map<std::string, int> drawn;
    for (const auto& [text, em] : expected)
    {
        const auto found = m_ems.find(text);
        drawn[text] = found == m_ems.end() ? 0 : found->second;
    }
    EXPECT_EQ(drawn, expected);
}

INSTANTIATE_TEST_SUITE_P(
    Season1Options, Season1OptionsLetters,
    ::testing::Values(MockupLetters{.percent = 75, .title = 17, .normal = 16, .small = 15, .glow = 12},
                      MockupLetters{.percent = 100, .title = 22, .normal = 21, .small = 20, .glow = 16},
                      MockupLetters{.percent = 150, .title = 22, .normal = 21, .small = 20, .glow = 16}),
    [](const ::testing::TestParamInfo<MockupLetters>& letters) { return std::format("At{}", letters.param.percent); });

TEST_F(Season1Options, OpeningThePanelChangesNothing)
{
    ASSERT_NO_FATAL_FAILURE(Open(FullHdView()));
    Draw();

    const OptionsOutcome outcome = m_panel->Step();

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_FALSE(outcome.restartNeeded);
    EXPECT_EQ(m_target.calls, 0);
}

// Every setting at a valid value no control of the document lands on (between a slider's steps, none of a list's
// choices) and none at its default, as config.ini and the command line may give them.
OptionsView OffStepView(OptionsTab tab)
{
    OptionsView view;
    view.tab = static_cast<int>(tab);
    view.dropdown = "fpsLimit";
    view.resolution = 1;
    view.displayMode = 2;
    view.interfaceSize = 112;
    view.vsync = false;
    view.fpsLimit = 75;
    view.renderScale = 72;
    view.sharpness = 33;
    view.itemGlow = 1;
    view.volume = 3;
    view.sounds = false;
    view.music = false;
    view.noticeSound = true;
    view.autoAttack = false;
    view.helpBar = false;
    view.barDragons = 2;
    view.language = 1;
    return view;
}

std::string Described(const std::vector<Gui::GuiAction>& actions)
{
    std::string text;
    for (const Gui::GuiAction& action : actions)
    {
        text += action.name + "(";
        for (const Gui::GuiValue& argument : action.arguments)
            text += std::visit([](const auto& held) { return std::format("{} ", held); }, argument);
        text += ") ";
    }
    return text;
}

class Season1OptionsOffStep : public Season1Options, public ::testing::WithParamInterface<TabRows>
{
};

TEST_P(Season1OptionsOffStep, ShowingTheTabAsksForNothing)
{
    ASSERT_NO_FATAL_FAILURE(Open(OffStepView(GetParam().tab)));
    Draw();

    const std::vector<Gui::GuiAction> actions = m_model.TakeActions();

    EXPECT_TRUE(actions.empty()) << Described(actions);
}

INSTANTIATE_TEST_SUITE_P(Season1Options, Season1OptionsOffStep, ::testing::ValuesIn(EveryTab()),
                         [](const ::testing::TestParamInfo<TabRows>& tab) { return std::string(tab.param.name); });

TEST_F(Season1Options, ATabClickShowsThatTab)
{
    ASSERT_NO_FATAL_FAILURE(Open(FullHdView()));

    (void)Click(SonidoTab);

    EXPECT_EQ(FieldOf<int>(m_model, "tab"), static_cast<int>(OptionsTab::Sonido));
}

TEST_F(Season1Options, AClickOnAFieldOpensItsList)
{
    ASSERT_NO_FATAL_FAILURE(Open(FullHdView()));

    (void)Click(ResolutionField);

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "resolution");
}

TEST_F(Season1Options, AClickOnAChoiceSetsItsField)
{
    OptionsView view = FullHdView();
    view.dropdown = "resolution";
    ASSERT_NO_FATAL_FAILURE(Open(view));

    (void)Click({ResolutionField.x, FirstChoiceY});

    EXPECT_EQ(FieldOf<int>(m_model, "resolution"), 0);
    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

// The language is in Juego, the first tab with a free row, and its list has each one in its own words.
TEST_F(Season1Options, TheLanguagesFieldOpensTheirList)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Juego)));
    ASSERT_TRUE(Drew("English"));
    ASSERT_FALSE(Drew("Español"));

    (void)Click(LanguageField);
    Draw();

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "language");
    EXPECT_TRUE(Drew("Español"));
}

TEST_F(Season1Options, AClickOnALanguageChoosesIt)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Juego)));
    (void)Click(LanguageField);
    Draw();

    (void)Click(SpanishChoice);

    EXPECT_EQ(FieldOf<int>(m_model, "language"), 1);
    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

TEST_F(Season1Options, ALongResolutionListStaysInsideThePanel)
{
    ASSERT_NO_FATAL_FAILURE(Open(OptionsView{}, Tests::ManySizes()));

    OpenResolutionList();

    const Bounds bounds = DrawnBounds(m_list);
    EXPECT_NEAR(bounds.min.y, PanelTopLeft.y, PixelTolerance);
    EXPECT_NEAR(bounds.max.y - bounds.min.y, PanelHeight, PixelTolerance);
}

TEST_F(Season1Options, TheWheelReachesAResolutionPastTheListsRows)
{
    const std::vector<Platform::Resolution> sizes = Tests::ManySizes();
    ASSERT_NO_FATAL_FAILURE(Open(OptionsView{}, sizes));
    OpenResolutionList();
    const int toTheEnd = static_cast<int>(sizes.size()) - ListRows;
    WheelDown({ResolutionField.x, FirstChoiceY}, toTheEnd);

    (void)Click({ResolutionField.x, FirstChoiceY + static_cast<float>(ListRows - 1) * ChoiceHeight});

    EXPECT_EQ(FieldOf<int>(m_model, "resolution"), static_cast<int>(sizes.size()) - 1);
}

TEST_F(Season1Options, TheResolutionListOpensOnTheChosenOne)
{
    constexpr int Chosen = 15;
    OptionsView view;
    view.resolution = Chosen;
    ASSERT_NO_FATAL_FAILURE(Open(view, Tests::ManySizes()));
    OpenResolutionList();

    (void)Click({ResolutionField.x, FirstChoiceY});

    EXPECT_EQ(FieldOf<int>(m_model, "resolution"), Chosen - (ListRows - 1));
}

// season1's document with room for 5 resolutions in place of its 9, as another skin's may have: the count is the
// document's, and the panel follows it.
class Season1OptionsFiveRows : public Season1Options
{
protected:
    static constexpr int FiveRows = 5;
    static constexpr std::string_view NineRowsCall = "'resolution', 9)";
    static constexpr std::string_view FiveRowsCall = "'resolution', 5)";

    void SetUp() override
    {
        const std::filesystem::path season1 = InterfaceRoot() / "skins" / "season1";
        const std::filesystem::path copy = m_folder.Path() / "skins" / "season1";
        std::filesystem::create_directories(copy);
        std::filesystem::copy_file(season1 / "opciones.rcss", copy / "opciones.rcss");
        std::string rml = FileText(season1 / "opciones.rml");
        const std::size_t call = rml.find(NineRowsCall);
        ASSERT_NE(call, std::string::npos) << "opciones.rml opens its resolutions with no count of 9 rows";
        rml.replace(call, NineRowsCall.size(), FiveRowsCall);
        std::ofstream(copy / "opciones.rml", std::ios::binary) << rml;
        m_skinRoot = m_folder.Path();
    }

    // How many of `sizes` the document has drawn, each the first time it showed.
    [[nodiscard]] int ResolutionsDrawn(std::span<const Platform::Resolution> sizes) const
    {
        return static_cast<int>(
            std::ranges::count_if(sizes, [this](Platform::Resolution size)
                                  { return Drew(std::format("{} x {}", size.width, size.height)); }));
    }

    Tests::TemporaryFolder m_folder{"season1-five-rows"};
};

TEST_F(Season1OptionsFiveRows, TheListShowsFiveResolutions)
{
    constexpr int Chosen = 15;
    const std::vector<Platform::Resolution> sizes = Tests::ManySizes();
    OptionsView view;
    view.resolution = Chosen;
    ASSERT_NO_FATAL_FAILURE(Open(view, sizes));

    OpenResolutionList();

    EXPECT_EQ(ResolutionsDrawn(sizes), FiveRows);
}

TEST_F(Season1OptionsFiveRows, TheWheelStopsWithTheLastFiveShown)
{
    const std::vector<Platform::Resolution> sizes = Tests::ManySizes();
    ASSERT_NO_FATAL_FAILURE(Open(OptionsView{}, sizes));
    OpenResolutionList();
    WheelDown({ResolutionField.x, FirstChoiceY}, static_cast<int>(sizes.size()));

    (void)Click({ResolutionField.x, FirstChoiceY});

    EXPECT_EQ(FieldOf<int>(m_model, "resolution"), static_cast<int>(sizes.size()) - FiveRows);
}

TEST_F(Season1Options, AClickOnTheFrameClosesTheOpenList)
{
    OptionsView view = FullHdView();
    view.dropdown = "resolution";
    ASSERT_NO_FATAL_FAILURE(Open(view));

    (void)Click(EmptyStone);

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

TEST_F(Season1Options, AClickOnASlidersTrackMovesItThere)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Sonido)));
    constexpr int Volume = 2;
    const float fill = VolumeTrack * static_cast<float>(Volume) / static_cast<float>(VolumeMax);

    (void)Click({VolumeFillLeft + fill + ThumbHalf, VolumeY});

    EXPECT_EQ(FieldOf<int>(m_model, "volume"), Volume);
}

TEST_F(Season1Options, DraggingASlidersThumbMovesIt)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Sonido)));
    const auto thumb = [](int volume)
    {
        const float fill = VolumeTrack * static_cast<float>(volume) / static_cast<float>(VolumeMax);
        return glm::vec2{VolumeFillLeft + fill + ThumbHalf, VolumeY};
    };
    constexpr int Volume = 8;

    (void)Drag(thumb(OptionsView{}.volume), thumb(Volume));

    EXPECT_EQ(FieldOf<int>(m_model, "volume"), Volume);
}

// RmlUi's bar of an untouched slider is at its lowest, under where the thumb of the lowest value is drawn.
TEST_F(Season1Options, AClickWhereAnUntouchedSliderStartsSetsItsLowest)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Sonido)));

    (void)Click({VolumeFillLeft + ThumbHalf, VolumeY});

    EXPECT_EQ(FieldOf<int>(m_model, "volume"), 0);
}

TEST_F(Season1Options, AClickOnACheckTogglesIt)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Sonido)));

    (void)Click(SoundsCheck);

    EXPECT_FALSE(FieldOf<bool>(m_model, "sounds"));
}

TEST_F(Season1Options, EachExperimentalCheckTogglesItsOwn)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Experimental)));

    (void)Click(ModernGraphicsCheck);
    (void)Click(SharpTexturesCheck);
    EXPECT_TRUE(FieldOf<bool>(m_model, "modernGraphics"));
    EXPECT_FALSE(FieldOf<bool>(m_model, "sharpTextures"));
    EXPECT_TRUE(FieldOf<bool>(m_model, "smoothEdges"));

    (void)Click(SmoothEdgesCheck);
    EXPECT_FALSE(FieldOf<bool>(m_model, "smoothEdges"));
}

TEST_F(Season1Options, ExperimentalSaysTheyAreInTesting)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Experimental)));
    EXPECT_TRUE(Drew("En prueba: le piden más a la placa de video."));
}

TEST_F(Season1Options, OverOpenGlExperimentalSaysWhatItNeedsAndWhenItApplies)
{
    m_target.graphicsLive = false;
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Experimental)));
    EXPECT_TRUE(Drew("Necesitan SDL GPU, y ahora el juego usa OpenGL."));
    EXPECT_FALSE(Drew(RestartLine));

    (void)Click(ModernGraphicsCheck);
    Draw();
    EXPECT_TRUE(Drew(RestartLine));
}

// R1: Aceptar and Cancelar in the button art, where the mockup puts them.
TEST_F(Season1Options, AceptarAndCancelarAreWhereTheMockupPutsThem)
{
    ASSERT_NO_FATAL_FAILURE(Open(FullHdView()));

    std::vector<Bounds> buttons = TexturedBounds(m_list, m_store, ButtonArt);
    // The tabs are drawn from the same art, above the rows.
    std::erase_if(buttons, [](const Bounds& button) { return button.min.y < PixelOf({0.0f, TabsBottomTexels}).y; });
    ASSERT_EQ(buttons.size(), PanelButtons.size());
    for (std::size_t button = 0; button < buttons.size(); ++button)
        ExpectCovers(buttons[button], PanelTopLeft, PanelButtons[button]);
}

TEST_F(Season1Options, AceptarClosesThePanel)
{
    ASSERT_NO_FATAL_FAILURE(Open(FullHdView()));

    EXPECT_TRUE(Click(AceptarButton).closed);
}

TEST_F(Season1Options, AceptarAppliesTheChanges)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Sonido)));
    (void)Click(SoundsCheck);
    Draw();

    const OptionsOutcome outcome = Click(AceptarButton);

    EXPECT_EQ(outcome.saved, (std::vector<SettingChange>{{"Audio", "SoundOnOff", "0"}}));
}

TEST_F(Season1Options, CancelarClosesThePanel)
{
    ASSERT_NO_FATAL_FAILURE(Open(FullHdView()));

    EXPECT_TRUE(Click(CancelarButton).closed);
}

TEST_F(Season1Options, TheCloseMarkClosesThePanel)
{
    ASSERT_NO_FATAL_FAILURE(Open(FullHdView()));

    EXPECT_TRUE(Click(CloseMark).closed);
}

// Cancelar and the X: what the panel changed reaches nothing.
TEST_F(Season1Options, CancelarDropsTheChanges)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Sonido)));
    (void)Click(SoundsCheck);
    Draw();

    const OptionsOutcome outcome = Click(CancelarButton);

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_EQ(m_target.calls, 0);
}

TEST_F(Season1Options, TheCloseMarkDropsTheChanges)
{
    ASSERT_NO_FATAL_FAILURE(Open(TabView(OptionsTab::Sonido)));
    (void)Click(SoundsCheck);
    Draw();

    const OptionsOutcome outcome = Click(CloseMark);

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_EQ(m_target.calls, 0);
}

// The question after a new screen, at 1920 x 1080 and 100 %, opened with its model and drawn on the Hud canvas.
class Season1KeepScreen : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = m_store,
                                                          .clock = m_clock,
                                                          .log = m_log,
                                                          .dataRoot = Tests::RepoDataDir(),
                                                          .skins = m_skins,
                                                          .fonts = RecordingFonts(m_texts),
                                                          .letters = RecordingSizedFonts(m_texts, m_ems)},
                                         FullHd);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        m_host->SetLanguage(m_language);
        const auto window = m_host->Open(KeepWindow, m_model);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        m_window = window.Value();
        Draw();
    }

    void Draw()
    {
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(m_window, Render::ScreenLayout::For(FullHd).Transform(Render::Canvas::Hud), m_list);
    }

    [[nodiscard]] bool Drew(std::string_view utf8) const
    {
        return std::ranges::find(m_texts, utf8) != m_texts.end();
    }

    // The color `utf8` is painted in, RGBA: RecordingLetters inks all of its texture, as wide as its letters and as
    // tall as its em.
    [[nodiscard]] std::array<std::uint8_t, Channels> InkOf(std::string_view utf8) const
    {
        const std::string text(utf8);
        const auto em = m_ems.find(text);
        if (em == m_ems.end())
        {
            ADD_FAILURE() << utf8 << " is not drawn in a skin's letters";
            return {};
        }
        for (const Render::GuiDrawCommand& command : m_list.Commands())
        {
            const auto texture = command.texture ? m_store.Find(*command.texture) : std::nullopt;
            if (texture && texture->texture.width == Tests::LetterCount(utf8) &&
                texture->texture.height == em->second && texture->texture.pixels.size() >= Channels)
                return {texture->texture.pixels[0], texture->texture.pixels[1], texture->texture.pixels[2],
                        texture->texture.pixels[3]};
        }
        ADD_FAILURE() << utf8 << " has no texture of its own";
        return {};
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    // The language SetUp shows the question in.
    std::string_view m_language = MockupLanguage;
    Gui::FolderSkinFiles m_skins{InterfaceRoot()};
    std::vector<std::string> m_texts;
    std::map<std::string, int> m_ems;
    Render::GuiDrawList m_list;
    CountingTarget m_target;
    Gui::GuiModel m_model{std::string(KeepScreenModelName)};
    KeepScreen m_keep{m_model, ToSixteenByNine(), m_target, m_log};
    // Last, so it goes first: it holds the model and its fields.
    std::unique_ptr<Gui::GuiHost> m_host;
    Gui::WindowId m_window{};
};

TEST_F(Season1KeepScreen, ItSaysWhereItGoesBackAndWhen)
{
    EXPECT_TRUE(Drew("Vuelve a 1920 x 1080 en 15 s."));
}

TEST_F(Season1KeepScreen, ItCountsTheSecondsDown)
{
    static_cast<void>(m_keep.Step(std::chrono::seconds{1}));

    Draw();

    EXPECT_TRUE(Drew("Vuelve a 1920 x 1080 en 14 s."));
}

class Season1KeepScreenInEnglish : public Season1KeepScreen
{
protected:
    void SetUp() override
    {
        m_language = English;
        Season1KeepScreen::SetUp();
    }
};

TEST_F(Season1KeepScreenInEnglish, EveryTextIsInEnglish)
{
    EXPECT_EQ(
        std::set<std::string>(m_texts.begin(), m_texts.end()),
        (std::set<std::string>{"Display", "Keep this resolution?", "Back to 1920 x 1080 in 15 s.", "Keep", "Go back"}));
}

// R4: the mockup's keep_window, 250 × 140 texels in the panel's art, centered on the Hud canvas both ways, whose middle
// at 1920 × 1080 is (960, 600).
constexpr glm::vec2 KeepTexels{250.0f, 140.0f};
constexpr glm::vec2 HudMiddle{960.0f, 600.0f};
// Mantener and Volver through the mockup's Window.buttons, as the panel's: 84 × 24 texels, 12 apart.
constexpr std::array<glm::vec4, 2> KeepButtons{{{35.0f, 99.0f, 119.0f, 123.0f}, {131.0f, 99.0f, 215.0f, 123.0f}}};

glm::vec2 KeepTopLeft()
{
    return HudMiddle - KeepTexels * TexelPixels / 2.0f;
}

TEST_F(Season1KeepScreen, ItIs250By140TexelsCenteredOnTheHudCanvas)
{
    const Bounds bounds = DrawnBounds(m_list);

    EXPECT_NEAR(bounds.min.x, KeepTopLeft().x, PixelTolerance);
    EXPECT_NEAR(bounds.min.y, KeepTopLeft().y, PixelTolerance);
    EXPECT_NEAR(bounds.max.x - bounds.min.x, KeepTexels.x * TexelPixels, PixelTolerance);
    EXPECT_NEAR(bounds.max.y - bounds.min.y, KeepTexels.y * TexelPixels, PixelTolerance);
}

TEST_F(Season1KeepScreen, MantenerAndVolverAreWhereTheMockupPutsThem)
{
    const std::vector<Bounds> buttons = TexturedBounds(m_list, m_store, ButtonArt);

    ASSERT_EQ(buttons.size(), KeepButtons.size());
    for (std::size_t button = 0; button < buttons.size(); ++button)
        ExpectCovers(buttons[button], KeepTopLeft(), KeepButtons[button]);
}

// The mockup's question is white, as its title, and the countdown in its HINT gold, (214, 196, 150).
TEST_F(Season1KeepScreen, TheQuestionIsWhite)
{
    EXPECT_EQ(InkOf("¿Mantener esta resolución?"), (std::array<std::uint8_t, Channels>{255, 255, 255, 255}));
}

TEST_F(Season1KeepScreen, TheCountdownIsTheMockupsGold)
{
    EXPECT_EQ(InkOf("Vuelve a 1920 x 1080 en 15 s."), (std::array<std::uint8_t, Channels>{214, 196, 150, 255}));
}

// A piece of the frame: the size of its art, and the texels it covers, as the mockup's Window lays them.
struct FramePiece
{
    std::string_view name;
    glm::ivec2 art;
    glm::vec4 texels;
};

void PrintTo(const FramePiece& piece, std::ostream* out)
{
    *out << piece.name;
}

class Season1KeepScreenFrame : public Season1KeepScreen, public ::testing::WithParamInterface<FramePiece>
{
};

TEST_P(Season1KeepScreenFrame, EachPieceIsWhereTheMockupPutsIt)
{
    const std::vector<Bounds> pieces = TexturedBounds(m_list, m_store, GetParam().art);
    ASSERT_FALSE(pieces.empty());
    Bounds covered;
    for (const Bounds& piece : pieces)
    {
        covered.min = glm::min(covered.min, piece.min);
        covered.max = glm::max(covered.max, piece.max);
    }

    ExpectCovers(covered, KeepTopLeft(), GetParam().texels);
}

// op1_stone tiled inside a 3-texel border, op2_back1 and op1_back2 across the top and the bottom, and op1_back3 and
// op1_back4 (both 5 × 8) down the sides between them.
INSTANTIATE_TEST_SUITE_P(Season1Options, Season1KeepScreenFrame,
                         ::testing::Values(FramePiece{"Stone", {128, 128}, {3.0f, 3.0f, 247.0f, 137.0f}},
                                           FramePiece{"Top", {213, 65}, {0.0f, 0.0f, 250.0f, 65.0f}},
                                           FramePiece{"Bottom", {213, 43}, {0.0f, 97.0f, 250.0f, 140.0f}},
                                           FramePiece{"Sides", {5, 8}, {0.0f, 65.0f, 250.0f, 97.0f}}),
                         [](const ::testing::TestParamInfo<FramePiece>& piece)
                         { return std::string(piece.param.name); });

// Its letters are the panel's: the title's, the panel's for the question and the buttons, the small lines' for the
// countdown.
class Season1KeepScreenLetters : public Season1KeepScreen, public ::testing::WithParamInterface<MockupLetters>
{
protected:
    void SetUp() override
    {
        m_scale.emplace(GetParam().percent);
        Season1KeepScreen::SetUp();
    }

    std::optional<Tests::ScopedInterfaceScale> m_scale;
};

TEST_P(Season1KeepScreenLetters, TheLettersAreTheMockupsSize)
{
    const std::map<std::string, int> expected{
        {"Pantalla", GetParam().title},
        {"¿Mantener esta resolución?", GetParam().normal},
        {"Vuelve a 1920 x 1080 en 15 s.", GetParam().small},
        {"Mantener", GetParam().normal},
        {"Volver", GetParam().normal},
    };
    std::map<std::string, int> drawn;
    for (const auto& [text, em] : expected)
    {
        const auto found = m_ems.find(text);
        drawn[text] = found == m_ems.end() ? 0 : found->second;
    }

    EXPECT_EQ(drawn, expected);
}

INSTANTIATE_TEST_SUITE_P(
    Season1Options, Season1KeepScreenLetters,
    ::testing::Values(MockupLetters{.percent = 75, .title = 17, .normal = 16, .small = 15, .glow = 12},
                      MockupLetters{.percent = 100, .title = 22, .normal = 21, .small = 20, .glow = 16},
                      MockupLetters{.percent = 150, .title = 22, .normal = 21, .small = 20, .glow = 16}),
    [](const ::testing::TestParamInfo<MockupLetters>& letters) { return std::format("At{}", letters.param.percent); });

class Season1KeepScreenModes : public Season1KeepScreen, public ::testing::WithParamInterface<int>
{
};

// The question names the display mode it goes back to as the panel does, when only the mode changed.
TEST_P(Season1KeepScreenModes, TheQuestionNamesTheModeBefore)
{
    constexpr std::array<Worded, 3> Modes{
        {{"Ventana", "Windowed"}, {"Sin bordes", "Borderless"}, {"Pantalla completa", "Fullscreen"}}};
    const Worded& mode = Modes[static_cast<std::size_t>(GetParam())];
    Gui::GuiModel model{std::string(KeepScreenModelName)};
    const KeepScreen keep{model,
                          {.before = {1920, 1080},
                           .after = {1920, 1080},
                           .beforeMode = GetParam(),
                           .afterMode = (GetParam() + 1) % 3,
                           .saved = {}},
                          m_target,
                          m_log};
    const auto window = m_host->Open(KeepWindow, model);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    const Gui::WindowId first = std::exchange(m_window, window.Value());

    Draw();

    EXPECT_TRUE(Drew(std::format("Vuelve a {} en 15 s.", mode.spanish)));
    m_host->SetLanguage(English);
    Draw();
    EXPECT_TRUE(Drew(std::format("Back to {} in 15 s.", mode.english)));
    m_host->Close(std::exchange(m_window, first));
}

INSTANTIATE_TEST_SUITE_P(Season1Options, Season1KeepScreenModes, ::testing::Values(0, 1, 2));

// WritesThePictures leaves its PNG files in the folder this names, made when missing; without it the test is skipped.
// The others are optional: a folder with the game's captures to draw the windows over (juego-75.png, juego-100.png,
// juego-150.png at 1920 × 1080; juego-1600x900-100.png and the like at another size; the page where one is missing),
// and the font file (the captures' [Video] FontFile).
constexpr const char* PicturesVariable = "MU_GUI_PICTURES";
constexpr const char* CapturesVariable = "MU_GUI_PICTURES_CAPTURES";
constexpr const char* FontVariable = "MU_GUI_PICTURES_FONT";
constexpr std::string_view DefaultFont = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
// The mockup sheets' page, under the panel where there is no capture.
constexpr std::array<std::uint8_t, 4> Page{17, 18, 20, 255};
constexpr int Opaque = 255;

struct Picture
{
    std::string name;
    int percent = 100;
    OptionsView view;
    // A texel clicked before the picture is taken, as the player opens a list (at 100 % only).
    std::optional<glm::vec2> click{};
    // What the panel opened with, when what it shows still waits for Aceptar.
    std::optional<OptionsView> opened{};
    // The panel, or the question after a new screen.
    std::string_view window = OptionsWindow;
    Core::PixelSize screen = FullHd;
    std::string_view language = MockupLanguage;
    // False over OpenGL, which draws no experimental graphics.
    bool rendererDraws = true;
};

// The mockup's question: 1920 x 1080 accepted as 1600 x 900, 12 seconds left.
constexpr Core::PixelSize SixteenByNine{1600, 900};
constexpr Core::Duration KeepPictureElapsed = std::chrono::seconds{3};

// fullHdSize indexes 1920 x 1080, the screen, and hdSize 1280 x 720, another resolution chosen.
std::vector<Picture> Pictures(int fullHdSize, int hdSize)
{
    OptionsView pantalla;
    pantalla.resolution = fullHdSize;
    pantalla.displayMode = 1;
    std::vector<Picture> pictures;
    for (const int percent : {75, 100, 150})
    {
        OptionsView view = pantalla;
        view.interfaceSize = percent;
        pictures.push_back({.name = std::format("opciones-pantalla-{}", percent), .percent = percent, .view = view});
    }
    // The widest value a field can show, which the arrow must not touch.
    OptionsView fullScreen = pantalla;
    fullScreen.displayMode = 2;
    pictures.push_back({.name = "opciones-pantalla-completa-100", .view = fullScreen});
    OptionsView chosen = pantalla;
    chosen.resolution = hdSize;
    chosen.interfaceSize = Render::MaxInterfaceScalePercent;
    pictures.push_back(
        {.name = "opciones-pantalla-150-otra-resolucion", .percent = Render::MaxInterfaceScalePercent, .view = chosen});
    pictures.push_back({.name = "opciones-lista-100", .view = pantalla, .click = ResolutionField});
    OptionsView graficos = pantalla;
    graficos.tab = static_cast<int>(OptionsTab::Graficos);
    graficos.renderScale = 75;
    graficos.sharpness = 50;
    pictures.push_back({.name = "opciones-graficos-100", .view = graficos});
    OptionsView sonido = pantalla;
    sonido.tab = static_cast<int>(OptionsTab::Sonido);
    sonido.volume = 7;
    pictures.push_back({.name = "opciones-sonido-100", .view = sonido});
    OptionsView juego = pantalla;
    juego.tab = static_cast<int>(OptionsTab::Juego);
    pictures.push_back({.name = "opciones-juego-100", .view = juego});
    OptionsView spanish = juego;
    spanish.language = 1;
    pictures.push_back({.name = "opciones-idioma-es-100", .view = spanish, .click = LanguageField});
    pictures.push_back({.name = "opciones-idioma-en-100", .view = juego, .click = LanguageField, .language = English});
    OptionsView experimental = pantalla;
    experimental.tab = static_cast<int>(OptionsTab::Experimental);
    pictures.push_back({.name = "opciones-experimental-apagado-100", .view = experimental});
    pictures.push_back({.name = "opciones-experimental-opengl-100", .view = experimental, .rendererDraws = false});
    experimental.modernGraphics = true;
    for (const int percent : {75, 100, 150})
    {
        pictures.push_back(
            {.name = std::format("opciones-experimental-{}", percent), .percent = percent, .view = experimental});
    }
    pictures.push_back({.name = "opciones-experimental-en-100", .view = experimental, .language = English});
    // An interface size past the screen's top and the sounds turned on, which wait for the next start: the hint and
    // the restart line together, before Aceptar.
    OptionsView reiniciar = pantalla;
    reiniciar.interfaceSize = Render::MaxInterfaceScalePercent;
    OptionsView soundsOff = reiniciar;
    soundsOff.sounds = false;
    pictures.push_back({.name = "opciones-reiniciar-100", .view = reiniciar, .opened = soundsOff});
    for (const int percent : {75, 100, 150})
    {
        pictures.push_back({.name = std::format("mantener-1600x900-{}", percent),
                            .percent = percent,
                            .view = {},
                            .window = KeepWindow,
                            .screen = SixteenByNine});
    }
    return pictures;
}

Render::Frame::RasterizerFactory FontFile(std::filesystem::path font)
{
    return [font = std::move(font)](const Render::ScreenLayout& layout)
               -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    {
        auto opened = Render::Text::FreeTypeRasterizer::Open(font, std::nullopt, layout);
        if (!opened.HasValue())
            return Core::Unexpected(opened.Error());
        return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::move(opened).Value());
    };
}

// The same font at the pixels per em a skin's mu-letter-size asks for.
Render::Text::SizedRasterizerFactory SizedFontFile(std::filesystem::path font)
{
    return [font = std::move(font)](
               int pixelsPerEm) -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    {
        auto opened = Render::Text::FreeTypeRasterizer::OpenAtEm(font, std::nullopt, pixelsPerEm);
        if (!opened.HasValue())
            return Core::Unexpected(opened.Error());
        return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::move(opened).Value());
    };
}

// Where the real font's letters fall: the panel drawn at an interface size with DejaVu Sans (the pictures' font, the
// mockup's), each text found on the draw list by the size of its texture. Skipped without the font file.
struct Span
{
    float left = 0.0f;
    float right = 0.0f;
    float top = 0.0f;
    float bottom = 0.0f;

    [[nodiscard]] float Middle() const
    {
        return (left + right) / 2.0f;
    }
    [[nodiscard]] bool OverlapsRows(const Span& other) const
    {
        return top < other.bottom && other.top < bottom;
    }
};

// The golds the arrows are drawn in, and the alpha of a list's selected row, as the mu-rects' premultiplied bytes.
constexpr std::uint32_t ArrowGold = 0xff5eb2e0;
constexpr std::uint32_t SelectedAlpha = 120;
constexpr std::uint32_t AlphaShift = 24;
// The room between a text and what lies after it, in pixels.
constexpr float TextMargin = 3.0f;
// The panel's art in texels: its width, and a button's bevel.
constexpr float PanelTexels = 360.0f;
constexpr float BevelTexels = 6.0f;
// Where the rows' controls begin (the labels end before it) and where the first row does, in texels.
constexpr float ControlsLeftTexels = 190.0f;
constexpr float FirstRowTexels = 70.0f;
constexpr float RowTexels = 27.0f;
// The item glow's buttons: the first starts here, each is this wide, and one starts this far after the last.
constexpr float GlowFirstTexel = 192.0f;
constexpr float GlowTexels = 26.0f;
constexpr float GlowPitchTexels = 29.0f;

class Season1OptionsFit : public ::testing::TestWithParam<MockupLetters>
{
protected:
    void SetUp() override
    {
        m_font = Core::ReadEnvironmentVariable(FontVariable).value_or(std::string(DefaultFont));
        if (!std::filesystem::exists(m_font))
            GTEST_SKIP() << m_font << " is missing: " << FontVariable << " names the font";
        m_scale.emplace(GetParam().percent);
    }

    // A host with the real letters, in `language`.
    void MakeTheHost(std::string_view language)
    {
        m_list.ClearCommands();
        m_keep.reset();
        m_panel.reset();
        m_host.reset();
        auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = m_store,
                                                          .clock = m_clock,
                                                          .log = m_log,
                                                          .dataRoot = Tests::RepoDataDir(),
                                                          .skins = m_skins.emplace(InterfaceRoot()),
                                                          .fonts = FontFile(m_font),
                                                          .letters = SizedFontFile(m_font)},
                                         FullHd);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        m_host->SetLanguage(language);
    }

    void Show(const OptionsView& view, std::string_view language = MockupLanguage)
    {
        ASSERT_NO_FATAL_FAILURE(MakeTheHost(language));
        m_model.emplace(std::string(OptionsModelName));
        m_panel.emplace(*m_model, view, view, m_sizes, FullHd, m_target, m_log);
        DrawTheWindow(OptionsWindow);
    }

    void ShowTheQuestion(std::string_view language)
    {
        ASSERT_NO_FATAL_FAILURE(MakeTheHost(language));
        m_model.emplace(std::string(KeepScreenModelName));
        m_keep.emplace(*m_model, ToSixteenByNine(), m_target, m_log);
        DrawTheWindow(KeepWindow);
    }

    void DrawTheWindow(std::string_view name)
    {
        const auto window = m_host->Open(name, *m_model);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        m_host->Update();
        m_host->Render(window.Value(), Render::ScreenLayout::For(FullHd).Transform(Render::Canvas::Hud), m_list);
        m_frame = DrawnBounds(m_list);
    }

    // Pixels of one texel of the art, at this interface size.
    [[nodiscard]] float Texel() const
    {
        return (m_frame.max.x - m_frame.min.x) / (m_keep.has_value() ? KeepTexels.x : PanelTexels);
    }
    // y in pixels of a texel from the panel's top.
    [[nodiscard]] float TexelY(float texel) const
    {
        return m_frame.min.y + texel * Texel();
    }
    // x in pixels of a texel from the panel's left.
    [[nodiscard]] float TexelX(float texel) const
    {
        return m_frame.min.x + texel * Texel();
    }

    [[nodiscard]] Span SpanOf(const Render::GuiDrawCommand& command) const
    {
        Span span{std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(),
                  std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest()};
        for (const Render::GuiVertex& vertex : m_list.Vertices(command.mesh))
        {
            span.left = std::min(span.left, vertex.position.x + command.translation.x);
            span.right = std::max(span.right, vertex.position.x + command.translation.x);
            span.top = std::min(span.top, vertex.position.y + command.translation.y);
            span.bottom = std::max(span.bottom, vertex.position.y + command.translation.y);
        }
        return span;
    }

    // The quads drawn with a texture of these pixels.
    [[nodiscard]] std::vector<Span> TexturedAs(int width, int height) const
    {
        std::vector<Span> found;
        for (const Render::GuiDrawCommand& command : m_list.Commands())
        {
            const auto texture = command.texture ? m_store.Find(*command.texture) : std::nullopt;
            if (texture && texture->texture.width == width && texture->texture.height == height)
                found.push_back(SpanOf(command));
        }
        return found;
    }

    // The quads of `utf8` at `pixelsPerEm`: a text is one texture as wide as its letters, as tall as the em's cell.
    [[nodiscard]] std::vector<Span> TextQuads(std::string_view utf8, int pixelsPerEm) const
    {
        const auto letters = Render::Text::FreeTypeRasterizer::OpenAtEm(m_font, std::nullopt, pixelsPerEm);
        if (!letters.HasValue())
        {
            ADD_FAILURE() << letters.Error();
            return {};
        }
        const Render::Text::TextExtent extent = letters.Value()->Measure(Render::Text::FontKind::Normal, utf8);
        return TexturedAs(extent.width, extent.height);
    }

    // The one quad of `utf8` at the panel's letters in the controls of row `row`, right of the labels.
    [[nodiscard]] Span TextOf(std::string_view utf8, int row) const
    {
        std::vector<Span> quads = TextQuads(utf8, GetParam().normal);
        const float rowTop = TexelY(FirstRowTexels + static_cast<float>(row) * RowTexels);
        const float rowBottom = rowTop + RowTexels * Texel();
        std::erase_if(quads, [&](const Span& quad)
                      { return quad.left < TexelX(ControlsLeftTexels) || quad.top < rowTop || quad.top >= rowBottom; });
        EXPECT_EQ(quads.size(), 1u) << utf8;
        return quads.empty() ? Span{} : quads.front();
    }

    // The one quad of `utf8` whose middle is inside `box`, a rectangle of texels from the window's top left.
    [[nodiscard]] Span TextInside(std::string_view utf8, int pixelsPerEm, glm::vec4 box) const
    {
        std::vector<Span> quads = TextQuads(utf8, pixelsPerEm);
        std::erase_if(quads,
                      [&](const Span& quad)
                      {
                          const float middle = (quad.top + quad.bottom) / 2.0f;
                          return quad.Middle() < TexelX(box.x) || quad.Middle() > TexelX(box.z) ||
                                 middle < TexelY(box.y) || middle > TexelY(box.w);
                      });
        EXPECT_EQ(quads.size(), 1u) << utf8;
        return quads.empty() ? Span{} : quads.front();
    }

    // That it is whole between the sides of the box, less `margin` texels on each. Letters stand on whole pixels.
    void ExpectAcross(std::string_view utf8, int pixelsPerEm, glm::vec4 box, float margin) const
    {
        const Span text = TextInside(utf8, pixelsPerEm, box);
        EXPECT_GE(text.left, std::floor(TexelX(box.x + margin))) << utf8;
        EXPECT_LE(text.right, std::ceil(TexelX(box.z - margin))) << utf8;
    }

    // The solid quads of a color, by their vertices' premultiplied bytes.
    [[nodiscard]] std::vector<Span> SolidWhere(bool (*wanted)(std::uint32_t)) const
    {
        std::vector<Span> found;
        for (const Render::GuiDrawCommand& command : m_list.Commands())
        {
            const std::span<const Render::GuiVertex> vertices = m_list.Vertices(command.mesh);
            if (!command.texture && !vertices.empty() && wanted(Tests::PackedBytesOf(vertices.front().color)))
                found.push_back(SpanOf(command));
        }
        return found;
    }

    // The room between the right of `text` and the gold arrow of its field, which the text's rows run past.
    [[nodiscard]] float RoomBeforeTheArrow(const Span& text) const
    {
        float arrow = std::numeric_limits<float>::max();
        for (const Span& gold : SolidWhere([](std::uint32_t color) { return color == ArrowGold; }))
        {
            if (gold.OverlapsRows(text) && gold.left >= text.Middle())
                arrow = std::min(arrow, gold.left);
        }
        return arrow - text.right;
    }

    // The room between the right of `utf8` in the list's selected row and the right of the row's highlight. The field's
    // own text has the same pixels: the row's is the one inside the highlight.
    [[nodiscard]] float RoomInTheSelectedRow(std::string_view utf8) const
    {
        const std::vector<Span> rows =
            SolidWhere([](std::uint32_t color) { return (color >> AlphaShift) == SelectedAlpha; });
        EXPECT_EQ(rows.size(), 1u) << utf8;
        if (rows.size() != 1)
            return 0.0f;
        for (const Span& text : TextQuads(utf8, GetParam().normal))
        {
            if (text.OverlapsRows(rows.front()) && text.Middle() > rows.front().left &&
                text.Middle() < rows.front().right)
                return rows.front().right - text.right;
        }
        ADD_FAILURE() << utf8 << " is not drawn in the selected row";
        return 0.0f;
    }

    std::optional<Tests::ScopedInterfaceScale> m_scale;
    std::filesystem::path m_font;
    std::vector<Platform::Resolution> m_sizes = Platform::ValidResolutions({});
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    std::optional<Gui::FolderSkinFiles> m_skins;
    Render::GuiDrawList m_list;
    CountingTarget m_target;
    Bounds m_frame;
    std::optional<Gui::GuiModel> m_model;
    std::optional<OptionsPanel> m_panel;
    std::optional<KeepScreen> m_keep;
    std::unique_ptr<Gui::GuiHost> m_host;
};

// A value a field or a list can show, its row, the dropdown that lists it and the view that has it.
struct Shown
{
    std::string text;
    int row = 0;
    OptionsView view;
    std::string dropdown;
};

Shown ShownBy(std::string text, OptionsTab tab, int row, std::string dropdown,
              const std::function<void(OptionsView&)>& set)
{
    Shown shown{.text = std::move(text), .row = row, .view = {}, .dropdown = std::move(dropdown)};
    shown.view.tab = static_cast<int>(tab);
    set(shown.view);
    return shown;
}

// The resolutions and the languages are the same in every language.
std::vector<Shown> EveryName(std::span<const Platform::Resolution> sizes)
{
    std::vector<Shown> values;
    for (std::size_t index = 0; index < sizes.size(); ++index)
    {
        values.push_back(ShownBy(std::format("{} x {}", sizes[index].width, sizes[index].height), OptionsTab::Pantalla,
                                 0, "resolution",
                                 [index](OptionsView& view) { view.resolution = static_cast<int>(index); }));
    }
    for (const int language : {0, 1})
    {
        constexpr std::array<std::string_view, 2> Names{"English", "Español"};
        values.push_back(ShownBy(std::string(Names[static_cast<std::size_t>(language)]), OptionsTab::Juego, 3,
                                 "language", [language](OptionsView& view) { view.language = language; }));
    }
    return values;
}

std::vector<Shown> EveryWord(std::string_view language)
{
    std::vector<Shown> values;
    const auto word = [language](std::string_view spanish, std::string_view english)
    { return std::string(language == English ? english : spanish); };
    for (const int mode : {0, 1, 2})
    {
        const std::array Modes{word("Ventana", "Windowed"), word("Sin bordes", "Borderless"),
                               word("Pantalla completa", "Fullscreen")};
        values.push_back(ShownBy(Modes[static_cast<std::size_t>(mode)], OptionsTab::Pantalla, 1, "displayMode",
                                 [mode](OptionsView& view) { view.displayMode = mode; }));
    }
    for (const bool on : {true, false})
    {
        values.push_back(ShownBy(on ? word("Activada", "On") : word("Desactivada", "Off"), OptionsTab::Pantalla, 3,
                                 "vsync", [on](OptionsView& view) { view.vsync = on; }));
    }
    for (const int fps : {0, 30, 60, 120, 144, 240})
    {
        values.push_back(ShownBy(fps == 0 ? word("Sin límite", "No limit") : std::format("{} FPS", fps),
                                 OptionsTab::Pantalla, 4, "fpsLimit",
                                 [fps](OptionsView& view) { view.fpsLimit = fps; }));
    }
    for (const int dragons : {0, 1, 2})
    {
        const std::array Names{word("Automático", "Automatic"), word("Visibles", "Shown"), word("Ocultos", "Hidden")};
        values.push_back(ShownBy(Names[static_cast<std::size_t>(dragons)], OptionsTab::Juego, 2, "barDragons",
                                 [dragons](OptionsView& view) { view.barDragons = dragons; }));
    }
    return values;
}

// The values with the language each is shown in.
std::vector<std::pair<std::string_view, Shown>> EveryFieldValue(std::span<const Platform::Resolution> sizes)
{
    std::vector<std::pair<std::string_view, Shown>> values;
    for (Shown& name : EveryName(sizes))
        values.emplace_back(MockupLanguage, std::move(name));
    for (const std::string_view language : BothLanguages)
    {
        for (Shown& word : EveryWord(language))
            values.emplace_back(language, std::move(word));
    }
    return values;
}

// The gold arrow stays where it is: every value a field can show ends before it, at each interface size.
TEST_P(Season1OptionsFit, EveryValueOfAFieldEndsBeforeItsArrow)
{
    for (const auto& [language, value] : EveryFieldValue(m_sizes))
    {
        ASSERT_NO_FATAL_FAILURE(Show(value.view, language));

        EXPECT_GE(RoomBeforeTheArrow(TextOf(value.text, value.row)), TextMargin) << value.text;
    }
}

// The lists' rows hold the same values, inside the selected row's highlight.
TEST_P(Season1OptionsFit, EveryValueOfAListEndsInsideItsRow)
{
    for (auto& [language, value] : EveryFieldValue(m_sizes))
    {
        value.view.dropdown = value.dropdown;
        ASSERT_NO_FATAL_FAILURE(Show(value.view, language));

        EXPECT_GE(RoomInTheSelectedRow(value.text), TextMargin) << value.text;
    }
}

// Where the label `index` of a tab has to fit, in texels: a row each, and Experimental's two to a row after the first.
glm::vec4 LabelRoom(OptionsTab tab, std::size_t index)
{
    constexpr float LabelsLeftTexels = 26.0f;
    constexpr float FirstCheckTexels = 150.0f;
    constexpr float SecondLabelTexels = 194.0f;
    constexpr float SecondCheckTexels = 318.0f;
    const bool experimental = tab == OptionsTab::Experimental;
    const std::size_t row = experimental ? (index + 1) / 2 : index;
    const float top = FirstRowTexels + static_cast<float>(row) * RowTexels;
    if (!experimental)
        return {LabelsLeftTexels, top, ControlsLeftTexels, top + RowTexels};
    if (index == 0)
        return {LabelsLeftTexels, top, SecondCheckTexels, top + RowTexels};
    return index % 2 == 1 ? glm::vec4{LabelsLeftTexels, top, FirstCheckTexels, top + RowTexels}
                          : glm::vec4{SecondLabelTexels, top, SecondCheckTexels, top + RowTexels};
}

// The labels start at the panel's left margin and end before the controls, in both languages.
TEST_P(Season1OptionsFit, EveryLabelEndsBeforeItsControl)
{
    for (const std::string_view language : BothLanguages)
    {
        for (const TabRows& tab : EveryTab())
        {
            ASSERT_NO_FATAL_FAILURE(Show(TabView(tab.tab), language));
            for (std::size_t label = 0; label < tab.labels.size(); ++label)
                ExpectAcross(tab.labels[label].In(language), GetParam().normal, LabelRoom(tab.tab, label), 0.0f);
        }
    }
}

// A tab or a button holds its name inside its bevel, in both languages.
TEST_P(Season1OptionsFit, TheTabsAndTheButtonsHoldTheirNames)
{
    constexpr std::array<Worded, 5> TabNames{
        {{"Pantalla", "Display"}, {"Gráficos", "Graphics"}, {"Sonido", "Sound"}, {"Juego", "Game"}, {"Beta", "Beta"}}};
    constexpr std::array<Worded, 2> ButtonNames{{{"Aceptar", "OK"}, {"Cancelar", "Cancel"}}};
    // The left and the right of each tab, in texels.
    constexpr std::array<glm::vec2, TabNames.size()> Tabs{
        {{23.0f, 89.0f}, {93.0f, 163.0f}, {167.0f, 225.0f}, {229.0f, 283.0f}, {287.0f, 337.0f}}};
    constexpr float TabsTopTexels = 36.0f;
    for (const std::string_view language : BothLanguages)
    {
        ASSERT_NO_FATAL_FAILURE(Show(FullHdView(), language));
        for (std::size_t tab = 0; tab < TabNames.size(); ++tab)
            ExpectAcross(TabNames[tab].In(language), GetParam().normal,
                         {Tabs[tab].x, TabsTopTexels, Tabs[tab].y, TabsBottomTexels}, BevelTexels);
        for (std::size_t button = 0; button < ButtonNames.size(); ++button)
            ExpectAcross(ButtonNames[button].In(language), GetParam().normal, PanelButtons[button], BevelTexels);
    }
}

// The question after a new screen holds its texts, and its buttons theirs, in both languages.
TEST_P(Season1OptionsFit, TheQuestionHoldsItsTexts)
{
    constexpr std::array<Worded, 2> ButtonNames{{{"Mantener", "Keep"}, {"Volver", "Go back"}}};
    constexpr Worded Question{"¿Mantener esta resolución?", "Keep this resolution?"};
    constexpr Worded Countdown{"Vuelve a 1920 x 1080 en 15 s.", "Back to 1920 x 1080 in 15 s."};
    constexpr glm::vec4 Whole{0.0f, 0.0f, KeepTexels.x, KeepTexels.y};
    for (const std::string_view language : BothLanguages)
    {
        ASSERT_NO_FATAL_FAILURE(ShowTheQuestion(language));
        ExpectAcross(Question.In(language), GetParam().normal, Whole, BevelTexels);
        ExpectAcross(Countdown.In(language), GetParam().small, Whole, BevelTexels);
        for (std::size_t button = 0; button < ButtonNames.size(); ++button)
            ExpectAcross(ButtonNames[button].In(language), GetParam().normal, KeepButtons[button], BevelTexels);
    }
}

// The art of a slider's track, whose texture is 98 × 13 pixels, and the width every slider has in texels.
constexpr int TrackTextureWidth = 98;
constexpr int TrackTextureHeight = 13;
constexpr float SliderTexels = 88.0f;
constexpr float WidthTolerance = 1.0f;

// The tracks of a tab's sliders (a tab without fields draws no other quad of that texture), by their row.
std::map<int, Span> TracksByRow(const std::vector<Span>& quads)
{
    std::map<int, Span> tracks;
    for (const Span& quad : quads)
    {
        const int row = static_cast<int>(quad.top);
        const auto [at, added] = tracks.try_emplace(row, quad);
        if (!added)
        {
            at->second.left = std::min(at->second.left, quad.left);
            at->second.right = std::max(at->second.right, quad.right);
        }
    }
    return tracks;
}

struct SliderTab
{
    OptionsTab tab;
    std::size_t sliders = 0;
};

// Every slider of the panel is as wide as the interface size's, 88 texels, whatever its art.
TEST_P(Season1OptionsFit, EverySliderIsTheSameWidth)
{
    for (const SliderTab& slider : {SliderTab{OptionsTab::Graficos, 2}, SliderTab{OptionsTab::Sonido, 1}})
    {
        OptionsView view;
        view.tab = static_cast<int>(slider.tab);
        ASSERT_NO_FATAL_FAILURE(Show(view));

        const std::map<int, Span> tracks = TracksByRow(TexturedAs(TrackTextureWidth, TrackTextureHeight));
        EXPECT_EQ(tracks.size(), slider.sliders);
        for (const auto& [row, track] : tracks)
            EXPECT_NEAR(track.right - track.left, SliderTexels * Texel(), WidthTolerance) << row;
    }
}

// A slider's value, at its widest, starts after the track, at each interface size.
TEST_P(Season1OptionsFit, ASlidersValueStartsAfterItsTrack)
{
    OptionsView view;
    view.tab = static_cast<int>(OptionsTab::Graficos);
    view.renderScale = 100;
    view.sharpness = 100;
    ASSERT_NO_FATAL_FAILURE(Show(view));

    const std::map<int, Span> tracks = TracksByRow(TexturedAs(TrackTextureWidth, TrackTextureHeight));
    ASSERT_EQ(tracks.size(), 2u);
    const auto row = [&](int index) { return std::next(tracks.begin(), index)->second; };
    EXPECT_GE(TextOf("100 %", 0).left - row(0).right, TextMargin);
    EXPECT_GE(TextOf("100", 1).left - row(1).right, TextMargin);
}

// The item glow's numbers sit inside their buttons' bevels: the buttons start at texel 192, 26 texels wide, every 29.
TEST_P(Season1OptionsFit, EachGlowNumberIsInsideItsButtonsBevel)
{
    OptionsView view;
    view.tab = static_cast<int>(OptionsTab::Graficos);
    ASSERT_NO_FATAL_FAILURE(Show(view));

    constexpr std::array<std::string_view, 5> Numbers{"5", "7", "9", "11", "13"};
    for (std::size_t button = 0; button < Numbers.size(); ++button)
    {
        const float left = TexelX(GlowFirstTexel + static_cast<float>(button) * GlowPitchTexels + BevelTexels);
        const float right =
            TexelX(GlowFirstTexel + static_cast<float>(button) * GlowPitchTexels + GlowTexels - BevelTexels);
        // Smaller than the panel's letters; found in either size, so that the panel's own size shows what it overflows.
        std::vector<Span> quads = TextQuads(Numbers[button], GetParam().glow);
        std::ranges::copy(TextQuads(Numbers[button], GetParam().normal), std::back_inserter(quads));
        const auto inside = std::ranges::find_if(quads, [&](const Span& quad)
                                                 { return quad.Middle() > left && quad.Middle() < right; });
        ASSERT_NE(inside, quads.end()) << Numbers[button];
        EXPECT_GE(inside->left, left) << Numbers[button];
        EXPECT_LE(inside->right, right) << Numbers[button];
    }
}

INSTANTIATE_TEST_SUITE_P(
    Season1Options, Season1OptionsFit,
    ::testing::Values(MockupLetters{.percent = 75, .title = 17, .normal = 16, .small = 15, .glow = 12},
                      MockupLetters{.percent = 100, .title = 22, .normal = 21, .small = 20, .glow = 16},
                      MockupLetters{.percent = 150, .title = 22, .normal = 21, .small = 20, .glow = 16}),
    [](const ::testing::TestParamInfo<MockupLetters>& letters) { return std::format("At{}", letters.param.percent); });

std::string CaptureName(Core::PixelSize screen, int percent)
{
    if (screen == FullHd)
        return std::format("juego-{}.png", percent);
    return std::format("juego-{}x{}-{}.png", screen.width, screen.height, percent);
}

// The capture of `screen` at `percent` as RGBA rows from the top, or the page if the folder has none.
std::vector<std::uint8_t> Capture(Core::PixelSize screen, int percent)
{
    const auto pixels = static_cast<std::size_t>(screen.width) * static_cast<std::size_t>(screen.height);
    std::vector<std::uint8_t> picture(pixels * Channels);
    for (std::size_t pixel = 0; pixel < pixels; ++pixel)
        std::ranges::copy(Page, picture.begin() + static_cast<std::ptrdiff_t>(pixel * Channels));
    const std::optional<std::string> folder = Core::ReadEnvironmentVariable(CapturesVariable);
    if (!folder)
        return picture;
    const std::string file = (std::filesystem::path(*folder) / CaptureName(screen, percent)).string();
    if (!std::filesystem::exists(file))
        return picture;
    SDL_Surface* loaded = SDL_LoadPNG(file.c_str());
    SDL_Surface* rgba = loaded != nullptr ? SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32) : nullptr;
    SDL_DestroySurface(loaded);
    if (rgba == nullptr || rgba->w != screen.width || rgba->h != screen.height)
    {
        ADD_FAILURE() << file << " is not a " << screen.width << " x " << screen.height << " PNG";
        SDL_DestroySurface(rgba);
        return picture;
    }
    const auto row = static_cast<std::size_t>(screen.width) * Channels;
    const auto* bytes = static_cast<const std::uint8_t*>(rgba->pixels);
    for (std::size_t y = 0; y < static_cast<std::size_t>(screen.height); ++y)
        std::copy_n(bytes + y * static_cast<std::size_t>(rgba->pitch), row,
                    picture.begin() + static_cast<std::ptrdiff_t>(y * row));
    SDL_DestroySurface(rgba);
    return picture;
}

// The window's premultiplied pixels, rows from the bottom as GL reads them, over `picture`'s rows from the top.
void DrawOver(const std::vector<Render::Gl::Rgba8>& panel, Core::PixelSize screen, std::vector<std::uint8_t>& picture)
{
    const auto width = static_cast<std::size_t>(screen.width);
    const auto height = static_cast<std::size_t>(screen.height);
    for (std::size_t y = 0; y < height; ++y)
    {
        for (std::size_t x = 0; x < width; ++x)
        {
            const Render::Gl::Rgba8 over = panel[(height - 1 - y) * width + x];
            const std::array<std::uint8_t, 3> color{over.red, over.green, over.blue};
            std::uint8_t* under = picture.data() + (y * width + x) * Channels;
            for (std::size_t channel = 0; channel < color.size(); ++channel)
                under[channel] =
                    static_cast<std::uint8_t>(color[channel] + under[channel] * (Opaque - over.alpha) / Opaque);
        }
    }
}

void WritePng(const std::filesystem::path& file, Core::PixelSize screen, std::vector<std::uint8_t>& picture)
{
    SDL_Surface* surface = SDL_CreateSurfaceFrom(screen.width, screen.height, SDL_PIXELFORMAT_RGBA32, picture.data(),
                                                 screen.width * static_cast<int>(Channels));
    ASSERT_NE(surface, nullptr);
    EXPECT_TRUE(SDL_SavePNG(surface, file.string().c_str())) << file;
    SDL_DestroySurface(surface);
}

// The model of `picture`'s window: the panel, its changes waiting since `opened`, or the question with the mockup's
// seconds left.
std::unique_ptr<WindowModel> PictureModel(const Picture& picture, std::span<const Platform::Resolution> sizes,
                                          OptionsTarget& target, Core::Log& log)
{
    if (picture.window == KeepWindow)
    {
        auto keep = std::make_unique<WindowModel>(std::string(KeepScreenModelName));
        keep->keep.emplace(keep->model, ToSixteenByNine(), target, log);
        static_cast<void>(keep->keep->Step(KeepPictureElapsed));
        return keep;
    }
    auto options = std::make_unique<WindowModel>(std::string(OptionsModelName));
    options->options.emplace(options->model, picture.opened.value_or(picture.view), picture.view, sizes, picture.screen,
                             target, log);
    return options;
}

// The window of `picture` drawn by OpenGL's GUI renderer offscreen, as the game would on the Hud canvas.
std::vector<Render::Gl::Rgba8> DrawWindow(const Platform::Sdl::GlFunctions& gl, const Picture& picture,
                                          std::span<const Platform::Resolution> sizes,
                                          const std::filesystem::path& font)
{
    const Tests::ScopedInterfaceScale scale(picture.percent);
    auto framebuffer = Render::Gl::GlFramebuffer::Create(gl, picture.screen.width, picture.screen.height);
    auto renderer = Render::Gl::GlGuiRenderer::Create(gl);
    EXPECT_TRUE(framebuffer.HasValue() && renderer.HasValue());
    if (!framebuffer.HasValue() || !renderer.HasValue())
        return {};
    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Warning};
    Tests::FakeClock clock;
    Render::Gl::TextureTable textures(gl);
    const Gui::FolderSkinFiles skins{InterfaceRoot()};
    Render::GuiDrawList list;
    CountingTarget target;
    // The audio started without the sounds and the music: turned on, they wait for the next start.
    target.audioLive = false;
    target.graphicsLive = picture.rendererDraws;
    const std::unique_ptr<WindowModel> model = PictureModel(picture, sizes, target, log);
    auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = textures,
                                                      .clock = clock,
                                                      .log = log,
                                                      .dataRoot = Tests::RepoDataDir(),
                                                      .skins = skins,
                                                      .fonts = FontFile(font),
                                                      .letters = SizedFontFile(font)},
                                     picture.screen);
    EXPECT_TRUE(host.HasValue()) << (host.HasValue() ? "" : host.Error());
    if (!host.HasValue())
        return {};
    host.Value()->SetLanguage(picture.language);
    const auto window = host.Value()->Open(picture.window, model->model);
    EXPECT_TRUE(window.HasValue()) << (window.HasValue() ? "" : window.Error());
    if (!window.HasValue())
        return {};
    const Render::CanvasTransform hud = Render::ScreenLayout::For(picture.screen).Transform(Render::Canvas::Hud);
    host.Value()->Update();
    host.Value()->Render(window.Value(), hud, list);
    if (picture.click && model->options)
    {
        PressAndRelease(*host.Value(), *picture.click);
        (void)model->options->Step();
        list.ClearCommands();
        host.Value()->Update();
        host.Value()->Render(window.Value(), hud, list);
    }
    renderer.Value().Draw(list, textures, picture.screen);
    EXPECT_TRUE(sink.lines.empty()) << picture.name << ": " << sink.lines.front();
    return framebuffer.Value().ReadPixels();
}

TEST(Season1OptionsPictures, WritesThePictures)
{
    const std::optional<std::string> folder = Core::ReadEnvironmentVariable(PicturesVariable);
    if (!folder)
        GTEST_SKIP() << PicturesVariable << " names no folder";
    const std::filesystem::path font = Core::ReadEnvironmentVariable(FontVariable).value_or(std::string(DefaultFont));
    if (!std::filesystem::exists(font))
        GTEST_SKIP() << font << " is missing: " << FontVariable << " names the font";
    std::filesystem::create_directories(*folder);
    auto context = Tests::GlTestContext::Create();
    ASSERT_TRUE(context.HasValue()) << context.Error();
    const std::vector<Platform::Resolution> sizes = Platform::ValidResolutions({});
    const auto fullHd = std::ranges::find(sizes, Platform::Resolution{FullHd.width, FullHd.height});
    const auto hd = std::ranges::find(sizes, Platform::Resolution{1280, 720});
    ASSERT_NE(fullHd, sizes.end());
    ASSERT_NE(hd, sizes.end());
    for (const Picture& picture :
         Pictures(static_cast<int>(fullHd - sizes.begin()), static_cast<int>(hd - sizes.begin())))
    {
        const std::vector<Render::Gl::Rgba8> window = DrawWindow(context.Value()->Gl(), picture, sizes, font);
        ASSERT_FALSE(window.empty()) << picture.name;
        std::vector<std::uint8_t> drawn = Capture(picture.screen, picture.percent);
        DrawOver(window, picture.screen, drawn);
        WritePng(std::filesystem::path(*folder) / (picture.name + ".png"), picture.screen, drawn);
    }
}
} // namespace
} // namespace Client::GameGui

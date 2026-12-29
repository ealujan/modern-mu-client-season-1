#include "Gui/GuiModel.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/LetterCount.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace Client::Gui
{
void PrintTo(const GuiAction& action, std::ostream* out)
{
    *out << action.name << "(";
    for (const GuiValue& argument : action.arguments)
    {
        std::visit([out](const auto& value) { *out << value << ", "; }, argument);
    }
    *out << ")";
}

namespace
{
using Render::Text::FontKind;

// The middles of prueba.rml's buttons on the 640 × 480 Center canvas, where a dp is a pixel.
constexpr glm::vec2 Aceptar{80.0f, 25.0f};
constexpr glm::vec2 Elegir{110.0f, 25.0f};
constexpr int Letter = 6;
// The middles of escribe.rml's button, checkbox bound by data-value and one by data-checked.
constexpr glm::vec2 Asigna{60.0f, 20.0f};
constexpr glm::vec2 Rango{20.0f, 50.0f};
constexpr glm::vec2 Marca{20.0f, 80.0f};

// A float a little over 0.1, which three decimals cannot tell from it.
const float AfterTenth = std::nextafter(0.1f, 1.0f);

// The bits of the float after `prefix` in a text a document shows.
std::uint32_t BitsAfter(std::string_view text, std::string_view prefix)
{
    if (!text.starts_with(prefix))
    {
        ADD_FAILURE() << text << " does not start with " << prefix;
        return 0;
    }
    text.remove_prefix(prefix.size());
    float value = 0.0f;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    EXPECT_TRUE(error == std::errc{} && end == text.data() + text.size()) << text;
    return std::bit_cast<std::uint32_t>(value);
}

GuiRecord RecordOf(std::string nombre, GuiValue valor)
{
    return GuiRecord{.fields = {{"nombre", std::move(nombre)}, {"valor", std::move(valor)}}};
}

// How wide the list's quads are on the screen: a mu-text's is its text's measure.
float DrawnWidth(const Render::GuiDrawList& list)
{
    float left = std::numeric_limits<float>::max();
    float right = std::numeric_limits<float>::lowest();
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        for (const Render::GuiVertex& vertex : list.Vertices(command.mesh))
        {
            left = std::min(left, vertex.position.x + command.translation.x);
            right = std::max(right, vertex.position.x + command.translation.x);
        }
    }
    return right - left;
}

// Writes down each text it rasterizes: what the season1 document's mu-text shows.
class RecordingFont final : public Render::Text::IGlyphRasterizer
{
public:
    RecordingFont(const Render::ScreenLayout& layout, std::vector<std::string>& texts)
        : m_layout(layout), m_texts(texts)
    {
    }

    [[nodiscard]] Render::Text::TextExtent Measure(FontKind font, std::string_view text) const override
    {
        return {Tests::LetterCount(text) * Letter, Render::Text::FontHeightFor(font, m_layout)};
    }

    void DrawInk(FontKind /*font*/, std::string_view text, int /*firstColumn*/,
                 Render::Text::InkMask /*ink*/) const override
    {
        m_texts.emplace_back(text);
    }

private:
    Render::ScreenLayout m_layout;
    std::vector<std::string>& m_texts;
};

class GuiModelTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_model.Bind("vida", &m_vida);
        m_model.Bind("activo", &m_activo);
        m_model.Bind("nombre", &m_nombre);
        m_model.Bind("lista", &m_lista);
        m_model.Action("aceptar");
        m_model.Action("elegir");
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins,
                                                .fonts = RecordingFonts()},
                                    Render::ReferenceScreen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        auto window = m_host->Open("prueba", m_model);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        m_window = window.Value();
        Draw();
    }

    void Draw()
    {
        m_host->Update();
        DrawOn(m_window, m_list);
    }

    void DrawOn(WindowId window, Render::GuiDrawList& list)
    {
        list.ClearCommands();
        m_host->Render(window, Render::ScreenLayout::For(Render::ReferenceScreen).Transform(Render::Canvas::Center),
                       list);
    }

    void Click(glm::vec2 pixel)
    {
        static_cast<void>(m_host->MouseMove(pixel));
        static_cast<void>(m_host->MouseButton(Input::MouseButton::Left, true));
        static_cast<void>(m_host->MouseButton(Input::MouseButton::Left, false));
    }

    Render::Frame::RasterizerFactory RecordingFonts()
    {
        return [this](const Render::ScreenLayout& layout)
                   -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
        { return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<RecordingFont>(layout, m_texts)); };
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    std::vector<std::string> m_texts;
    // The model and its variable outlive the host's windows; the list outlives the host.
    int m_vida = 10;
    bool m_activo = false;
    std::string m_nombre = "uno";
    std::vector<std::string> m_lista{"uno", "dos"};
    float m_exacto = 0.1f;
    float m_siguiente = AfterTenth;
    float m_redondo = AfterTenth;
    std::vector<GuiRecord> m_registros;
    GuiModel m_model{"prueba"};
    Render::GuiDrawList m_list;
    Render::GuiDrawList m_otherList;
    std::unique_ptr<GuiHost> m_host;
    WindowId m_window{};
};

TEST_F(GuiModelTest, AClickOnABoundActionIsQueuedNotRun)
{
    Click(Aceptar);

    EXPECT_EQ(m_model.TakeActions(), (std::vector<GuiAction>{{.name = "aceptar", .arguments = {}}}));
    EXPECT_TRUE(m_model.TakeActions().empty());
}

TEST_F(GuiModelTest, AnActionsArgumentsComeAsValues)
{
    Click(Elegir);

    const std::vector<GuiValue> arguments{2, std::string("dos"), true, 0.5f};
    EXPECT_EQ(m_model.TakeActions(), (std::vector<GuiAction>{{.name = "elegir", .arguments = arguments}}));
}

TEST_F(GuiModelTest, ChangedFieldsReachTheDocument)
{
    ASSERT_EQ(m_texts, std::vector<std::string>{"10"});

    m_vida = 25;
    m_model.Changed("vida");
    Draw();

    EXPECT_EQ(m_texts, (std::vector<std::string>{"10", "25"}));
}

TEST_F(GuiModelTest, AModelOpenInTwoWindowsChangesInBoth)
{
    const auto other = m_host->Open("prueba", m_model);
    ASSERT_TRUE(other.HasValue()) << other.Error();

    m_vida = 12345;
    m_model.Changed("vida");
    m_host->Update();
    DrawOn(m_window, m_list);
    DrawOn(other.Value(), m_otherList);

    EXPECT_EQ(DrawnWidth(m_list), static_cast<float>(5 * Letter));
    EXPECT_EQ(DrawnWidth(m_otherList), static_cast<float>(5 * Letter));
}

TEST_F(GuiModelTest, ADocumentsAssignmentToAFieldHasNoEffect)
{
    auto window = m_host->Open("escribe", m_model);
    ASSERT_TRUE(window.HasValue()) << window.Error();

    DrawOn(window.Value(), m_otherList);
    Click(Asigna);
    m_host->Update();

    EXPECT_EQ(m_vida, 10);
    EXPECT_TRUE(m_model.TakeActions().empty());
}

TEST_F(GuiModelTest, AnInputBoundByDataValueDoesNotWriteTheField)
{
    auto window = m_host->Open("escribe", m_model);
    ASSERT_TRUE(window.HasValue()) << window.Error();

    DrawOn(window.Value(), m_otherList);
    Click(Rango);
    m_host->Update();

    EXPECT_EQ(m_nombre, "uno");
}

TEST_F(GuiModelTest, ACheckboxBoundByDataCheckedDoesNotWriteTheField)
{
    auto window = m_host->Open("escribe", m_model);
    ASSERT_TRUE(window.HasValue()) << window.Error();

    DrawOn(window.Value(), m_otherList);
    Click(Marca);
    m_host->Update();

    EXPECT_FALSE(m_activo);
}

TEST_F(GuiModelTest, AListFieldShowsAndRefreshesAfterChanged)
{
    auto window = m_host->Open("lista", m_model);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    m_texts.clear();
    DrawOn(window.Value(), m_otherList);
    ASSERT_EQ(m_texts, (std::vector<std::string>{"uno", "dos"}));

    m_lista = {"tres"};
    m_model.Changed("lista");
    m_texts.clear();
    m_host->Update();
    DrawOn(window.Value(), m_otherList);

    EXPECT_EQ(m_texts, std::vector<std::string>{"tres"});
}

// exacto.rml shows 'v ' + each exact field and 'r ' + Bind's: BindExact's float reads back with all its bits, Bind's
// has RmlUi's three decimals.
TEST_F(GuiModelTest, AnExactFloatReadsBackWithAllItsBits)
{
    m_model.BindExact("exacto", &m_exacto);
    m_model.BindExact("siguiente", &m_siguiente);
    m_model.Bind("redondo", &m_redondo);
    const auto window = m_host->Open("exacto", m_model);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    m_texts.clear();

    DrawOn(window.Value(), m_otherList);

    ASSERT_EQ(m_texts.size(), 3u);
    EXPECT_EQ(BitsAfter(m_texts[0], "v "), std::bit_cast<std::uint32_t>(0.1f));
    EXPECT_EQ(BitsAfter(m_texts[1], "v "), std::bit_cast<std::uint32_t>(AfterTenth));
    EXPECT_EQ(m_texts[2], "r 0.1");
}

// registros.rml shows each record's `item.nombre + ' ' + item.valor`.
TEST_F(GuiModelTest, RecordsListTheirItems)
{
    m_registros = {RecordOf("uno", 1), RecordOf("dos", AfterTenth), RecordOf("tres", std::string("tres"))};
    m_model.Bind("registros", &m_registros, {"nombre", "valor"});
    const auto window = m_host->Open("registros", m_model);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    m_texts.clear();
    DrawOn(window.Value(), m_otherList);
    ASSERT_EQ(m_texts.size(), 3u);
    EXPECT_EQ(m_texts[0], "uno 1");
    EXPECT_EQ(BitsAfter(m_texts[1], "dos "), std::bit_cast<std::uint32_t>(AfterTenth));
    EXPECT_EQ(m_texts[2], "tres tres");

    m_registros.push_back(RecordOf("cuatro", true));
    m_model.Changed("registros");
    m_texts.clear();
    m_host->Update();
    DrawOn(window.Value(), m_otherList);

    EXPECT_EQ(m_texts, std::vector<std::string>{"cuatro 1"});
}

// registros-anidados.rml shows each record's `marcas`, a list of records of its own, and then the record's name.
TEST_F(GuiModelTest, ARecordListsItsOwnRecords)
{
    const auto record = [](std::string nombre, std::vector<GuiRecord> marcas)
    {
        return GuiRecord{.fields = {{"nombre", std::move(nombre)}},
                         .lists = {{.name = "marcas", .records = std::move(marcas)}}};
    };
    m_registros = {record("uno", {RecordOf("a", 1), RecordOf("b", 2)}), record("dos", {})};
    m_model.Bind("registros", &m_registros, {"nombre"}, {{.name = "marcas", .itemFields = {"nombre", "valor"}}});
    const auto window = m_host->Open("registros-anidados", m_model);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    m_texts.clear();
    DrawOn(window.Value(), m_otherList);
    EXPECT_EQ(m_texts, (std::vector<std::string>{"a 1", "b 2", "uno", "dos"}));

    m_registros = {record("uno", {RecordOf("a", 1)}), record("dos", {RecordOf("c", 3)})};
    m_model.Changed("registros");
    m_texts.clear();
    m_host->Update();
    DrawOn(window.Value(), m_otherList);
    EXPECT_EQ(m_texts, std::vector<std::string>{"c 3"});
}

// A window filled at its draw point: its own update shows the field, with no other window's.
TEST_F(GuiModelTest, UpdateShowsTheFieldsBeforeRender)
{
    m_vida = 25;
    m_model.Changed("vida");

    m_host->Update(m_window);
    DrawOn(m_window, m_list);

    EXPECT_EQ(m_texts, (std::vector<std::string>{"10", "25"}));
}

// The bar's four documents share one model, each updated at its own draw point: the first takes the model's changes,
// and the others still show them at theirs.
TEST_F(GuiModelTest, EachWindowsOwnUpdateShowsTheChangesOfTheirModel)
{
    const auto other = m_host->Open("prueba", m_model);
    ASSERT_TRUE(other.HasValue()) << other.Error();

    m_vida = 12345;
    m_model.Changed("vida");
    m_host->Update(m_window);
    DrawOn(m_window, m_list);
    m_host->Update(other.Value());
    DrawOn(other.Value(), m_otherList);

    EXPECT_EQ(DrawnWidth(m_list), static_cast<float>(5 * Letter));
    EXPECT_EQ(DrawnWidth(m_otherList), static_cast<float>(5 * Letter));
}

TEST(GuiModelNamesTest, FieldsAndActionsAreListedInTheOrderBound)
{
    bool sounds = true;
    std::vector<std::string> resolutions;
    float sharpness = 0.0f;
    GuiModel model("opciones");

    model.Bind("sounds", &sounds);
    model.Bind("resolutions", &resolutions);
    model.Bind("sharpness", &sharpness);
    model.Action("set");
    model.Action("close");

    EXPECT_EQ(model.Fields(), (std::vector<std::string>{"sounds", "resolutions", "sharpness"}));
    EXPECT_EQ(model.Actions(), (std::vector<std::string>{"set", "close"}));
}

TEST(GuiModelNamesTest, ZonesAreListedInTheOrderNamed)
{
    GuiModel model("barra");

    model.Zone("skill");
    model.Zone("commands");

    EXPECT_EQ(model.Zones(), (std::vector<std::string>{"skill", "commands"}));
}

TEST(GuiModelNamesTest, EachChangedFieldIsTakenOnce)
{
    int vida = 0;
    GuiModel model("prueba");
    model.Bind("vida", &vida);

    model.Changed("vida");
    model.Changed("vida");

    EXPECT_EQ(model.TakeChanged(), std::vector<std::string>{"vida"});
    EXPECT_TRUE(model.TakeChanged().empty());
}

// A programming error: it asserts in a Debug build and is ignored in the others, so the model stays as it was.
TEST(GuiModelNamesTest, ChangedOnAFieldThatIsNotBoundIsAProgrammingError)
{
    GuiModel model("prueba");

    EXPECT_DEBUG_DEATH(model.Changed("nada"), "");

    EXPECT_TRUE(model.TakeChanged().empty());
}

TEST(GuiModelNamesTest, BindingAFieldTwiceIsAProgrammingErrorAndTheFirstStays)
{
    int vida = 0;
    int mana = 0;
    GuiModel model("prueba");
    model.Bind("vida", &vida);

    EXPECT_DEBUG_DEATH(model.Bind("vida", &mana), "");

    EXPECT_EQ(model.Fields(), std::vector<std::string>{"vida"});
    ASSERT_EQ(model.Bindings().size(), 1U);
    EXPECT_EQ(std::get<int*>(model.Bindings().front().pointer), &vida);
}

static_assert(!std::is_copy_constructible_v<GuiModel> && !std::is_move_constructible_v<GuiModel>);
static_assert(!std::is_copy_assignable_v<GuiModel> && !std::is_move_assignable_v<GuiModel>);
} // namespace
} // namespace Client::Gui

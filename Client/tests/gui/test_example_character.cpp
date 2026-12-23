#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/CharacterWindows.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Hud/CharacterView.h"
#include "Kernel/WindowLayouts.h"
#include "Pets/PetView.h"
#include "Quests/QuestView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "gui/support/ExampleArt.h"
#include "support/CharacterDocuments.h"
#include "support/CharacterScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/GuiScenes.h"
#include "support/PetDocuments.h"
#include "support/QuestDocuments.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The example skin's character window (skins Task 9): its document draws every state of the character's recording with
// the skin's own art and letters, and puts the "+" of each stat and the close button in places of its own, where the
// game takes their clicks from the zones.
namespace Client::GameGui
{
namespace
{
using Kernel::LayoutBox;
using Tests::FamilyState;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHdScreen{1920, 1080};
// How far an edge may be from where the document has it: a letter and a border fall on whole pixels, and at 1024x768
// half a pixel is a third of a unit.
constexpr float HalfAPixel = 0.35f;

// A rectangle in reference units, from the window's corner.
struct Box
{
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
};

void PrintTo(const Box& box, std::ostream* out)
{
    *out << std::format("({:.1f}, {:.1f}) to ({:.1f}, {:.1f})", box.left, box.top, box.right, box.bottom);
}

Box BoxOf(const LayoutBox& layout)
{
    const auto left = static_cast<float>(layout.left);
    const auto top = static_cast<float>(layout.top);
    return {left, top, left + static_cast<float>(layout.width), top + static_cast<float>(layout.height)};
}

bool IsInside(const Box& box, const Box& outer, float margin = HalfAPixel)
{
    return box.left >= outer.left - margin && box.top >= outer.top - margin && box.right <= outer.right + margin &&
           box.bottom <= outer.bottom + margin;
}

bool Overlap(const Box& one, const Box& other)
{
    return one.left < other.right && other.left < one.right && one.top < other.bottom && other.top < one.bottom;
}

Box Cut(const Box& box, const Box& to)
{
    return {std::max(box.left, to.left), std::max(box.top, to.top), std::min(box.right, to.right),
            std::min(box.bottom, to.bottom)};
}

// An art's middle is its zone's.
bool IsCentredOn(const Box& art, const Box& zone)
{
    constexpr float Near = 1.0f;
    return std::abs(art.left + art.right - zone.left - zone.right) < 2.0f * Near &&
           std::abs(art.top + art.bottom - zone.top - zone.bottom) < 2.0f * Near;
}

Box TheWindow()
{
    const LayoutBox window = Kernel::CharacterLayout{}.window;
    return {0.0f, 0.0f, static_cast<float>(window.width), static_cast<float>(window.height)};
}

// The buttons that the quest's and the pet's documents draw in this window's foot, where these documents have them.
std::array<Box, 2> TheOtherWindowsButtons()
{
    const auto corner = static_cast<float>(Kernel::CharacterLayout{}.window.left);
    std::array<Box, 2> buttons;
    // One host at a time: the process has one RmlUi.
    {
        Tests::QuestWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
        const std::optional<Kernel::QuestLayout> layout = windows.quests->Show(Quests::QuestView{}, windows.Canvas());
        EXPECT_TRUE(layout.has_value());
        buttons[0] = BoxOf(layout.value_or(Kernel::QuestLayout{}).button);
    }
    {
        Tests::PetWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
        const std::optional<Kernel::PetLayout> layout =
            windows.pet->Show(Pets::PetLayer::Window, Pets::PetView{}, windows.Canvas(Pets::PetLayer::Window));
        EXPECT_TRUE(layout.has_value());
        buttons[1] = BoxOf(layout.value_or(Kernel::PetLayout{}).button);
    }
    for (Box& button : buttons)
    {
        button.left -= corner;
        button.right -= corner;
    }
    return buttons;
}

// One mesh the document drew.
struct DrawnPiece
{
    Box box;
    // `box` as its scissor leaves it.
    Box seen;
    Render::TextureSlot texture;
    // The first vertex's.
    glm::vec4 color{0.0f};
};

// What the document drew for one view, in its order.
struct DrawnWindow
{
    std::vector<DrawnPiece> art;
    std::vector<DrawnPiece> texts;
    Kernel::CharacterLayout layout;
};

// How many texts `view` has, each of which the document draws once, with its own name of the fruits.
std::size_t TextCount(const Hud::CharacterView& view)
{
    constexpr std::size_t OwnTexts = 1;
    std::vector<std::string> texts{view.name,       view.className,   view.server,  view.level,
                                   view.experience, view.pointsLine,  view.letters, view.damage,
                                   view.defense,    view.speed,       view.life,    view.mana,
                                   view.magic,      view.skillDamage, view.points,  view.closeHelp.text};
    for (const Hud::CharacterStat& stat : view.stats)
        texts.push_back(stat.text);
    return OwnTexts + static_cast<std::size_t>(
                          std::ranges::count_if(texts, [](const std::string& text) { return !text.empty(); }));
}

std::size_t PlusCount(const Hud::CharacterView& view)
{
    if (!view.pointsShown)
        return 0;
    return view.darkLord ? 5 : 4;
}

// The longest values: numbers of 16 and 32 bits at their limit, a name of ten wide letters and a server without PvP.
Hud::CharacterView TheLongestValues()
{
    Hud::CharacterView view;
    view.name = "WWWWWWWWWW";
    view.className = "(Magic Gladiator)";
    view.server = "[Valhalla-20(Non-PvP) Server]";
    view.darkLord = true;
    view.level = "Level: 65535";
    view.experience = "Exp : 4294967295/4294967295";
    view.pointsLine = "Crear 65535/65535 | Decrease -65535/-65535";
    view.letters = "Aumenta:100%|Diminui:100%";
    view.stats = {{{.text = "Fuerza: 65535"},
                   {.text = "Agilidad: 65535"},
                   {.text = "Vitalidad: 65535"},
                   {.text = "Energia: 65535"},
                   {.text = "Comando: 65535"}}};
    view.damage = "Daño(Tasa): 65535~65535 (65535)";
    view.defense = "Defensa (Tasa):65535 (65535 +65535)";
    view.speed = "Velocidad de ataque: 65535";
    view.life = "Vida: 65535 / 65535";
    view.mana = "Energia: 65535 / 65535";
    view.magic = "Daño Magico: 65535~65535 (+65535)";
    view.skillDamage = "Dano da Skill: 65535%";
    view.skillDamageLower = true;
    view.pointsShown = true;
    view.points = "Pontos: 65535";
    view.closeHelp = {.shown = true, .text = "Cerrar Ventana de Información (C)"};
    return view;
}

class ExampleCharacterTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // The view the HUD fills for `state`, whose mouse is over season1's places: what it presses is in the view.
    [[nodiscard]] Hud::CharacterView ViewOf(const FamilyState& state, Core::PixelSize screen) const
    {
        Hud::CharacterView seen;
        const Hud::CharacterPorts ports{.show = [&seen](const Hud::CharacterView& view)
                                        {
                                            seen = view;
                                            return std::optional<Kernel::CharacterLayout>();
                                        }};
        Tests::CharacterScene scene(m_data);
        const auto drawn = Tests::DrawTheCharacterState(scene, state, screen, ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return seen;
    }

    [[nodiscard]] Hud::CharacterView ViewOf(std::string_view name) const
    {
        const std::vector<FamilyState> states = Tests::CharacterStates();
        const auto state = std::ranges::find(states, name, &FamilyState::name);
        EXPECT_NE(state, states.end()) << name;
        return state == states.end() ? Hud::CharacterView{} : ViewOf(*state, Xga);
    }

    [[nodiscard]] DrawnPiece PieceOf(const Tests::GuiPiece& drawn, const Render::CanvasTransform& right) const
    {
        glm::vec2 least{1.0e9f};
        glm::vec2 most{-1.0e9f};
        for (const Render::GuiVertex& vertex : drawn.vertices)
        {
            least = glm::min(least, vertex.position + drawn.command.translation);
            most = glm::max(most, vertex.position + drawn.command.translation);
        }
        const auto corner = static_cast<float>(Kernel::CharacterLayout{}.window.left);
        const auto boxOf = [&right, corner](glm::vec2 from, glm::vec2 to)
        {
            const glm::vec2 first = right.ToReference(from);
            const glm::vec2 last = right.ToReference(to);
            return Box{first.x - corner, first.y, last.x - corner, last.y};
        };
        DrawnPiece piece{.box = boxOf(least, most),
                         .seen = {},
                         .texture = drawn.command.texture.value_or(Render::TextureSlot{}),
                         .color = drawn.vertices.empty() ? glm::vec4(0.0f) : drawn.vertices.front().color};
        piece.seen = piece.box;
        if (const auto& scissor = drawn.command.scissor)
        {
            const glm::vec2 from(static_cast<float>(scissor->x), static_cast<float>(scissor->y));
            const glm::vec2 size(static_cast<float>(scissor->width), static_cast<float>(scissor->height));
            piece.seen = Cut(piece.box, boxOf(from, from + size));
        }
        return piece;
    }

    // `view` drawn by `windows`: a piece with a texture is the skin's art or a text.
    [[nodiscard]] DrawnWindow Draw(Tests::CharacterDocuments& windows, const Hud::CharacterView& view) const
    {
        DrawnWindow window;
        const Render::CanvasTransform right = windows.Right();
        const std::optional<Kernel::CharacterLayout> layout = windows.character->Show(view, right);
        EXPECT_TRUE(layout.has_value());
        window.layout = layout.value_or(Kernel::CharacterLayout{});
        windows.documents.list.ClearCommands();
        windows.character->Draw(right, windows.documents.list);
        for (const Tests::GuiPiece& drawn : Tests::PiecesOf(windows.documents.list))
        {
            if (drawn.vertices.empty() || !drawn.command.texture.has_value())
                continue;
            const auto texture = windows.documents.store.Find(*drawn.command.texture);
            const bool isArt = !texture.has_value() || IsOneOf(m_exampleArt, texture->texture);
            (isArt ? window.art : window.texts).push_back(PieceOf(drawn, right));
        }
        return window;
    }

    Tables::GameData m_data;
    std::vector<Data::Textures::Texture> m_exampleArt = ExampleArt();
};

// The art drawn with its middle on `zone`'s.
const DrawnPiece* ArtOn(const DrawnWindow& window, const LayoutBox& zone)
{
    // The panel and its frame have the window's middle, which no zone has.
    const auto found = std::ranges::find_if(window.art, [&zone](const DrawnPiece& piece)
                                            { return IsCentredOn(piece.box, BoxOf(zone)); });
    return found == window.art.end() ? nullptr : &*found;
}

TEST_F(ExampleCharacterTest, EveryStateIsDrawnWithTheExamplesFilesAlone)
{
    for (const Core::PixelSize screen : Tests::FamilyScreens)
    {
        Tests::CharacterDocuments windows(screen, nullptr, std::string(Example));
        ASSERT_NE(windows.character, nullptr);
        for (const FamilyState& state : Tests::CharacterStates())
        {
            SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, state.name));
            const Hud::CharacterView view = ViewOf(state, screen);

            const DrawnWindow window = Draw(windows, view);

            EXPECT_EQ(window.texts.size(), TextCount(view));
            EXPECT_EQ(window.layout.window, Kernel::CharacterLayout{}.window);
            EXPECT_NE(ArtOn(window, window.layout.close), nullptr);
            for (std::size_t stat = 0; stat < window.layout.points.size(); ++stat)
                EXPECT_EQ(ArtOn(window, window.layout.points[stat]) != nullptr, stat < PlusCount(view)) << stat;
        }
        for (const Gui::GuiWindowFiles& files : windows.documents.host->OpenFiles())
        {
            const auto isTheExamples = [](const std::string& file) { return file.starts_with("skins/ejemplo/"); };
            EXPECT_FALSE(files.fellBack);
            EXPECT_TRUE(std::ranges::all_of(files.skinFiles, isTheExamples));
            EXPECT_TRUE(std::ranges::all_of(files.art, isTheExamples));
        }
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}

// The "+", the close button and the two buttons that other windows draw here.
TEST_F(ExampleCharacterTest, EachPressHasItsOwnPlaceInTheWindow)
{
    const std::array<Box, 2> buttons = TheOtherWindowsButtons();
    Tests::CharacterDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.character, nullptr);
    const DrawnWindow window = Draw(windows, TheLongestValues());
    std::vector<Box> places{BoxOf(window.layout.close)};
    for (const LayoutBox& point : window.layout.points)
        places.push_back(BoxOf(point));
    places.insert(places.end(), buttons.begin(), buttons.end());

    for (std::size_t one = 0; one < places.size(); ++one)
    {
        EXPECT_TRUE(IsInside(places[one], TheWindow(), 0.0f)) << ::testing::PrintToString(places[one]);
        for (std::size_t other = one + 1; other < places.size(); ++other)
            EXPECT_FALSE(Overlap(places[one], places[other]))
                << ::testing::PrintToString(places[one]) << " and " << ::testing::PrintToString(places[other]);
    }
}

TEST_F(ExampleCharacterTest, NoTextLeavesTheWindowNorIsCut)
{
    // Without its limits a text runs as long as it is.
    Tests::GuiSkins unlimited;
    unlimited.Append("personaje.rcss", ".letra { overflow: visible; text-overflow: clip; }");
    const auto expectWhole = [&](Core::PixelSize screen)
    {
        std::vector<Hud::CharacterView> views{TheLongestValues()};
        for (const FamilyState& state : Tests::CharacterStates())
        {
            // Its texts are too wide for the original's window too.
            if (state.name != "textos-anchos")
                views.push_back(ViewOf(state, screen));
        }
        std::vector<DrawnWindow> drawn;
        // One host at a time: the process has one RmlUi.
        for (const Gui::ISkinFiles* files :
             {static_cast<const Gui::ISkinFiles*>(nullptr), static_cast<const Gui::ISkinFiles*>(&unlimited)})
        {
            Tests::CharacterDocuments windows(screen, files, std::string(Example));
            ASSERT_NE(windows.character, nullptr);
            for (const Hud::CharacterView& view : views)
                drawn.push_back(Draw(windows, view));
        }
        for (std::size_t view = 0; view < views.size(); ++view)
        {
            const std::vector<DrawnPiece>& texts = drawn[view].texts;
            const std::vector<DrawnPiece>& whole = drawn[view + views.size()].texts;
            ASSERT_EQ(texts.size(), whole.size());
            for (std::size_t text = 0; text < texts.size(); ++text)
            {
                SCOPED_TRACE(
                    std::format("view {}, text {} at {}", view, text, ::testing::PrintToString(texts[text].seen)));
                EXPECT_TRUE(IsInside(texts[text].seen, TheWindow()));
                EXPECT_NEAR(texts[text].seen.right, whole[text].box.right, HalfAPixel);
            }
        }
    };
    for (const Core::PixelSize screen : Tests::FamilyScreens)
        expectWhole(screen);
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        expectWhole(FullHdScreen);
    }
}

// Only some classes have the magic's line and the skills': without them every other text is where it was. A text is
// told by its place and its width.
TEST_F(ExampleCharacterTest, NothingMovesWhenALineIsMissing)
{
    Tests::CharacterDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.character, nullptr);
    const auto placesOf = [](const DrawnWindow& window)
    {
        std::set<std::tuple<long, long, long>> places;
        for (const DrawnPiece& text : window.texts)
            places.insert({std::lround(text.box.left), std::lround(text.box.top), std::lround(text.box.right)});
        return places;
    };
    Hud::CharacterView view = ViewOf("clase-gladiador");
    ASSERT_FALSE(view.magic.empty() || view.skillDamage.empty());
    const DrawnWindow whole = Draw(windows, view);
    view.magic.clear();
    view.skillDamage.clear();
    const DrawnWindow without = Draw(windows, view);

    EXPECT_EQ(whole.layout, without.layout);
    EXPECT_EQ(whole.texts.size(), without.texts.size() + 2);
    EXPECT_TRUE(std::ranges::includes(placesOf(whole), placesOf(without)));
}

TEST_F(ExampleCharacterTest, APressedPlusHasOtherArt)
{
    Tests::CharacterDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.character, nullptr);
    Hud::CharacterView view = ViewOf("puntos-senor");
    ASSERT_EQ(PlusCount(view), 5u);
    const DrawnWindow quiet = Draw(windows, view);
    for (std::size_t pressed = 0; pressed < view.pressed.size(); ++pressed)
    {
        view.pressed = {};
        view.pressed[pressed] = true;
        const DrawnWindow window = Draw(windows, view);
        for (std::size_t stat = 0; stat < view.pressed.size(); ++stat)
        {
            const DrawnPiece* const before = ArtOn(quiet, quiet.layout.points[stat]);
            const DrawnPiece* const now = ArtOn(window, window.layout.points[stat]);
            ASSERT_NE(before, nullptr);
            ASSERT_NE(now, nullptr);
            EXPECT_EQ(now->texture.value != before->texture.value, stat == pressed) << pressed << ", " << stat;
        }
    }
}

// The texts of `after` that are not in the color they have in `before`, by their place in the draw's order.
std::vector<std::size_t> Recolored(const DrawnWindow& before, const DrawnWindow& after)
{
    std::vector<std::size_t> texts;
    EXPECT_EQ(before.texts.size(), after.texts.size());
    for (std::size_t text = 0; text < std::min(before.texts.size(), after.texts.size()); ++text)
    {
        if (before.texts[text].color != after.texts[text].color)
            texts.push_back(text);
    }
    return texts;
}

// The model's kinds: a stat that the items raise, a damage that stands out and the PK level of the name.
TEST_F(ExampleCharacterTest, EachKindHasItsColor)
{
    Tests::CharacterDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.character, nullptr);
    Hud::CharacterView view = ViewOf("puntos-senor");
    const DrawnWindow plain = Draw(windows, view);
    std::set<std::size_t> raised;
    for (std::size_t stat = 0; stat < view.stats.size(); ++stat)
    {
        Hud::CharacterView one = view;
        one.stats[stat].kind = Hud::StatKind::Added;
        const std::vector<std::size_t> changed = Recolored(plain, Draw(windows, one));
        EXPECT_EQ(changed.size(), 1u) << stat;
        raised.insert(changed.begin(), changed.end());
    }
    EXPECT_EQ(raised.size(), view.stats.size());

    Hud::CharacterView strong = view;
    strong.damageHighlighted = !view.damageHighlighted;
    EXPECT_EQ(Recolored(plain, Draw(windows, strong)).size(), 1u);

    std::set<std::tuple<float, float, float>> names;
    for (std::uint8_t level = 0; level <= 6; ++level)
    {
        view.pkLevel = level;
        const DrawnWindow window = Draw(windows, view);
        const glm::vec4& color = window.texts.front().color;
        names.insert({color.r, color.g, color.b});
    }
    EXPECT_EQ(names.size(), 7u);
}
} // namespace
} // namespace Client::GameGui

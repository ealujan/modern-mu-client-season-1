#include "Core/PixelSize.h"
#include "Data/Textures/PngImage.h"
#include "Data/Textures/Texture.h"
#include "Gui/PetWindows.h"
#include "Gui/QuestWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Pets/PetView.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"
#include "Tables/DialogTable.h"
#include "Tables/GameData.h"
#include "Ui/GameDialogs.h"
#include "Ui/ZenText.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/SkinWindows.h"
#include "support/CharacterScenes.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/GuiScenes.h"
#include "support/PetDocuments.h"
#include "support/QuestDocuments.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The example skin's quest and pet windows, the raven's label and the two buttons that these windows draw in the
// character's (skins Task 10): the documents draw every state of the two recordings with the skin's own art and
// letters, and each control is where the game takes its click.
namespace Client::GameGui
{
namespace
{
using Kernel::LayoutBox;
using Pets::PetLayer;
using Tests::FamilyState;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHdScreen{1920, 1080};
// How far an edge may be from where the document has it: a letter and a border fall on whole pixels, and at 1024x768
// half a pixel is a third of a unit.
constexpr float HalfAPixel = 0.35f;

// `layout` from the corner of `window`, if it is a place of one.
Box BoxOf(const LayoutBox& layout, const LayoutBox& window = {})
{
    const auto left = static_cast<float>(window.left + layout.left);
    const auto top = static_cast<float>(window.top + layout.top);
    return {left, top, left + static_cast<float>(layout.width), top + static_cast<float>(layout.height)};
}

// An art's middle is its zone's.
bool IsCentredOn(const Box& art, const Box& zone)
{
    constexpr float Near = 1.0f;
    return std::abs(art.left + art.right - zone.left - zone.right) < 2.0f * Near &&
           std::abs(art.top + art.bottom - zone.top - zone.bottom) < 2.0f * Near;
}

// What a document drew for one view, in its order.
struct DrawnWindow
{
    std::vector<DrawnPiece> art;
    std::vector<DrawnPiece> texts;
};

// The art drawn with its middle on `zone`'s.
const DrawnPiece* ArtOn(const DrawnWindow& window, const Box& zone)
{
    const auto found =
        std::ranges::find_if(window.art, [&zone](const DrawnPiece& piece) { return IsCentredOn(piece.box, zone); });
    return found == window.art.end() ? nullptr : &*found;
}

// The art that shows on `zone`: of those drawn with their middle on it, the last, which covers the others.
std::uint32_t TopArtOn(const DrawnWindow& window, const Box& zone)
{
    std::uint32_t top = 0;
    for (const DrawnPiece& piece : window.art)
    {
        if (IsCentredOn(piece.box, zone))
            top = piece.texture->value;
    }
    return top;
}

// The texts drawn whole inside `box`.
std::vector<DrawnPiece> TextsIn(const DrawnWindow& window, const Box& box)
{
    std::vector<DrawnPiece> texts;
    std::ranges::copy_if(window.texts, std::back_inserter(texts),
                         [&box](const DrawnPiece& piece) { return IsInside(piece.box, box, HalfAPixel); });
    return texts;
}

std::size_t Written(std::initializer_list<std::string_view> texts)
{
    return static_cast<std::size_t>(std::ranges::count_if(texts, [](std::string_view text) { return !text.empty(); }));
}

// How many texts the document has for `view`, its own words for the button and for what the quest asks among them. What
// the NPC says is one text, whatever its lines.
std::size_t TextCount(const Quests::QuestView& view)
{
    std::size_t count = 0;
    if (view.buttonShown)
        count += 1 + Written({view.buttonHelp.text});
    if (view.window == 0)
        return count;
    count += Written({view.titleShown ? view.title : "", view.questNameShown ? view.questName : "", view.closeHelp.text,
                      view.state, view.thirdTabCount});
    count += view.lines.empty() ? 0u : 1u;
    for (const std::string& line : view.thirdTabLines)
        count += Written({line});
    count += view.answers.size();
    if (view.window == Quests::QuestListWindow)
        return count + view.tabNames.size();
    if (view.finishShown)
        count += 1 + Written({view.finishLabel}) + view.askedItems.size();
    if (view.zenShown)
        count += 2;
    return count;
}

std::size_t TextCount(PetLayer layer, const Pets::PetView& view)
{
    if (layer == PetLayer::Raven)
        return view.ravenShown ? Written({view.ravenName, view.orderHelp.text}) : 0;
    std::size_t count = view.characterOpen ? 1 + Written({view.buttonHelp.text}) : 0;
    if (!view.windowOpen)
        return count;
    constexpr std::size_t Tabs = 2;
    // The life's line is over its gauge, so it is drawn twice: its outline and itself.
    count += Tabs + view.lines.size() + (view.lines.empty() ? 0u : 1u) +
             Written({view.title, view.closeHelp.text, view.name, view.level, view.missing, view.commandsTitle,
                      view.commandHelpText});
    return view.commandsShown ? count + view.commands.size() : count;
}

class ExampleQuestPetTest : public Tests::GoldenDataTest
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

    // The view the HUD fills for `state`, whose mouse is over season1's places: what it is over is in the view.
    [[nodiscard]] Quests::QuestView QuestOf(const FamilyState& state, Core::PixelSize screen = Xga) const
    {
        Quests::QuestView seen;
        const Quests::QuestPorts ports{.show = [&seen](const Quests::QuestView& view)
                                       {
                                           seen = view;
                                           return std::optional<Kernel::QuestLayout>();
                                       }};
        Tests::CharacterScene scene(m_data);
        const auto drawn = Tests::DrawTheQuestState(scene, state, screen, ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return seen;
    }

    [[nodiscard]] Pets::PetView PetOf(const FamilyState& state, Core::PixelSize screen = Xga) const
    {
        Pets::PetView seen;
        const Pets::PetPorts ports{.show = [&seen](PetLayer, const Pets::PetView& view)
                                   {
                                       seen = view;
                                       return std::optional<Kernel::PetLayout>();
                                   }};
        Tests::CharacterScene scene(m_data);
        const auto drawn = Tests::DrawThePetState(scene, state, screen, ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return seen;
    }

    [[nodiscard]] static FamilyState StateOf(const std::vector<FamilyState>& states, std::string_view name)
    {
        const auto state = std::ranges::find(states, name, &FamilyState::name);
        EXPECT_NE(state, states.end()) << name;
        return state == states.end() ? FamilyState{} : *state;
    }

    [[nodiscard]] Quests::QuestView QuestOf(std::string_view name) const
    {
        return QuestOf(StateOf(Tests::QuestStates(), name));
    }

    [[nodiscard]] Pets::PetView PetOf(std::string_view name) const
    {
        return PetOf(StateOf(Tests::PetStates(), name));
    }

    // The dialog `index` of the game's own table, with a quest in `state`.
    [[nodiscard]] Quests::QuestView GameDialog(std::size_t index, std::uint8_t state) const
    {
        const FamilyState shown{.name = std::format("dialog {}", index),
                                .window = Tests::FamilyWindow::Quest,
                                .setUp = [this, index, state](Tests::CharacterScene& scene)
                                {
                                    Tests::TheQuestDialog(scene, 0, state, 1, 1, false);
                                    const auto written = Ui::ShowTheQuestDialog(
                                        scene.world.DialogBox(), scene.world.Dialogs(), &m_data.dialogs,
                                        &*scene.data.text, static_cast<std::int32_t>(index));
                                    EXPECT_TRUE(written.HasValue());
                                    scene.world.Dialogs() = {};
                                }};
        return QuestOf(shown);
    }

    // Every dialog that the game has for its quests, with a quest in `state`.
    [[nodiscard]] std::vector<Quests::QuestView> TheGamesDialogs(std::uint8_t state) const
    {
        constexpr std::size_t FirstDialog = 50;
        constexpr std::size_t LastDialog = 143;
        std::vector<Quests::QuestView> views;
        for (std::size_t dialog = FirstDialog; dialog <= LastDialog; ++dialog)
        {
            if (Tables::DialogTextOf(m_data.dialogs[dialog]).empty())
                continue;
            views.push_back(GameDialog(dialog, state));
            // The longest of the game's names of a quest.
            views.back().questName = "Find the 'Scroll of Emperor'!";
        }
        return views;
    }

    // What `list` has: a piece with a texture is the skin's or the game's art, or a text.
    [[nodiscard]] DrawnWindow ReadTheList(Tests::SkinDocuments& documents, const Render::CanvasTransform& canvas,
                                          Core::PixelSize screen) const
    {
        DrawnWindow window;
        for (const Tests::GuiPiece& drawn : Tests::PiecesOf(documents.list))
        {
            if (drawn.vertices.empty() || !drawn.command.texture.has_value())
                continue;
            const auto texture = documents.store.Find(*drawn.command.texture);
            const bool isArt = !texture.has_value() || IsOneOf(m_exampleArt, texture->texture) ||
                               texture->texture.width == GameArtWidth;
            DrawnPiece piece = PieceOn(drawn, canvas, screen);
            piece.kind = isArt ? PieceKind::Art : PieceKind::Letters;
            (isArt ? window.art : window.texts).push_back(std::move(piece));
        }
        return window;
    }

    [[nodiscard]] DrawnWindow Draw(Tests::QuestWindowsRig& windows, const Quests::QuestView& view) const
    {
        const Render::CanvasTransform canvas = windows.Canvas();
        const std::optional<Kernel::QuestLayout> layout = windows.quests->Show(view, canvas);
        EXPECT_TRUE(layout.has_value());
        m_quest = layout.value_or(Kernel::QuestLayout{});
        windows.documents.list.ClearCommands();
        windows.quests->Draw(canvas, windows.documents.list);
        return ReadTheList(windows.documents, canvas, windows.screen);
    }

    [[nodiscard]] DrawnWindow Draw(Tests::PetWindowsRig& windows, PetLayer layer, const Pets::PetView& view) const
    {
        const Render::CanvasTransform canvas = windows.Canvas(layer);
        const std::optional<Kernel::PetLayout> layout = windows.pet->Show(layer, view, canvas);
        EXPECT_EQ(layout.has_value(), layer == PetLayer::Window);
        m_pet = layout.value_or(m_pet);
        windows.documents.list.ClearCommands();
        windows.pet->Draw(layer, canvas, windows.documents.list);
        return ReadTheList(windows.documents, canvas, windows.screen);
    }

    // The raven's orders' icons are of the game's command.jpg.
    static constexpr std::uint32_t GameArtWidth = 256;

    Tables::GameData m_data;
    std::vector<Data::Textures::Texture> m_exampleArt = ExampleArt();
    // The layouts of the last Draw.
    mutable Kernel::QuestLayout m_quest;
    mutable Kernel::PetLayout m_pet;
};

LayoutBox WindowOf(const Kernel::QuestLayout& layout, const Quests::QuestView& view)
{
    return view.beside ? layout.beside : layout.alone;
}

// Where the game takes the click of an answer (Quests/QuestWindow.h): its row, as wide as the window has it.
Box AnswerBox(const Quests::QuestRow& answer, const LayoutBox& window)
{
    return BoxOf({10, answer.top, window.width - 20, Ui::DialogLineStep}, window);
}

// The box of the 3D of the asked item `index` (0x41b9e0).
Box ItemBox(const LayoutBox& column, std::size_t index)
{
    constexpr int ItemStep = 25;
    return BoxOf({column.left, column.top + static_cast<int>(index) * ItemStep, column.width, column.height});
}

TEST_F(ExampleQuestPetTest, EveryQuestStateIsDrawnWithTheExamplesFilesAlone)
{
    for (const Core::PixelSize screen : Tests::FamilyScreens)
    {
        Tests::QuestWindowsRig windows(screen, nullptr, std::string(Example));
        ASSERT_NE(windows.quests, nullptr);
        for (const FamilyState& state : Tests::QuestStates())
        {
            SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, state.name));
            const Tests::ScopedInterfaceScale scale(state.interfacePercent);
            const Quests::QuestView view = QuestOf(state, screen);

            const DrawnWindow drawn = Draw(windows, view);

            EXPECT_EQ(drawn.texts.size(), TextCount(view));
            const LayoutBox window = WindowOf(m_quest, view);
            EXPECT_EQ(window, WindowOf(Kernel::QuestLayout{}, view));
            EXPECT_EQ(ArtOn(drawn, BoxOf(m_quest.close, window)) != nullptr, view.window != 0);
            EXPECT_EQ(ArtOn(drawn, BoxOf(m_quest.button)) != nullptr, view.buttonShown);
            EXPECT_EQ(ArtOn(drawn, BoxOf(m_quest.finish, window)) != nullptr, view.finishShown);
            for (std::size_t item = 0; item < view.askedItems.size(); ++item)
                EXPECT_NE(ArtOn(drawn, ItemBox(m_quest.items, item)), nullptr) << item;
            for (const Quests::QuestRow& answer : view.answers)
            {
                EXPECT_NE(ArtOn(drawn, AnswerBox(answer, window)), nullptr) << answer.text;
                EXPECT_EQ(TextsIn(drawn, AnswerBox(answer, window)).size(), 1u) << answer.text;
            }
        }
        ExpectTheExamplesOwnFiles(*windows.documents.host, QuestDocuments);
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}

TEST_F(ExampleQuestPetTest, EveryPetStateIsDrawnWithTheExamplesFilesAlone)
{
    for (const Core::PixelSize screen : Tests::FamilyScreens)
    {
        Tests::PetWindowsRig windows(screen, nullptr, std::string(Example));
        ASSERT_NE(windows.pet, nullptr);
        for (const FamilyState& state : Tests::PetStates())
        {
            SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, state.name));
            const Tests::ScopedInterfaceScale scale(state.interfacePercent);
            const Pets::PetView view = PetOf(state, screen);

            const DrawnWindow label = Draw(windows, PetLayer::Raven, view);
            EXPECT_EQ(label.texts.size(), TextCount(PetLayer::Raven, view));
            const DrawnWindow drawn = Draw(windows, PetLayer::Window, view);
            EXPECT_EQ(drawn.texts.size(), TextCount(PetLayer::Window, view));

            EXPECT_EQ(m_pet.window, Kernel::PetLayout{}.window);
            EXPECT_EQ(ArtOn(drawn, BoxOf(m_pet.close, m_pet.window)) != nullptr, view.windowOpen);
            EXPECT_EQ(ArtOn(drawn, BoxOf(m_pet.button)) != nullptr, view.characterOpen);
            // The cross's help covers the second tab.
            for (std::size_t tab = 0; view.windowOpen && !view.closeHelp.shown && tab < m_pet.tabs.size(); ++tab)
                EXPECT_EQ(TextsIn(drawn, BoxOf(m_pet.tabs[tab], m_pet.window)).size(), 1u) << tab;
            for (std::size_t command = 0; view.commandsShown && command < m_pet.commands.size(); ++command)
            {
                const std::size_t help = view.commandHelp == static_cast<std::int32_t>(command) ? 1 : 0;
                EXPECT_EQ(TextsIn(drawn, BoxOf(m_pet.commands[command], m_pet.window)).size(), 1 + help) << command;
            }
        }
        // The raven's orders have the bar's icons, which are the game's.
        ExpectTheExamplesOwnFiles(*windows.documents.host, PetDocuments, "Data/Interface/command.jpg");
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}

void ExpectApartAndInside(const std::vector<Box>& places, const Box& window)
{
    for (std::size_t one = 0; one < places.size(); ++one)
    {
        EXPECT_TRUE(IsInside(places[one], window, 0.0f)) << ::testing::PrintToString(places[one]);
        for (std::size_t other = one + 1; other < places.size(); ++other)
            EXPECT_FALSE(Overlap(places[one], places[other]))
                << ::testing::PrintToString(places[one]) << " and " << ::testing::PrintToString(places[other]);
    }
}

// Every place of the quest window that takes the mouse while it shows `view`.
std::vector<Box> PlacesOf(const Kernel::QuestLayout& layout, const Quests::QuestView& view)
{
    const LayoutBox window = WindowOf(layout, view);
    std::vector<Box> places{BoxOf(layout.close, window)};
    for (const Quests::QuestRow& answer : view.answers)
        places.push_back(AnswerBox(answer, window));
    for (std::size_t item = 0; item < view.askedItems.size(); ++item)
        places.push_back(ItemBox(layout.items, item));
    if (view.finishShown)
        places.push_back(BoxOf(layout.finish, window));
    for (std::size_t tab = 0; view.window == Quests::QuestListWindow && tab < layout.tabs.size(); ++tab)
        places.push_back(BoxOf(layout.tabs[tab], window));
    return places;
}

TEST_F(ExampleQuestPetTest, EachPressHasItsOwnPlaceInItsWindow)
{
    LayoutBox questButton;
    // One host at a time: the process has one RmlUi.
    {
        Tests::QuestWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
        ASSERT_NE(windows.quests, nullptr);
        for (const FamilyState& state : Tests::QuestStates())
        {
            SCOPED_TRACE(state.name);
            const Quests::QuestView view = QuestOf(state);
            if (view.window == 0)
                continue;
            static_cast<void>(Draw(windows, view));
            EXPECT_EQ(m_quest.tabs, m_quest.chosenTabs);
            ExpectApartAndInside(PlacesOf(m_quest, view), BoxOf(WindowOf(m_quest, view)));
            // The game spends for the answers any click over the last of them (0x419c84, Q-C870).
            for (const Quests::QuestRow& answer : view.answers)
            {
                EXPECT_GE(m_quest.close.top, answer.top + Ui::DialogLineStep);
                EXPECT_GE(m_quest.finish.top, answer.top + Ui::DialogLineStep);
            }
        }
        questButton = m_quest.button;
    }

    Tests::PetWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.pet, nullptr);
    static_cast<void>(Draw(windows, PetLayer::Window, PetOf("cuervo")));
    EXPECT_EQ(m_pet.tabs, m_pet.chosenTabs);
    std::vector<Box> places{BoxOf(m_pet.close, m_pet.window)};
    for (const LayoutBox& tab : m_pet.tabs)
        places.push_back(BoxOf(tab, m_pet.window));
    for (const LayoutBox& command : m_pet.commands)
        places.push_back(BoxOf(command, m_pet.window));
    ExpectApartAndInside(places, BoxOf(m_pet.window));
    // The two buttons are in the foot of the character's window, as large as each other and at one height.
    ExpectApartAndInside({BoxOf(questButton), BoxOf(m_pet.button)}, BoxOf(Kernel::CharacterLayout{}.window));
    EXPECT_EQ(questButton.top, m_pet.button.top);
    EXPECT_EQ(questButton.width, m_pet.button.width);
    EXPECT_EQ(questButton.height, m_pet.button.height);
}

// The asked items' 3D stands in the boxes that the document draws, also beside the character's window, where season1
// leaves it over that one.
TEST_F(ExampleQuestPetTest, TheAskedItemsStandInTheirBoxes)
{
    Tests::QuestWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.quests, nullptr);
    for (const std::string_view name : {"solo-en-curso-pedidos-4", "junto-en-curso-pedidos-4"})
    {
        SCOPED_TRACE(name);
        const Quests::QuestView view = QuestOf(name);
        ASSERT_EQ(view.askedItems.size(), 4u);
        const DrawnWindow drawn = Draw(windows, view);
        for (std::size_t item = 0; item < view.askedItems.size(); ++item)
        {
            const Box box = ItemBox(m_quest.items, item);
            EXPECT_TRUE(IsInside(box, BoxOf(WindowOf(m_quest, view)), HalfAPixel));
            const DrawnPiece* const drawnBox = ArtOn(drawn, box);
            ASSERT_NE(drawnBox, nullptr);
            EXPECT_TRUE(IsInside(box, drawnBox->box, HalfAPixel));
            // Its name is at its right, in its row.
            const Box row{box.right, box.top, BoxOf(WindowOf(m_quest, view)).right, box.bottom};
            EXPECT_EQ(TextsIn(drawn, row).size(), 1u);
        }
    }
}

// What the NPC says in the game's own dialogs stays over the first answer and in the window.
TEST_F(ExampleQuestPetTest, TheGamesOwnDialogsFit)
{
    std::vector<Quests::QuestView> views = TheGamesDialogs(Quests::QuestInProgress);
    const std::vector<Quests::QuestView> available = TheGamesDialogs(Quests::QuestAvailable);
    views.insert(views.end(), available.begin(), available.end());
    EXPECT_GT(views.size(), 80u);
    for (const int percent : {75, 100, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        Tests::QuestWindowsRig windows(percent == 100 ? Xga : FullHdScreen, nullptr, std::string(Example));
        ASSERT_NE(windows.quests, nullptr);
        for (const Quests::QuestView& view : views)
        {
            ASSERT_FALSE(view.lines.empty());
            ASSERT_FALSE(view.answers.empty());
            SCOPED_TRACE(view.lines.front());
            const DrawnWindow drawn = Draw(windows, view);
            const Box window = BoxOf(WindowOf(m_quest, view));
            const auto firstAnswer = static_cast<float>(view.answers.front().top);
            for (const DrawnPiece& text : drawn.texts)
            {
                EXPECT_TRUE(IsInside(text.box, window, HalfAPixel)) << ::testing::PrintToString(text.box);
                EXPECT_TRUE(text.box.bottom <= firstAnswer - 4.0f || text.box.top >= firstAnswer - HalfAPixel)
                    << ::testing::PrintToString(text.box) << " against the answer at " << firstAnswer;
            }
        }
    }
}

// The document joins what the NPC says from the game's lines, up to all that it has.
TEST_F(ExampleQuestPetTest, EveryLineOfWhatIsSaidIsDrawn)
{
    Tests::QuestWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.quests, nullptr);
    Quests::QuestView view = QuestOf("solo-lista-1");
    view.lines.clear();
    float before = 0.0f;
    for (std::size_t line = 0; line < Ui::DialogRowCount; ++line)
    {
        SCOPED_TRACE(line);
        // Wider than the page.
        view.lines.emplace_back("MMMMMMMMM MMMMMMMMM MMMMMMMMM ");
        const DrawnWindow drawn = Draw(windows, view);
        float highest = 0.0f;
        for (const DrawnPiece& text : drawn.texts)
            highest = std::max(highest, text.box.bottom - text.box.top);
        EXPECT_GT(highest, before);
        before = highest;
    }
}

// The longest values: numbers of 16 and 32 bits at their limit, 2,000,000,000 of zen and names of ten wide letters.
std::vector<Quests::QuestView> TheLongestQuests(const Quests::QuestView& inProgress, const Quests::QuestView& available,
                                                const Quests::QuestView& list)
{
    std::vector<Quests::QuestView> views{inProgress, available, list};
    for (Quests::QuestView& view : views)
    {
        view.title = "WWWWWWWWWW";
        view.questName = "WWWWWWWWWW WWWWWWWWWW";
        view.closeHelp = {.shown = true, .text = "Cerrar la ventana de misiones (T)"};
        view.buttonShown = true;
        view.buttonOpen = true;
        view.buttonHelp = {.shown = true, .text = "Misiones del personaje(T)"};
    }
    views[0].askedItems = {{.text = "Soul Shard of Wizard x 255", .missing = true},
                           {.text = "WWWWWWWWWW WWWWWWWWWW x 255", .missing = false}};
    views[1].zenAmount = "2,000,000,000";
    views[1].zenLabel = "Valor";
    views[2].tabNames = {"Misiones", "Arena", "Castillo"};
    views[2].state = "Quest: Em progresso todavía";
    return views;
}

std::vector<Pets::PetView> TheLongestPets(const Pets::PetView& horse, const Pets::PetView& raven,
                                          const Pets::PetView& none)
{
    std::vector<Pets::PetView> views{horse, raven, none};
    for (Pets::PetView& view : views)
    {
        view.title = "WWWWWWWWWW";
        view.horseName = "Cavalo Negro";
        view.closeHelp = {.shown = true, .text = "Cerrar la ventana de la mascota"};
        view.buttonHelp = {.shown = true, .text = "Mascota del personaje"};
        view.level = "Level: 65535";
        const std::array<std::string_view, 6> lines{"Vida: 65535/255",
                                                    "Exp : 4294967295/4294967295",
                                                    "Aumenta ataque do animal em 255%",
                                                    "Daño(Tasa): 131070~131070 (65535)",
                                                    "Velocidad de ataque: 65535",
                                                    "Comando Valido: 983210"};
        view.lines.clear();
        for (const std::string_view line : lines)
            view.lines.push_back({.text = std::string(line), .top = 0, .lacking = line == lines.back()});
    }
    views[0].name = "WWWWWWWWWW";
    views[1].name = "Corvo Negro";
    views[1].lines.erase(views[1].lines.begin() + 2);
    views[2].missing = "Nao WWWWWWWWWW WWWWWWWWWW.";
    views[2].lines.clear();
    return views;
}

// Every text of `texts` is inside `window` and as wide as in `whole`, where nothing limits it.
void ExpectWhole(const std::vector<DrawnPiece>& texts, const std::vector<DrawnPiece>& whole, const Box& window)
{
    ASSERT_EQ(texts.size(), whole.size());
    for (std::size_t text = 0; text < texts.size(); ++text)
    {
        SCOPED_TRACE(std::format("text {} at {}", text, ::testing::PrintToString(texts[text].seen)));
        EXPECT_TRUE(IsInside(texts[text].seen, window, HalfAPixel));
        // A text at the right of its box leaves it to the left.
        EXPECT_NEAR(texts[text].seen.left, whole[text].box.left, HalfAPixel);
        EXPECT_NEAR(texts[text].seen.right, whole[text].box.right, HalfAPixel);
    }
}

TEST_F(ExampleQuestPetTest, NoTextLeavesItsWindowNorIsCut)
{
    // The buttons' helps may go from their own window's edge to the character's.
    const Box bothWindows{260.0f, 0.0f, 640.0f, 433.0f};
    std::vector<Quests::QuestView> quests = TheLongestQuests(
        QuestOf("junto-en-curso-pedidos-2"), QuestOf("junto-disponible-zen-5000"), QuestOf("junto-lista-cierre-ayuda"));
    const std::vector<Quests::QuestView> dialogs = TheGamesDialogs(Quests::QuestAvailable);
    quests.insert(quests.end(), dialogs.begin(), dialogs.end());
    const std::vector<Pets::PetView> pets =
        TheLongestPets(PetOf("caballo-con-cetro"), PetOf("cuervo-ayuda-1"), PetOf("caballo-ausente"));
    const Pets::PetView label = PetOf("etiqueta-orden-5");
    // Without its limits a text runs as long as it is. Each of these adds to one file.
    constexpr const char* Unlimited = ".letra { overflow: visible; text-overflow: clip; }";
    Tests::GuiSkins unlimitedQuests;
    unlimitedQuests.Append("misiones.rcss", Unlimited);
    Tests::GuiSkins unlimitedPets;
    unlimitedPets.Append("mascota.rcss", Unlimited);
    const auto expectWhole = [&](Core::PixelSize screen)
    {
        std::array<std::vector<DrawnWindow>, 2> drawn;
        // One host at a time: the process has one RmlUi.
        for (std::size_t pass = 0; pass < drawn.size(); ++pass)
        {
            {
                Tests::QuestWindowsRig windows(screen, pass == 0 ? nullptr : &unlimitedQuests, std::string(Example));
                ASSERT_NE(windows.quests, nullptr);
                for (const Quests::QuestView& view : quests)
                    drawn[pass].push_back(Draw(windows, view));
            }
            Tests::PetWindowsRig windows(screen, pass == 0 ? nullptr : &unlimitedPets, std::string(Example));
            ASSERT_NE(windows.pet, nullptr);
            for (const Pets::PetView& view : pets)
                drawn[pass].push_back(Draw(windows, PetLayer::Window, view));
            drawn[pass].push_back(Draw(windows, PetLayer::Raven, label));
        }
        for (std::size_t view = 0; view < drawn[0].size(); ++view)
        {
            SCOPED_TRACE(std::format("view {}", view));
            ExpectWhole(drawn[0][view].texts, drawn[1][view].texts, bothWindows);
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

std::tuple<float, float, float> ColorOf(const DrawnPiece& piece)
{
    return {piece.color.r, piece.color.g, piece.color.b};
}

// An item that is missing differs from one that is there in its name's color and in its mark; the button is gold only
// with all of them, and has a look of its own while it is pressed.
TEST_F(ExampleQuestPetTest, WhatIsMissingShows)
{
    Tests::QuestWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.quests, nullptr);
    Quests::QuestView view = QuestOf("solo-en-curso-completa");
    ASSERT_EQ(view.askedItems.size(), 2u);
    const DrawnWindow all = Draw(windows, view);
    const Box window = BoxOf(m_quest.alone);
    const auto rowOf = [this, &window](std::size_t item)
    {
        const Box box = ItemBox(m_quest.items, item);
        return Box{box.right, box.top, window.right, box.bottom};
    };
    const auto markOf = [&rowOf](const DrawnWindow& drawn, std::size_t item)
    {
        const auto mark = std::ranges::find_if(drawn.art, [&rowOf, item](const DrawnPiece& piece)
                                               { return IsInside(piece.box, rowOf(item), HalfAPixel); });
        return mark == drawn.art.end() ? Render::TextureSlot{} : *mark->texture;
    };
    view.askedItems[0].missing = true;
    view.finish = Quests::FinishKind::Missing;
    view.finishLabelKind = Quests::FinishLabelKind::LastPresent;
    const DrawnWindow one = Draw(windows, view);

    EXPECT_NE(ColorOf(TextsIn(all, rowOf(0)).at(0)), ColorOf(TextsIn(one, rowOf(0)).at(0)));
    EXPECT_EQ(ColorOf(TextsIn(all, rowOf(1)).at(0)), ColorOf(TextsIn(one, rowOf(1)).at(0)));
    EXPECT_NE(markOf(all, 0).value, markOf(one, 0).value);
    EXPECT_EQ(markOf(all, 1).value, markOf(one, 1).value);

    // The art that shows and its label's color, in the button's four looks: whole and missing, each also pressed.
    const Box finish = BoxOf(m_quest.finish, m_quest.alone);
    std::set<std::uint32_t> looks;
    std::array<std::tuple<float, float, float>, 4> labels;
    for (std::size_t look = 0; look < labels.size(); ++look)
    {
        const bool whole = look < 2;
        const bool pressed = look % 2 == 1;
        view.finishLabelKind = whole ? Quests::FinishLabelKind::Complete : Quests::FinishLabelKind::LastMissing;
        view.finish =
            pressed ? Quests::FinishKind::Pressed : (whole ? Quests::FinishKind::Normal : Quests::FinishKind::Missing);
        const DrawnWindow drawn = Draw(windows, view);
        looks.insert(TopArtOn(drawn, finish));
        labels.at(look) = ColorOf(TextsIn(drawn, finish).at(0));
    }
    EXPECT_EQ(looks.size(), labels.size());
    EXPECT_EQ(labels[0], labels[1]);
    EXPECT_EQ(labels[2], labels[3]);
    EXPECT_NE(labels[0], labels[2]);
}

// The zen's kinds, and an answer under the mouse.
TEST_F(ExampleQuestPetTest, TheZenAndTheAnswersHaveTheirKindsColors)
{
    Tests::QuestWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.quests, nullptr);
    Quests::QuestView view = QuestOf("solo-disponible-zen-5000");
    std::set<std::tuple<float, float, float>> amounts;
    for (const Ui::ZenKind kind :
         {Ui::ZenKind::Little, Ui::ZenKind::HundredThousand, Ui::ZenKind::Million, Ui::ZenKind::TenMillion})
    {
        view.zenKind = kind;
        const DrawnWindow drawn = Draw(windows, view);
        const auto lowest = std::ranges::max_element(drawn.texts, {}, [](const DrawnPiece& text)
                                                     { return std::pair{text.box.bottom, text.box.right}; });
        ASSERT_NE(lowest, drawn.texts.end());
        amounts.insert(ColorOf(*lowest));
    }
    EXPECT_EQ(amounts.size(), 4u);

    ASSERT_GE(view.answers.size(), 2u);
    const DrawnWindow quiet = Draw(windows, view);
    view.answers[1].hovered = true;
    const DrawnWindow hovered = Draw(windows, view);
    for (std::size_t answer = 0; answer < view.answers.size(); ++answer)
    {
        const Box row = AnswerBox(view.answers[answer], m_quest.alone);
        const bool changes = answer == 1;
        EXPECT_EQ(ColorOf(TextsIn(quiet, row).at(0)) != ColorOf(TextsIn(hovered, row).at(0)), changes) << answer;
        ASSERT_NE(ArtOn(quiet, row), nullptr);
        ASSERT_NE(ArtOn(hovered, row), nullptr);
        EXPECT_EQ(*ArtOn(quiet, row)->texture != *ArtOn(hovered, row)->texture, changes) << answer;
    }
}

// The chosen tab of the two windows, in another color and with a line under it that the others do not have.
TEST_F(ExampleQuestPetTest, TheChosenTabStandsOut)
{
    // Which tabs have a line, and each name's color.
    const auto look = [](const DrawnWindow& drawn, const std::vector<Box>& tabs)
    {
        std::vector<std::pair<bool, std::tuple<float, float, float>>> seen;
        for (const Box& tab : tabs)
        {
            const bool lined =
                std::ranges::any_of(drawn.art,
                                    [&tab](const DrawnPiece& piece) {
                                        return IsInside(piece.box, tab, HalfAPixel) &&
                                               piece.box.right - piece.box.left > (tab.right - tab.left) / 2;
                                    });
            seen.emplace_back(lined, ColorOf(TextsIn(drawn, tab).at(0)));
        }
        return seen;
    };
    const auto expectChosen = [](const auto& seen, std::size_t chosen)
    {
        for (std::size_t tab = 0; tab < seen.size(); ++tab)
        {
            EXPECT_EQ(seen[tab].first, tab == chosen) << tab;
            EXPECT_EQ(seen[tab].second == seen[chosen].second, tab == chosen) << tab;
        }
    };
    {
        Tests::QuestWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
        ASSERT_NE(windows.quests, nullptr);
        std::size_t chosen = 0;
        for (const std::string_view name : {"solo-lista-1", "solo-lista-pestania-1", "solo-lista-pestania-2"})
        {
            SCOPED_TRACE(name);
            const DrawnWindow drawn = Draw(windows, QuestOf(name));
            std::vector<Box> tabs;
            for (const LayoutBox& tab : m_quest.tabs)
                tabs.push_back(BoxOf(tab, m_quest.alone));
            expectChosen(look(drawn, tabs), chosen++);
        }
    }
    Tests::PetWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.pet, nullptr);
    std::size_t chosen = 0;
    for (const std::string_view name : {"caballo-sin-cetro", "cuervo"})
    {
        SCOPED_TRACE(name);
        const DrawnWindow drawn = Draw(windows, PetLayer::Window, PetOf(name));
        expectChosen(look(drawn, {BoxOf(m_pet.tabs[0], m_pet.window), BoxOf(m_pet.tabs[1], m_pet.window)}), chosen++);
    }
}

// The two buttons: with the mouse over them, and with their window open.
TEST_F(ExampleQuestPetTest, TheButtonsShowTheMouseAndTheOpenWindow)
{
    {
        Tests::QuestWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
        ASSERT_NE(windows.quests, nullptr);
        std::set<std::uint32_t> looks;
        for (const std::string_view name : {"boton-cerrado", "boton-cerrado-ayuda", "boton-abierto"})
        {
            const DrawnWindow drawn = Draw(windows, QuestOf(name));
            looks.insert(TopArtOn(drawn, BoxOf(m_quest.button)));
        }
        EXPECT_EQ(looks.size(), 3u);
    }
    Tests::PetWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.pet, nullptr);
    std::set<std::uint32_t> looks;
    for (const std::string_view name : {"boton-cerrado", "boton-cerrado-ayuda", "boton-abierto"})
    {
        const DrawnWindow drawn = Draw(windows, PetLayer::Window, PetOf(name));
        looks.insert(TopArtOn(drawn, BoxOf(m_pet.button)));
    }
    EXPECT_EQ(looks.size(), 3u);
}

// The example's PNG `name`.
Data::Textures::Texture PictureOf(std::string_view name)
{
    const std::optional<std::vector<char>> bytes =
        Tests::ReadFileBytes(InterfaceRoot() / "skins" / Example / std::format("{}.png", name));
    EXPECT_TRUE(bytes.has_value()) << name;
    if (!bytes.has_value())
        return {};
    auto decoded = Data::Textures::DecodePng(std::as_bytes(std::span(*bytes)));
    EXPECT_TRUE(decoded.HasValue()) << name;
    return decoded.HasValue() ? std::move(decoded).Value() : Data::Textures::Texture{};
}

constexpr std::size_t Channels = 4;
constexpr std::size_t Alpha = Channels - 1;
constexpr int Most = 255;

// Whether `drawn` is `picture` with its colors, which the GUI multiplies by their alpha.
bool IsThePicture(const Data::Textures::Texture& drawn, const Data::Textures::Texture& picture)
{
    if (!IsOneOf(std::span(&picture, 1), drawn))
        return false;
    for (std::size_t value = 0; value < picture.pixels.size(); ++value)
    {
        if (value % Channels == Alpha)
            continue;
        const int alpha = picture.pixels[value - value % Channels + Alpha];
        const int multiplied = picture.pixels[value] * alpha / Most;
        if (std::abs(drawn.pixels[value] - multiplied) > 1)
            return false;
    }
    return true;
}

bool IsGrey(const Data::Textures::Texture& picture)
{
    for (std::size_t pixel = 0; pixel < picture.pixels.size(); pixel += Channels)
    {
        if (picture.pixels[pixel] != picture.pixels[pixel + 1] || picture.pixels[pixel] != picture.pixels[pixel + 2])
            return false;
    }
    return true;
}

// A silhouette as the ones of the inventory's empty boxes: most of its solid part is of one dark tone, which is the
// darkest, and its edge is much lighter.
bool IsFlatWithALighterEdge(const Data::Textures::Texture& picture)
{
    std::vector<int> solid;
    for (std::size_t pixel = 0; pixel < picture.pixels.size(); pixel += Channels)
    {
        if (picture.pixels[pixel + Alpha] == Most)
            solid.push_back(picture.pixels[pixel]);
    }
    if (solid.empty())
        return false;
    const auto [dark, light] = std::ranges::minmax(solid);
    const auto darkOnes = static_cast<std::size_t>(std::ranges::count(solid, dark));
    constexpr int MuchLighter = 60;
    return darkOnes * 2 > solid.size() && light - dark > MuchLighter;
}

// The horse's tab has the horse and the raven's the raven, in their own colors; without the pet, its flat outline,
// tinted as what an empty box of the inventory waits for. None is stretched, nor under a text.
TEST_F(ExampleQuestPetTest, ThePortraitIsTheTabsPet)
{
    struct Portrait
    {
        std::string_view state;
        std::string_view file;
        bool missing = false;
    };
    constexpr std::array<Portrait, 4> Portraits{{{"caballo-sin-cetro", "mascota-caballo"},
                                                 {"cuervo", "mascota-cuervo"},
                                                 {"caballo-ausente", "mascota-sin-caballo", true},
                                                 {"cuervo-sin-cuervo", "mascota-sin-cuervo", true}}};
    constexpr float PixelsAUnit = 4.0f;
    Tests::PetWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.pet, nullptr);
    std::vector<Data::Textures::Texture> pictures;
    for (const Portrait& portrait : Portraits)
        pictures.push_back(PictureOf(portrait.file));
    for (const auto& [state, file, missing] : Portraits)
    {
        SCOPED_TRACE(state);
        const DrawnWindow drawn = Draw(windows, PetLayer::Window, PetOf(state));
        std::vector<std::string_view> shown;
        DrawnPiece portrait;
        for (const DrawnPiece& piece : drawn.art)
        {
            const auto texture = windows.documents.store.Find(*piece.texture);
            for (std::size_t picture = 0; texture.has_value() && picture < pictures.size(); ++picture)
            {
                if (!IsThePicture(texture->texture, pictures[picture]))
                    continue;
                shown.push_back(Portraits.at(picture).file);
                portrait = piece;
            }
        }
        ASSERT_EQ(shown, std::vector{file});

        const Data::Textures::Texture picture = PictureOf(file);
        EXPECT_EQ(IsGrey(picture), missing);
        EXPECT_EQ(IsFlatWithALighterEdge(picture), missing);
        if (missing)
            EXPECT_NEAR(portrait.color.a, static_cast<float>(0xb0) / static_cast<float>(Most), 0.01f);
        else
            EXPECT_EQ(portrait.color, glm::vec4(1.0f));
        EXPECT_NEAR(portrait.box.Width(), static_cast<float>(picture.width) / PixelsAUnit, HalfAPixel);
        EXPECT_NEAR(portrait.box.Height(), static_cast<float>(picture.height) / PixelsAUnit, HalfAPixel);
        const Box window = BoxOf(m_pet.window);
        EXPECT_TRUE(IsInside(portrait.box, window, 0.0f));
        EXPECT_NEAR(portrait.box.left - window.left, window.right - portrait.box.right, 2.0f * HalfAPixel);
        for (const DrawnPiece& text : drawn.texts)
            EXPECT_FALSE(Overlap(text.box, portrait.box)) << ::testing::PrintToString(text.box);
    }
}

// The life's fill in the gauge at `row`, or none.
std::optional<Box> FillIn(const DrawnWindow& drawn, const Box& row)
{
    // The fill is the one art of the row that starts one unit in and is lower than its well.
    const auto fill = std::ranges::find_if(drawn.art,
                                           [&row](const DrawnPiece& piece) {
                                               return IsInside(piece.box, row, HalfAPixel) &&
                                                      piece.box.bottom - piece.box.top < row.bottom - row.top - 1.0f;
                                           });
    return fill == drawn.art.end() ? std::nullopt : std::optional(fill->box);
}

// The life fills its gauge, in the window and in the label, by the model's number.
TEST_F(ExampleQuestPetTest, TheLifesGaugesFollowTheModel)
{
    constexpr float Whole = 143.0f;
    Tests::PetWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.pet, nullptr);
    Pets::PetView view = PetOf("caballo-durabilidad-255");
    EXPECT_FLOAT_EQ(view.durabilityWidth, Whole);
    const Box well{273.0f, 247.0f, 437.0f, 259.0f};
    const std::optional<Box> whole = FillIn(Draw(windows, PetLayer::Window, view), well);
    ASSERT_TRUE(whole.has_value());
    EXPECT_NEAR(whole->left, well.left + 1.0f, HalfAPixel);
    EXPECT_NEAR(whole->right, well.right - 1.0f, HalfAPixel);
    view.durabilityWidth = Whole / 2.0f;
    const std::optional<Box> half = FillIn(Draw(windows, PetLayer::Window, view), well);
    ASSERT_TRUE(half.has_value());
    EXPECT_NEAR(half->right - half->left, (whole->right - whole->left) / 2.0f, HalfAPixel);

    Pets::PetView label = PetOf("etiqueta-barra-255");
    const Box top{label.ravenLeft, 17.0f, label.ravenLeft + 54.0f, 24.0f};
    const std::optional<Box> full = FillIn(Draw(windows, PetLayer::Raven, label), top);
    ASSERT_TRUE(full.has_value());
    label.gaugeFill /= 2;
    const std::optional<Box> less = FillIn(Draw(windows, PetLayer::Raven, label), top);
    ASSERT_TRUE(less.has_value());
    EXPECT_NEAR(less->right - less->left, (full->right - full->left) / 2.0f, HalfAPixel);
}

// The game's icons, of 20 x 28, in `row`.
std::ptrdiff_t IconsIn(const DrawnWindow& drawn, const Box& row)
{
    return std::ranges::count_if(drawn.art,
                                 [&row](const DrawnPiece& piece)
                                 {
                                     return IsInside(piece.box, row, HalfAPixel) &&
                                            std::abs(piece.box.right - piece.box.left - 20.0f) < HalfAPixel &&
                                            std::abs(piece.box.bottom - piece.box.top - 28.0f) < HalfAPixel;
                                 });
}

// The order that the raven follows is the gold one of the list, the leadership that falls short is not in the other
// lines' color, and the label's icon has the place that the game asks the mouse for (0x4188f5: 12 wide, from 5 to 25).
TEST_F(ExampleQuestPetTest, TheRavensOrderAndWhatFallsShortShow)
{
    Tests::PetWindowsRig windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_NE(windows.pet, nullptr);
    Pets::PetView view = PetOf("cuervo");
    constexpr float ColumnStep = 32.0f / 256.0f;
    constexpr float FirstColumn = 6.0f / 256.0f;
    for (std::size_t order = 0; order < view.commands.size(); ++order)
    {
        view.orderU = FirstColumn + ColumnStep * static_cast<float>(order);
        const DrawnWindow drawn = Draw(windows, PetLayer::Window, view);
        std::set<std::tuple<float, float, float>> others;
        for (std::size_t command = 0; command < view.commands.size(); ++command)
        {
            if (command != order)
                others.insert(ColorOf(TextsIn(drawn, BoxOf(m_pet.commands[command], m_pet.window)).at(0)));
        }
        EXPECT_EQ(others.size(), 1u);
        for (const LayoutBox& command : m_pet.commands)
            EXPECT_EQ(IconsIn(drawn, BoxOf(command, m_pet.window)), 1);
        EXPECT_FALSE(others.contains(ColorOf(TextsIn(drawn, BoxOf(m_pet.commands[order], m_pet.window)).at(0))));
    }

    const DrawnWindow enough = Draw(windows, PetLayer::Window, view);
    view.lines.back().lacking = true;
    const DrawnWindow lacking = Draw(windows, PetLayer::Window, view);
    ASSERT_EQ(enough.texts.size(), lacking.texts.size());
    std::size_t changed = 0;
    for (std::size_t text = 0; text < enough.texts.size(); ++text)
        changed += ColorOf(enough.texts[text]) != ColorOf(lacking.texts[text]) ? 1u : 0u;
    EXPECT_EQ(changed, 1u);

    const DrawnWindow label = Draw(windows, PetLayer::Raven, view);
    const Box asked{view.orderLeft, 5.0f, view.orderLeft + 12.0f, 25.0f};
    EXPECT_TRUE(std::ranges::any_of(
        label.art, [&asked](const DrawnPiece& piece)
        { return IsInside(asked, piece.box, HalfAPixel) && !IsInside(piece.box, asked, HalfAPixel); }));
}
} // namespace
} // namespace Client::GameGui

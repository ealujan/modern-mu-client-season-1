#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Input/Key.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Pets/GamePetWindow.h"
#include "Pets/PetView.h"
#include "Kernel/WindowLayouts.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/CharacterScenes.h"
#include "support/QuestDocuments.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/ScopedInterfaceScale.h"
#include "Party/PartyView.h"
#include "Hud/CharacterView.h"
#include "Hud/InventoryView.h"

#include <functional>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The character window, the pet window with the raven's label and the quest window, recorded before they move to
// season1 documents (character family Task 2): their quads and what they leave in the batch and the DC, the asked
// items' 3D origins, and the presses on them with the packets they send.
namespace
{
using Client::Tests::CharacterScene;
using Client::Tests::FamilyState;
using Client::Tests::FamilyWindow;
using Client::Tests::RecordedCase;

std::filesystem::path DataOf(FamilyWindow window, std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / Client::Tests::WindowName(window) / name;
}

constexpr std::string_view HandOffHeader =
    "character Task 2, lesson 17: the batch's hand-offs of the windows, of two kinds.\n"
    "A case named like a state of quads.txt is the batch's state after that state, as the ported drawing left it.\n"
    "\"in <window> <start>\" is the batch when that window starts drawing in a real GuiScene frame, and \"out "
    "<window>\n"
    "<start>\" the batch when the next ported piece of the frame starts (the inventory after the character, the pet\n"
    "after the quest and panel 0x2000 after the pet). <start> is which windows the frame has open. Every in and out\n"
    "is read by a spy at the seam of PanelRegistry::DrawTheWindows, so none is derived from the stage before. The\n"
    "documents tasks' TheNextPortedPieceGetsTheSameState checks against these lines.";

constexpr std::string_view AfterHeader =
    "character Task 2, Step 1: per state and size, what the ported drawing of ca8a9f39 left besides its quads: the\n"
    "rand() state after it (the own record's accesses, the skill's 60 and the horse's damage), the DC's text colors\n"
    "and font (hud.textColors, hud.dcFont), the last text measure (0x77f31b8, 0x77f31bc), the corners, the pet's\n"
    "0x723911 and the mouse's click and release.";

constexpr std::string_view ItemsHeader =
    "character Task 2, Step 1: the 3D items the quest dialog asks for, at 1024 x 768 and 1920 x 1080 (the Right\n"
    "canvas's pass): the origins of the triangles in the order they are drawn, as bits, and the rand() and the angles\n"
    "after them, as the ported code of ca8a9f39 drew them.";

bool IsASeam(const RecordedCase& recorded)
{
    return recorded.name.starts_with("in ") || recorded.name.starts_with("out ");
}

// What handoff.txt of `window` holds now, split in the states' leaves and the seams' in and out (nothing before the
// file is recorded).
std::vector<RecordedCase> HandOffFileOf(FamilyWindow window, bool seams)
{
    const std::filesystem::path path = DataOf(window, "handoff.txt");
    std::vector<RecordedCase> kept;
    if (!std::filesystem::exists(path))
        return kept;
    for (RecordedCase& recorded : Client::Tests::ReadRecordedCases(path))
    {
        if (IsASeam(recorded) == seams)
            kept.push_back(std::move(recorded));
    }
    return kept;
}

void WriteHandOffFile(FamilyWindow window, const std::vector<RecordedCase>& leaves,
                      const std::vector<RecordedCase>& seams)
{
    std::vector<RecordedCase> all = leaves;
    all.insert(all.end(), seams.begin(), seams.end());
    Client::Tests::WriteRecordedCases(DataOf(window, "handoff.txt"), all, HandOffHeader);
}

class CharacterFamilyTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // Every state of `window` at both sizes, drawn.
    std::vector<Client::Tests::FamilyDrawn> DrawnEverywhere(FamilyWindow window)
    {
        std::vector<Client::Tests::FamilyDrawn> drawn;
        for (const FamilyState& state : Client::Tests::FamilyStates(window))
        {
            for (const Client::Core::PixelSize screen : Client::Tests::FamilyScreens)
            {
                drawn.push_back(Client::Tests::DrawnFamilyState(m_data, state, screen));
                EXPECT_TRUE(drawn.back().drawn) << state.name << ": " << drawn.back().error;
            }
        }
        return drawn;
    }

    Client::Tables::GameData m_data;
};

// Every state at both sizes leaves the rand(), the DC's colors and font, the last measure, the corners, the pet's
// 0x723911 and the mouse's click as the ported drawing did.
TEST_F(CharacterFamilyTest, TheWindowsLeaveTheRandAndTheDcAsTheyWere)
{
    for (const FamilyWindow window : {FamilyWindow::Character, FamilyWindow::Pet, FamilyWindow::Quest})
    {
        SCOPED_TRACE(Client::Tests::WindowName(window));
        std::vector<std::string> lines;
        for (const Client::Tests::FamilyDrawn& state : DrawnEverywhere(window))
            lines.push_back(state.after);
        for (const std::string& differ :
             Client::Tests::CompareOrRecord(DataOf(window, "after.txt"), lines, AfterHeader))
            ADD_FAILURE() << differ;
    }
}

// What a state draws and leaves at both sizes, without its name: two states with the same one are twins.
struct StateLook
{
    std::vector<Client::Tests::DrawnVertex> vertices;
    std::string after;
};

std::string AfterWithoutTheName(const std::string& line)
{
    const std::size_t rand = line.find(" rand=");
    return rand == std::string::npos ? line : line.substr(rand);
}

// Lesson 13: a state named for a difference draws differently from its plain twin. The groups below are the states the
// code cannot tell apart, each for the reason beside it; any other pair of states that draws and leaves the same is
// a silent twin and fails.
const std::vector<std::vector<std::string>>& TheTwinsOf(FamilyWindow window)
{
    static const std::vector<std::vector<std::string>> Character{
        // The hero's PK level is 3, the fade at 1000 is exactly 1 and no set gives no rate: the plain state.
        {"clase-caballero", "sin-conjunto-sin-tasa", "pk-3", "fundido-1"},
        // A party of 2 adds nothing to the agility bonus (it starts at 3).
        {"danio-agilidad-sin-grupo", "danio-agilidad-grupo-2"},
        // No left button down: the button is not pressed.
        {"puntos", "boton-0-sin-apretar"},
        // The help is drawn from the close button's first unit.
        {"cierre-ayuda", "cierre-ayuda-borde"},
    };
    static const std::vector<std::vector<std::string>> Pet{
        // The Dark Horse, its durability 128 and its leadership enough or just enough: the plain open state.
        {"boton-abierto", "caballo-sin-cetro", "caballo-liderazgo-justo", "caballo-durabilidad-128"},
        // The help of the first command: its icon's edges.
        {"cuervo-ayuda-0", "cuervo-ayuda-borde-arriba", "cuervo-ayuda-borde-abajo"},
        // Every pet from 0x1c12 to 0x1c16 and Fenrir shift the label by the Dark Horse's 60; order 0 is the default.
        {"etiqueta-640", "etiqueta-mascota-1c12", "etiqueta-mascota-1c13", "etiqueta-mascota-1c14",
         "etiqueta-mascota-1c15", "etiqueta-mascota-1c16", "etiqueta-fenrir", "etiqueta-barra-102",
         "etiqueta-orden-0-sin-ayuda"},
        {"etiqueta-con-grupo", "etiqueta-fenrir-con-grupo"},
        // 0x1c11 and 0x1c17 shift nothing, as no pet.
        {"etiqueta-mascota-1c11", "etiqueta-mascota-1c17", "etiqueta-sin-mascota"},
        // The order's help is drawn from the icon's edges inside, and not outside.
        {"etiqueta-orden-3", "etiqueta-orden-3-izquierda-dentro", "etiqueta-orden-3-derecha-dentro",
         "etiqueta-orden-3-arriba-dentro", "etiqueta-orden-3-abajo-dentro"},
        {"etiqueta-orden-3-sin-ayuda", "etiqueta-orden-3-izquierda-fuera", "etiqueta-orden-3-derecha-fuera",
         "etiqueta-orden-3-arriba-fuera", "etiqueta-orden-3-abajo-fuera"},
        // Fenrir shifts the label as the Dark Horse does.
        {"etiqueta-orden-4", "etiqueta-orden-fenrir"},
    };
    static const std::vector<std::vector<std::string>> Quest{
        // The dialogs of the answers' tables are the same dialogs: 3x2 is the not-started one, 1x2 the failed one and
        // 1x1 the done one.
        {"solo-sin-empezar", "solo-respuestas-3x2"},
        {"solo-condicion-fallida", "solo-respuestas-1x2"},
        {"solo-hecha", "solo-respuestas-1x1"},
        {"junto-sin-empezar", "junto-respuestas-3x2"},
        {"junto-condicion-fallida", "junto-respuestas-1x2"},
        {"junto-hecha", "junto-respuestas-1x1"},
        // The red hover needs the mouse in the answers' column (x + 0x6a) and the answer's rows: past the edge, or on
        // a row below the last, it draws nothing (Q-C870, Q-C871).
        {"solo-respuestas-4x2", "solo-respuesta-encima-lejos", "solo-respuesta-encima-borde"},
        {"junto-respuestas-4x2", "junto-respuesta-encima-lejos", "junto-respuesta-encima-borde"},
        // The truncating division: 10 above the first answer is the first.
        {"solo-respuesta-0-encima", "solo-respuesta-encima-arriba"},
        {"junto-respuesta-0-encima", "junto-respuesta-encima-arriba"},
        // The list ignores the state 3, and the button's help starts at its first unit.
        {"solo-lista-0", "solo-lista-estado-3"},
        {"junto-lista-0", "junto-lista-estado-3"},
        {"junto-lista-1", "boton-abierto"},
        {"boton-abierto-ayuda", "boton-abierto-borde"},
    };
    switch (window)
    {
    case FamilyWindow::Character:
        return Character;
    case FamilyWindow::Pet:
        return Pet;
    case FamilyWindow::Quest:
        return Quest;
    }
    return Character;
}

TEST_F(CharacterFamilyTest, NoStateIsASilentTwinOfAnother)
{
    for (const FamilyWindow window : {FamilyWindow::Character, FamilyWindow::Pet, FamilyWindow::Quest})
    {
        SCOPED_TRACE(Client::Tests::WindowName(window));
        const std::vector<FamilyState> states = Client::Tests::FamilyStates(window);
        std::vector<StateLook> looks;
        // The vertices are the recorded ones: the windows' documents draw them.
        const std::vector<RecordedCase> recordedQuads = Client::Tests::ReadRecordedCases(DataOf(window, "quads.txt"));
        std::size_t recordedCase = 0;
        for (const FamilyState& state : states)
        {
            StateLook look;
            for (const Client::Core::PixelSize screen : Client::Tests::FamilyScreens)
            {
                Client::Tests::FamilyDrawn drawn = Client::Tests::DrawnFamilyState(m_data, state, screen);
                ASSERT_LT(recordedCase, recordedQuads.size());
                ASSERT_EQ(recordedQuads[recordedCase].name, drawn.quads.name);
                drawn.quads = recordedQuads[recordedCase++];
                look.vertices.insert(look.vertices.end(), drawn.quads.vertices.begin(), drawn.quads.vertices.end());
                look.after += AfterWithoutTheName(drawn.after);
            }
            looks.push_back(std::move(look));
        }
        // The twins found, each as the names of its states in the order of the states.
        std::vector<std::vector<std::string>> found;
        std::vector<bool> grouped(states.size(), false);
        for (std::size_t first = 0; first < states.size(); ++first)
        {
            if (grouped[first])
                continue;
            std::vector<std::string> twins{states[first].name};
            for (std::size_t other = first + 1; other < states.size(); ++other)
            {
                if (looks[first].after == looks[other].after && looks[first].vertices == looks[other].vertices)
                {
                    twins.push_back(states[other].name);
                    grouped[other] = true;
                }
            }
            if (twins.size() > 1)
                found.push_back(std::move(twins));
        }
        for (const std::vector<std::string>& twins : found)
        {
            std::string names;
            for (const std::string& name : twins)
                names += name + " ";
            EXPECT_TRUE(std::ranges::find(TheTwinsOf(window), twins) != TheTwinsOf(window).end())
                << "silent twins: " << names;
        }
        for (const std::vector<std::string>& twins : TheTwinsOf(window))
            EXPECT_TRUE(std::ranges::find(found, twins) != found.end()) << "no longer twins: " << twins.front();
    }
}

bool HasAskedItems(const FamilyState& state)
{
    return state.window == FamilyWindow::Quest &&
           (state.name.find("en-curso") != std::string::npos || state.name.find("terminar") != std::string::npos ||
            state.name.find("sin-empezar") != std::string::npos || state.name.find("lista-1") != std::string::npos);
}

// The quest dialog's asked items stand where they stood in the 3D pass: the same origins, rand() and angles.
TEST_F(CharacterFamilyTest, TheAskedItemsStandWhereTheyStood)
{
    std::vector<std::string> played;
    for (const FamilyState& state : Client::Tests::FamilyStates(FamilyWindow::Quest))
    {
        if (!HasAskedItems(state))
            continue;
        for (const Client::Core::PixelSize screen : Client::Tests::FamilyScreens)
        {
            for (std::string& line : Client::Tests::QuestItemsOf(m_data, state, screen))
                played.push_back(std::move(line));
        }
    }
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf(FamilyWindow::Quest, "items.txt"), played, ItemsHeader))
        ADD_FAILURE() << differ;
}

using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::Gesture;
using Client::Tests::ScenePress;

// ------------------------------------------------------------------------------------------------------------------
// The presses

constexpr std::string_view PressesHeader =
    "character Task 2, Step 1: each frame of the presses on the {} (test_character_family_scenes.cpp's stretches) at\n"
    "1920 x 1080 on the Right canvas, recorded with the ported rectangles of ca8a9f39: the state after the step, the\n"
    "rand() after the draw with the texts it drew, the packets the GameServer got, and the family's probe.";

std::string PressesHeaderOf(std::string_view windows)
{
    return std::vformat(PressesHeader, std::make_format_args(windows));
}

ScenePress At(Gesture gesture, float x, float y, const char* note, Key key = Key{})
{
    return {gesture, Canvas::Right, {x, y}, key, note};
}

ScenePress AtTop(Gesture gesture, float x, float y, const char* note)
{
    return {gesture, Canvas::RightTop, {x, y}, Key{}, note};
}

// The middle of a unit: the .5 that lands on its own unit at 2.25 pixels a unit (a whole x lands one unit lower).
float Unit(int value)
{
    return static_cast<float>(value) + 0.5f;
}

ScenePress OnUnit(Gesture gesture, int x, int y, const std::string& note)
{
    ScenePress press = At(gesture, Unit(x), Unit(y), "");
    press.note = note;
    return press;
}

ScenePress Held(float x, float y, const char* note, std::int32_t frames)
{
    ScenePress press = At(Gesture::Held, x, y, note);
    press.frames = frames;
    return press;
}

// The same items in the column the document gives (items.txt again): the quest's turn shows the document, which
// writes the layout the 3D pass reads.
TEST_F(CharacterFamilyTest, TheAskedItemsStandInTheDocumentsColumn)
{
    std::vector<std::string> lines;
    for (const FamilyState& state : Client::Tests::FamilyStates(FamilyWindow::Quest))
    {
        if (!HasAskedItems(state))
            continue;
        for (const Client::Core::PixelSize screen : Client::Tests::FamilyScreens)
        {
            Client::Tests::QuestWindowsRig windows(screen);
            ASSERT_NE(windows.quests, nullptr);
            CharacterScene shown(m_data);
            ASSERT_TRUE(Client::Tests::DrawTheQuestState(shown, state, screen, windows.Ports()).HasValue());
            const Client::Kernel::QuestLayout layout = shown.world.States().quest.layout;
            FamilyState placed = state;
            placed.setUp = [&state, layout](CharacterScene& scene)
            {
                state.setUp(scene);
                scene.world.States().quest.layout = layout;
            };
            for (std::string& line : Client::Tests::QuestItemsOf(m_data, placed, screen))
                lines.push_back(std::move(line));
        }
    }
    ASSERT_FALSE(Client::Tests::RecordingGuiData()) << "TheAskedItemsStandWhereTheyStood records";
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf(FamilyWindow::Quest, "items.txt"), lines, ItemsHeader))
        ADD_FAILURE() << differ;
}

// A press one unit inside and one outside each side of the box of the units [left, right] × [top, bottom], both ends
// included: the units are the game's, whatever its comparison (a box that takes its start and not its end gives its
// last unit as right − 1).
struct Edge
{
    int x;
    int y;
    std::string note;
};

std::vector<Edge> EdgesOf(int left, int top, int right, int bottom)
{
    const int midX = (left + right) / 2;
    const int midY = (top + bottom) / 2;
    return {{left, midY, "left-in"},        {left - 1, midY, "left-out"},    {right, midY, "right-in"},
            {right + 1, midY, "right-out"}, {midX, top, "top-in"},           {midX, top - 1, "top-out"},
            {midX, bottom, "bottom-in"},    {midX, bottom + 1, "bottom-out"}};
}

// What a stretch starts with. The windows are opened by the stretch's presses or set open here, as a real frame leaves
// them.
enum class Start : std::uint8_t
{
    Closed,
    Character,
    CharacterAndPet,
    // The pet window on the raven's tab.
    CharacterAndPetOnTheRaven,
    QuestList,
    QuestListBesideTheCharacter,
    // The dialog of the quest 0 (answers at 250) or of quest 11 in progress with `items` of its items, alone or beside
    // the character.
    QuestDialog,
    QuestDialogBeside,
    QuestInProgress,
    QuestInProgressBeside,
    QuestInProgressMissingOne,
};

struct Stretch
{
    std::string name;
    Start start = Start::Closed;
    std::uint8_t heroClass = Client::Tests::KnightClass;
    std::uint16_t points = 0;
    bool horse = false;
    bool raven = false;
    // The zen the hero has (the quest answers check it).
    std::uint32_t zen = 5000;
    // The first frames see the corner of a window never drawn: (0, 0).
    bool neverDrawn = false;
    std::vector<ScenePress> presses{};
};

// The idle step after the last press, which the packet it sent one step before is read in.
ScenePress Idle()
{
    return At(Gesture::Hover, 200.0f, 200.0f, "idle");
}

class CharacterScenesTest : public Client::Tests::GuiScene
{
protected:
    void TheWorld() override
    {
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.mana = 100;
        own.maxMana = 100;
        own.level = 50;
    }

    // The world as a stretch starts: the windows as `start` says, the hero of its class with its points, horse and
    // raven.
    void StartAfresh(const Stretch& stretch)
    {
        constexpr int SettlingFrames = 6;
        for (int step = 0; step < SettlingFrames; ++step)
            Run("settle");
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->GameUi().mouseOnUi = 0;
        m_world->GameUi().capture = 0;
        m_world->Mouse().pendingClick = false;
        m_world->Mouse().releasedClick = false;
        m_world->Mouse().leftHeld = false;
        // As a new session, but the scene keeps its documents.
        const Client::Pets::PetPorts petPorts = m_world->States().petWindow.ports;
        m_world->States().petWindow = Client::Pets::PetWindowState{};
        m_world->States().petWindow.ports = petPorts;
        m_world->Hero().darkSpirit.reset();
        m_world->Hero().pet.model = 0xffff;
        Client::Tests::TheCharacter(*m_world, stretch.heroClass);
        m_world->Panels().character = 0;
        m_world->OwnCharacter().life = 100;
        m_world->OwnCharacter().maxLife = 100;
        m_world->OwnCharacter().mana = 100;
        m_world->OwnCharacter().maxMana = 100;
        m_world->OwnCharacter().levelUpPoints = stretch.points;
        m_world->OwnCharacter().zen = stretch.zen;
        m_world->Hud().characterX = stretch.neverDrawn ? 0 : 0x1c2;
        m_world->Hud().characterY = 0;
        if (stretch.horse)
            Client::Tests::ThePetWindow(*m_world);
        m_world->Panels().character = 0;
        m_world->Panels().delegated.pet = 0;
        m_world->Hero().characterClass = stretch.heroClass;
        m_world->OwnCharacter().characterClass = stretch.heroClass;
        if (!stretch.horse)
            m_world->Hero().pet.model = 0xffff;
        if (stretch.raven)
            Client::Tests::TheRaven(*m_world);
        Client::Tests::TheQuestTables(*m_world);
        m_world->Hero().characterClass = stretch.heroClass;
        m_world->OwnCharacter().characterClass = stretch.heroClass;
        m_world->OwnCharacter().zen = stretch.zen;
        m_world->Panels().delegated.quest = 0;
        OpenAsTheStretchStarts(stretch.start);
        // The quest tables (made by the opening) give the hero 5000 zen: the stretch's zen is what the answers check.
        m_world->OwnCharacter().zen = stretch.zen;
    }

    void CloseThePanels()
    {
        m_world->Panels().character = 0;
        m_world->Panels().delegated.quest = 0;
        m_world->Panels().delegated.pet = 0;
    }

    [[nodiscard]] std::array<int, 3> PanelsOpen()
    {
        const Client::Ui::PanelState& panels = m_world->Panels();
        return {static_cast<int>(panels.character), static_cast<int>(panels.delegated.quest),
                static_cast<int>(panels.delegated.pet)};
    }

    void OpenAsTheStretchStarts(Start start)
    {
        const Client::Tables::TextTable& texts = *m_data->text;
        switch (start)
        {
        case Start::Closed:
            break;
        case Start::Character:
            m_world->Panels().character = 1;
            break;
        case Start::CharacterAndPet:
        case Start::CharacterAndPetOnTheRaven:
            m_world->Panels().character = 1;
            m_world->Panels().delegated.pet = 2;
            m_world->States().petWindow.tab = start == Start::CharacterAndPetOnTheRaven ? 1 : 0;
            break;
        case Start::QuestList:
        case Start::QuestListBesideTheCharacter:
            Client::Tests::PutTheQuestWindow(*m_world, texts, Client::Quests::QuestListWindow, 0,
                                             Client::Quests::QuestInProgress, 10,
                                             start == Start::QuestListBesideTheCharacter);
            break;
        case Start::QuestDialog:
        case Start::QuestDialogBeside:
            Client::Tests::PutTheQuestWindow(*m_world, texts, Client::Quests::QuestDialogWindow, 0,
                                             Client::Quests::QuestNotStarted, 10, start == Start::QuestDialogBeside);
            break;
        case Start::QuestInProgress:
        case Start::QuestInProgressBeside:
        case Start::QuestInProgressMissingOne:
            Client::Tests::PutTheQuestWindow(*m_world, texts, Client::Quests::QuestDialogWindow, 11,
                                             Client::Quests::QuestInProgress, Client::Tests::DialogIndexOf(1, 1),
                                             start == Start::QuestInProgressBeside);
            Client::Tests::GiveTheQuestItems(*m_world, 11, start == Start::QuestInProgressMissingOne ? 1 : 2);
            break;
        }
    }

    // The state after each frame.
    [[nodiscard]] Client::Tests::Probe Probe()
    {
        return [this](const Client::Tests::GuiScene&) { return Client::Tests::CharacterProbe(*m_world, OpenPanels()); };
    }

    [[nodiscard]] std::vector<std::string> PlayedStretch(const Stretch& stretch)
    {
        StartAfresh(stretch);
        std::vector<std::string> lines{std::format("stretch {}", stretch.name)};
        for (const ScenePress& press : stretch.presses)
        {
            std::vector<std::string> frames = Play(press, Probe());
            for (std::string& line : frames)
                lines.push_back(std::move(line));
        }
        return lines;
    }

    // The script of `stretches` against the recording at `path`.
    std::vector<std::string> ExpectTheRecording(const std::filesystem::path& path,
                                                const std::vector<Stretch>& stretches, std::string_view windows,
                                                const std::vector<std::string_view>& packets)
    {
        std::vector<std::string> played;
        for (const Stretch& stretch : stretches)
        {
            for (std::string& line : PlayedStretch(stretch))
                played.push_back(std::move(line));
        }
        // The script reaches each packet its windows send (hex of the frame, as the probe's "sent" prints it).
        for (const std::string_view packet : packets)
        {
            const std::string sent = std::format("| sent {}", packet);
            EXPECT_TRUE(std::ranges::any_of(played, [&sent](const std::string& line)
                                            { return line.find(sent) != std::string::npos; }))
                << "no press sent " << packet;
        }
        for (const std::string& differ : Client::Tests::CompareOrRecord(path, played, PressesHeaderOf(windows)))
            ADD_FAILURE() << differ;
        return played;
    }
};

// ------------------------------------------------------------------------------------------------------------------
// The character

// The stat buttons are at (x + 125, 115 + 60 i), 24 square, with x 450; the close button at (475, 395), 24 square.
constexpr int StatLeft = 575;
constexpr int StatTop = 115;
constexpr int StatStep = 60;
constexpr int ButtonSize = 24;
constexpr int CloseLeft = 475;
constexpr int CloseTop = 395;

std::vector<Stretch> TheCharacterStretches()
{
    std::vector<Stretch> stretches;
    // C opens it (the corner is never seen at 0, 0 by a step: the draw of the opening frame writes it), a hover over
    // the window, the close help and the close button, and C again.
    stretches.push_back(
        {.name = "opening",
         .neverDrawn = true,
         .presses = {
             At(Gesture::Hover, 200.0f, 200.0f, "world"), At(Gesture::Key, 200.0f, 200.0f, "open-with-c", Key::C),
             At(Gesture::Hover, 500.0f, 250.0f, "window"), At(Gesture::Hover, 480.0f, 400.0f, "close-help"),
             At(Gesture::Left, 485.0f, 405.0f, "close"), At(Gesture::Hover, 200.0f, 200.0f, "world-again"),
             At(Gesture::Key, 200.0f, 200.0f, "open-again", Key::C), At(Gesture::Hover, 500.0f, 250.0f, "window-again"),
             At(Gesture::Key, 200.0f, 200.0f, "close-with-c", Key::C), Idle()}});
    // The first opening with C, with the corner never drawn (0, 0 as the .bss leaves it): the step does NOT see (0, 0).
    // StepThePanels (GameUi.cpp:2528) runs before StepTheKeysAndButtons (:2530), which opens the window on C or on the
    // bar's button, so the window's first step comes after its first draw wrote 450, 0 (GameCharacterHud.cpp:813).
    // The press on the stat spends the point, as in any later opening (ruling R7: plan call 3 and Review Focus 1 do not
    // hold for C or the bar button; no path opens the window before the panels' step).
    stretches.push_back({.name = "first-c-opening-press-on-a-stat",
                         .points = 5,
                         .neverDrawn = true,
                         .presses = {At(Gesture::Hover, Unit(StatLeft + 10), Unit(StatTop + 10), "mouse-there"),
                                     At(Gesture::Key, Unit(StatLeft + 10), Unit(StatTop + 10), "open-with-c", Key::C),
                                     At(Gesture::Left, Unit(StatLeft + 10), Unit(StatTop + 10), "press"), Idle()}});
    stretches.push_back({.name = "first-c-opening-press-in-the-corner",
                         .points = 5,
                         .neverDrawn = true,
                         .presses = {At(Gesture::Hover, 100.0f, 100.0f, "mouse-there"),
                                     At(Gesture::Key, 100.0f, 100.0f, "open-with-c", Key::C),
                                     At(Gesture::Left, 100.0f, 100.0f, "press-in-the-corner"), Idle()}});
    // Each stat's point with points to spend, then without.
    for (const bool withPoints : {true, false})
    {
        for (int button = 0; button < 4; ++button)
        {
            const std::string note = std::format("point-{}", button);
            stretches.push_back(
                {.name = std::format("{}-{}", withPoints ? "points" : "no-points", note),
                 .start = Start::Character,
                 .points = static_cast<std::uint16_t>(withPoints ? 5 : 0),
                 .presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"),
                             OnUnit(Gesture::Left, StatLeft + 10, StatTop + StatStep * button + 10, note), Idle()}});
        }
    }
    // A button held for three frames: the pressed look.
    stretches.push_back({.name = "held-point-1",
                         .start = Start::Character,
                         .points = 5,
                         .presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"),
                                     Held(Unit(StatLeft + 10), Unit(StatTop + StatStep + 10), "held", 3), Idle()}});
    stretches.push_back({.name = "held-the-close-button",
                         .start = Start::Character,
                         .presses = {Held(Unit(CloseLeft + 10), Unit(CloseTop + 10), "held-close", 3), Idle()}});
    // The close help, then the close button.
    stretches.push_back(
        {.name = "close-from-state",
         .start = Start::Character,
         .presses = {At(Gesture::Hover, 500.0f, 250.0f, "window"), At(Gesture::Hover, 480.0f, 400.0f, "close-help"),
                     At(Gesture::Left, 480.0f, 400.0f, "close"), Idle()}});
    // The pet button's A9 once per opening, in the step after the opening.
    stretches.push_back({.name = "pet-button-a9",
                         .horse = true,
                         .presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"),
                                     At(Gesture::Key, 200.0f, 200.0f, "open-with-c", Key::C),
                                     At(Gesture::Hover, 200.0f, 200.0f, "idle-1"),
                                     At(Gesture::Key, 200.0f, 200.0f, "close-with-c", Key::C),
                                     At(Gesture::Hover, 200.0f, 200.0f, "idle-2"),
                                     At(Gesture::Key, 200.0f, 200.0f, "open-with-c-again", Key::C), Idle()}});
    // One unit inside and outside each edge of each stat button and of the close button.
    for (int button = 0; button < 4; ++button)
    {
        const int top = StatTop + StatStep * button;
        for (const Edge& edge : EdgesOf(StatLeft, top, StatLeft + ButtonSize - 1, top + ButtonSize - 1))
        {
            stretches.push_back({.name = std::format("edge-stat-{} {}", button, edge.note),
                                 .start = Start::Character,
                                 .points = 5,
                                 .presses = {At(Gesture::Hover, 200.0f, 200.0f, "away"),
                                             OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}});
        }
    }
    for (const Edge& edge : EdgesOf(CloseLeft, CloseTop, CloseLeft + ButtonSize - 1, CloseTop + ButtonSize - 1))
    {
        stretches.push_back({.name = std::format("edge-close {}", edge.note),
                             .start = Start::Character,
                             .points = 5,
                             .presses = {At(Gesture::Hover, 200.0f, 200.0f, "away"),
                                         OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}});
    }
    return stretches;
}

// The Dark Lord's fifth button, and what the others do at its place.
std::vector<Stretch> TheDarkLordStretches()
{
    std::vector<Stretch> stretches;
    constexpr int FifthTop = StatTop + 4 * StatStep;
    stretches.push_back({.name = "fifth-point",
                         .start = Start::Character,
                         .heroClass = Client::Tests::DarkLordClass,
                         .points = 5,
                         .presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"),
                                     OnUnit(Gesture::Left, StatLeft + 10, FifthTop + 10, "point-4"), Idle()}});
    stretches.push_back({.name = "fifth-point-held",
                         .start = Start::Character,
                         .heroClass = Client::Tests::DarkLordClass,
                         .points = 5,
                         .presses = {Held(Unit(StatLeft + 10), Unit(FifthTop + 10), "held-point-4", 3), Idle()}});
    stretches.push_back({.name = "fifth-point-without-points",
                         .start = Start::Character,
                         .heroClass = Client::Tests::DarkLordClass,
                         .presses = {OnUnit(Gesture::Left, StatLeft + 10, FifthTop + 10, "point-4"), Idle()}});
    stretches.push_back({.name = "no-fifth-button-for-the-knight",
                         .start = Start::Character,
                         .points = 5,
                         .presses = {OnUnit(Gesture::Left, StatLeft + 10, FifthTop + 10, "point-4"), Idle()}});
    stretches.push_back({.name = "all-five-points",
                         .start = Start::Character,
                         .heroClass = Client::Tests::DarkLordClass,
                         .points = 5,
                         .presses = {OnUnit(Gesture::Left, StatLeft + 10, StatTop + 10, "point-0"),
                                     OnUnit(Gesture::Left, StatLeft + 10, StatTop + StatStep + 10, "point-1"),
                                     OnUnit(Gesture::Left, StatLeft + 10, StatTop + 2 * StatStep + 10, "point-2"),
                                     OnUnit(Gesture::Left, StatLeft + 10, StatTop + 3 * StatStep + 10, "point-3"),
                                     OnUnit(Gesture::Left, StatLeft + 10, FifthTop + 10, "point-4"), Idle()}});
    for (const Edge& edge : EdgesOf(StatLeft, FifthTop, StatLeft + ButtonSize - 1, FifthTop + ButtonSize - 1))
    {
        stretches.push_back({.name = std::format("edge-stat-4 {}", edge.note),
                             .start = Start::Character,
                             .heroClass = Client::Tests::DarkLordClass,
                             .points = 5,
                             .presses = {At(Gesture::Hover, 200.0f, 200.0f, "away"),
                                         OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}});
    }
    return stretches;
}

// The frame lines of the stretch `name` in the played lines (the lines after "stretch <name>" up to the next one).
std::vector<std::string> LinesOfTheStretch(const std::vector<std::string>& played, std::string_view name)
{
    std::vector<std::string> lines;
    bool inside = false;
    for (const std::string& line : played)
    {
        if (line.starts_with("stretch "))
            inside = std::string_view(line).substr(8) == name;
        else if (inside)
            lines.push_back(line);
    }
    return lines;
}

// The first frame line of `lines` that starts with `label`, which must have been played.
std::string FrameOf(const std::vector<std::string>& lines, std::string_view label)
{
    const auto found =
        std::ranges::find_if(lines, [label](const std::string& line) { return line.starts_with(label); });
    EXPECT_NE(found, lines.end()) << "no frame " << label;
    return found == lines.end() ? std::string() : *found;
}

// The texts a frame line drew ("texts=" up to the packets).
std::string TextsOfTheFrame(const std::string& line)
{
    const std::size_t from = line.find(" texts=");
    const std::size_t to = line.find(" | sent", from);
    if (from == std::string::npos || to == std::string::npos)
        return {};
    return line.substr(from + 7, to - from - 7);
}

bool SentInTheFrames(const std::vector<std::string>& lines, std::string_view packet)
{
    const std::string sent = std::format("| sent {}", packet);
    return std::ranges::any_of(lines,
                               [&sent](const std::string& line) { return line.find(sent) != std::string::npos; });
}

// R19: no path opens the window before the panels' step, so its first step reads the corner its first draw wrote. On a
// window never drawn, opened with C or with the bar's button, the press on a stat's button spends the point and a press
// in the top left corner walks.
TEST_F(CharacterScenesTest, TheFirstStepReadsTheCornerTheDrawWrote)
{
    std::vector<Stretch> stretches;
    for (const Stretch& stretch : TheCharacterStretches())
    {
        if (stretch.name.starts_with("first-c-opening"))
            stretches.push_back(stretch);
    }
    ASSERT_EQ(stretches.size(), 2u);
    stretches.push_back({.name = "first-bar-opening-press-on-a-stat",
                         .points = 5,
                         .neverDrawn = true,
                         .presses = {{Gesture::Left, Canvas::Hud, {391.0f, 464.0f}, Key{}, "open-with-the-bar"},
                                     At(Gesture::Left, Unit(StatLeft + 10), Unit(StatTop + 10), "press"),
                                     Idle()}});
    const std::array<std::string_view, 3> Sent{"| sent c105f30600", "| sent c109d3", "| sent c105f30600"};
    for (std::size_t index = 0; index < stretches.size(); ++index)
    {
        SCOPED_TRACE(stretches[index].name);
        const std::vector<std::string> played = PlayedStretch(stretches[index]);
        EXPECT_TRUE(std::ranges::any_of(played, [&](const std::string& line)
                                        { return line.find(Sent[index]) != std::string::npos; }));
        EXPECT_EQ(m_world->Hud().characterX, 0x1c2);
    }
}

TEST_F(CharacterScenesTest, TheCharacterPressesReplay)
{
    ExpectTheRecording(DataOf(FamilyWindow::Character, "presses.txt"), TheCharacterStretches(), "character window",
                       {"c105f30600", "c105f30601", "c105f30602", "c105f30603", "c106a9010008"});
}

TEST_F(CharacterScenesTest, TheDarkLordPressesReplay)
{
    ExpectTheRecording(DataOf(FamilyWindow::Character, "presses-dark-lord.txt"), TheDarkLordStretches(),
                       "character window of the Dark Lord", {"c105f30604"});
}

// ------------------------------------------------------------------------------------------------------------------
// The pet

// With the character open the pet window is at 260: its tabs at x 275 and 320, 49 wide (both ends included), the chosen
// one from y 63 and the other from 67 to 83; its close button at (280, 395) of 24 (its art at 285); the pet button at
// (535, 395) of 24.
constexpr int PetLeft = 260;
constexpr int TabLeft = PetLeft + 15;
constexpr int TabStepUnits = 45;
constexpr int TabWidth = 49;
constexpr int PetCloseLeft = PetLeft + 20;
constexpr int PetButtonLeft = 535;

std::vector<Stretch> ThePetStretches()
{
    std::vector<Stretch> stretches;
    const auto dark = [](std::string name, Start start, std::vector<ScenePress> presses, bool raven = true)
    {
        Stretch stretch{.name = std::move(name),
                        .start = start,
                        .heroClass = Client::Tests::DarkLordClass,
                        .horse = true,
                        .raven = raven};
        stretch.presses = std::move(presses);
        return stretch;
    };
    // C, the pet button (panel 0x400, which asks for the raven and the horse), the raven's tab, the chosen tab pressed
    // again, the horse's tab, the raven's commands' helps, the close button, the button again and the label's order.
    stretches.push_back(
        dark("open-and-tabs", Start::Closed,
             {At(Gesture::Hover, 200.0f, 200.0f, "world"), At(Gesture::Key, 200.0f, 200.0f, "open-with-c", Key::C),
              At(Gesture::Hover, 200.0f, 200.0f, "idle-after-c"),
              OnUnit(Gesture::Hover, PetButtonLeft + 5, 405, "pet-button-help"),
              OnUnit(Gesture::Left, PetButtonLeft + 5, 405, "pet-button"), At(Gesture::Hover, 300.0f, 250.0f, "window"),
              OnUnit(Gesture::Left, TabLeft + TabStepUnits + 10, 75, "raven-tab"),
              OnUnit(Gesture::Left, TabLeft + TabStepUnits + 10, 70, "raven-tab-again"),
              OnUnit(Gesture::Left, TabLeft + 10, 75, "horse-tab"),
              OnUnit(Gesture::Left, TabLeft + 10, 70, "horse-tab-again"),
              OnUnit(Gesture::Left, TabLeft + TabStepUnits + 10, 75, "raven-tab-2"),
              OnUnit(Gesture::Hover, PetLeft + 30, 270, "command-0-help"),
              OnUnit(Gesture::Hover, PetLeft + 30, 298, "command-1-help"),
              OnUnit(Gesture::Hover, PetLeft + 30, 326, "command-2-help"),
              OnUnit(Gesture::Hover, PetLeft + 30, 354, "command-3-help"),
              OnUnit(Gesture::Hover, PetCloseLeft + 10, 405, "close-help"),
              OnUnit(Gesture::Left, PetCloseLeft + 10, 405, "close-at-x-plus-20"), Idle()}));
    stretches.push_back(dark("close-art-and-button", Start::CharacterAndPet,
                             {OnUnit(Gesture::Left, PetCloseLeft + 24, 405, "press-x-plus-44-art-only"),
                              OnUnit(Gesture::Left, PetCloseLeft + 23, 405, "press-x-plus-43"),
                              OnUnit(Gesture::Left, PetButtonLeft + 5, 405, "pet-button-opens"),
                              OnUnit(Gesture::Left, PetButtonLeft + 5, 405, "pet-button-closes"),
                              OnUnit(Gesture::Left, PetButtonLeft + 5, 405, "pet-button-opens-again"), Idle()}));
    stretches.push_back(dark("reopening-asks-again", Start::Character,
                             {OnUnit(Gesture::Left, PetButtonLeft + 5, 405, "pet-button"),
                              OnUnit(Gesture::Left, PetButtonLeft + 5, 405, "pet-button-closes"),
                              OnUnit(Gesture::Left, PetButtonLeft + 5, 405, "pet-button-opens-again"), Idle()}));
    // The raven's label: the order's icon (with the Dark Horse out, at world width − 145) hovered at each world width,
    // and the edges of the icon's box (x to x + 12, y 5 to 25, all included) at 640.
    stretches.push_back(
        dark("label-order-hover", Start::Closed,
             {At(Gesture::Hover, 200.0f, 200.0f, "world"),
              AtTop(Gesture::Hover, Unit(Client::Tests::RavenIconX(640, false) + 3), Unit(12), "icon-640"),
              At(Gesture::Key, 200.0f, 200.0f, "open-with-c", Key::C),
              AtTop(Gesture::Hover, Unit(Client::Tests::RavenIconX(450, false) + 3), Unit(12), "icon-450"),
              AtTop(Gesture::Hover, Unit(Client::Tests::RavenIconX(640, false) + 3), Unit(12), "icon-640-now-empty"),
              Idle()}));
    for (const Edge& edge :
         EdgesOf(Client::Tests::RavenIconX(640, false), 5, Client::Tests::RavenIconX(640, false) + 12, 25))
    {
        stretches.push_back(dark(std::format("label-order-edge {}", edge.note), Start::Closed,
                                 {At(Gesture::Hover, 200.0f, 200.0f, "away"),
                                  AtTop(Gesture::Hover, Unit(edge.x), Unit(edge.y), edge.note.c_str()), Idle()}));
    }
    stretches.push_back(
        dark("label-without-raven", Start::Closed,
             {At(Gesture::Hover, 200.0f, 200.0f, "world"),
              AtTop(Gesture::Hover, Unit(Client::Tests::RavenIconX(640, false) + 3), Unit(12), "icon"), Idle()},
             false));
    // The edges of the tabs (float edges, both included), the close button and the pet button.
    for (const Edge& edge : EdgesOf(TabLeft + TabStepUnits, 67, TabLeft + TabStepUnits + TabWidth, 83))
    {
        stretches.push_back(dark(
            std::format("edge-other-tab {}", edge.note), Start::CharacterAndPet,
            {At(Gesture::Hover, 200.0f, 200.0f, "away"), OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}));
    }
    for (const Edge& edge : EdgesOf(TabLeft, 63, TabLeft + TabWidth, 83))
    {
        stretches.push_back(dark(
            std::format("edge-chosen-tab {}", edge.note), Start::CharacterAndPet,
            {At(Gesture::Hover, 200.0f, 200.0f, "away"), OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}));
    }
    for (const Edge& edge : EdgesOf(PetCloseLeft, 395, PetCloseLeft + 23, 418))
    {
        stretches.push_back(dark(
            std::format("edge-close {}", edge.note), Start::CharacterAndPet,
            {At(Gesture::Hover, 200.0f, 200.0f, "away"), OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}));
    }
    for (const Edge& edge : EdgesOf(PetButtonLeft, 395, PetButtonLeft + 23, 418))
    {
        stretches.push_back(dark(
            std::format("edge-button {}", edge.note), Start::Character,
            {At(Gesture::Hover, 200.0f, 200.0f, "away"), OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}));
    }
    for (int tab = 0; tab < 2; ++tab)
    {
        stretches.push_back(dark(std::format("window-on-the-ui-{}", tab), Start::CharacterAndPet,
                                 {OnUnit(Gesture::Hover, PetLeft + 189, 100, "inside-the-window"),
                                  OnUnit(Gesture::Hover, PetLeft + 190, 100, "past-the-window"), Idle()}));
    }
    return stretches;
}

TEST_F(CharacterScenesTest, ThePetPressesReplay)
{
    const std::vector<std::string> played =
        ExpectTheRecording(DataOf(FamilyWindow::Pet, "presses.txt"), ThePetStretches(),
                           "pet window and the raven's label", {"c106a9010008", "c106a9000001"});
    // Lesson 14: the label's order help is drawn with the mouse on the icon (at both world widths) and not off it.
    constexpr std::string_view OrderHelp = "Acao Basica|";
    const std::vector<std::string> hover = LinesOfTheStretch(played, "label-order-hover");
    EXPECT_TRUE(TextsOfTheFrame(FrameOf(hover, "icon-640 hover")).ends_with(OrderHelp));
    EXPECT_TRUE(TextsOfTheFrame(FrameOf(hover, "icon-450 hover")).ends_with(OrderHelp));
    EXPECT_FALSE(TextsOfTheFrame(FrameOf(hover, "icon-640-now-empty hover")).ends_with(OrderHelp));
    EXPECT_FALSE(TextsOfTheFrame(FrameOf(hover, "world hover")).ends_with(OrderHelp));
    for (const Edge& edge :
         EdgesOf(Client::Tests::RavenIconX(640, false), 5, Client::Tests::RavenIconX(640, false) + 12, 25))
    {
        const std::vector<std::string> lines = LinesOfTheStretch(played, std::format("label-order-edge {}", edge.note));
        const bool inside = edge.note.ends_with("-in");
        EXPECT_EQ(TextsOfTheFrame(FrameOf(lines, std::format("{} hover", edge.note))).ends_with(OrderHelp), inside)
            << edge.note;
    }
    EXPECT_FALSE(
        TextsOfTheFrame(FrameOf(LinesOfTheStretch(played, "label-without-raven"), "icon hover")).ends_with(OrderHelp));
}

// ------------------------------------------------------------------------------------------------------------------
// The quests

// Alone the window is at 450 and beside the character at 260. Its tabs are at x + 20, 49 wide every 51, the chosen one
// from y 235 and the others from 237 to 250; its close button at (x + 25, 395) of 24; the quest button of the
// character window at (505, 395) of 24; the finish button at (x + 35, 355), 120 by 24.
constexpr int QuestAlone = 450;
constexpr int QuestBeside = 260;
constexpr int QuestButtonLeft = 505;

std::vector<Stretch> TheQuestStretches()
{
    std::vector<Stretch> stretches;
    // T alone: the list at 450, its tabs and its close button; C1 03 31 on close.
    stretches.push_back(
        {.name = "list-alone",
         .presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"),
                     At(Gesture::Key, 200.0f, 200.0f, "open-with-t", Key::T),
                     At(Gesture::Hover, 200.0f, 200.0f, "idle-after-t"), At(Gesture::Hover, 500.0f, 250.0f, "window"),
                     OnUnit(Gesture::Left, QuestAlone + 20 + 10, 240, "tab-0"),
                     OnUnit(Gesture::Left, QuestAlone + 20 + 51 + 10, 244, "tab-1"),
                     OnUnit(Gesture::Left, QuestAlone + 20 + 102 + 10, 244, "tab-2"),
                     OnUnit(Gesture::Hover, QuestAlone + 30, 405, "close-help"),
                     OnUnit(Gesture::Left, QuestAlone + 30, 405, "close"),
                     At(Gesture::Key, 200.0f, 200.0f, "open-again", Key::T),
                     At(Gesture::Key, 200.0f, 200.0f, "close-with-t", Key::T), Idle()}});
    // C, the quest button (the list at 260), tab 0, tabs 1 and 2 (the click goes on to the world), the close button,
    // the button again.
    stretches.push_back({.name = "list-beside",
                         .presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"),
                                     At(Gesture::Key, 200.0f, 200.0f, "open-with-c", Key::C),
                                     OnUnit(Gesture::Hover, QuestButtonLeft + 5, 405, "quest-button-help"),
                                     OnUnit(Gesture::Left, QuestButtonLeft + 5, 405, "quest-button"),
                                     OnUnit(Gesture::Hover, 300, 250, "window"),
                                     OnUnit(Gesture::Left, QuestBeside + 20 + 10, 240, "tab-0"),
                                     OnUnit(Gesture::Left, QuestBeside + 20 + 51 + 10, 244, "tab-1"),
                                     OnUnit(Gesture::Left, QuestBeside + 20 + 102 + 10, 244, "tab-2"),
                                     OnUnit(Gesture::Hover, QuestBeside + 30, 405, "close-help"),
                                     OnUnit(Gesture::Left, QuestBeside + 30, 405, "close"),
                                     OnUnit(Gesture::Left, QuestButtonLeft + 5, 405, "quest-button-again"),
                                     OnUnit(Gesture::Left, QuestButtonLeft + 5, 405, "quest-button-closes"), Idle()}});
    // T with the character open (C and T both open), and the quest button with the list opened by T.
    stretches.push_back({.name = "t-beside-the-character",
                         .start = Start::Character,
                         .presses = {At(Gesture::Key, 200.0f, 200.0f, "open-with-t", Key::T),
                                     OnUnit(Gesture::Hover, QuestButtonLeft + 5, 405, "quest-button-help-open"),
                                     OnUnit(Gesture::Left, QuestButtonLeft + 5, 405, "quest-button-closes"),
                                     At(Gesture::Key, 200.0f, 200.0f, "close-with-c", Key::C), Idle()}});
    // The edges: the three tabs (the first is the chosen one), the close button and the quest button.
    for (int tab = 0; tab < 3; ++tab)
    {
        const int left = QuestBeside + 20 + 51 * tab;
        for (const Edge& edge : EdgesOf(left, tab == 0 ? 235 : 237, left + 48, 250))
        {
            stretches.push_back({.name = std::format("edge-tab-{} {}", tab, edge.note),
                                 .start = Start::QuestListBesideTheCharacter,
                                 .presses = {At(Gesture::Hover, 200.0f, 200.0f, "away"),
                                             OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}});
        }
    }
    for (const Edge& edge : EdgesOf(QuestBeside + 25, 395, QuestBeside + 25 + 23, 418))
    {
        stretches.push_back({.name = std::format("edge-close {}", edge.note),
                             .start = Start::QuestListBesideTheCharacter,
                             .presses = {At(Gesture::Hover, 200.0f, 200.0f, "away"),
                                         OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}});
    }
    for (const Edge& edge : EdgesOf(QuestAlone + 25, 395, QuestAlone + 25 + 23, 418))
    {
        stretches.push_back({.name = std::format("edge-close-alone {}", edge.note),
                             .start = Start::QuestList,
                             .presses = {At(Gesture::Hover, 200.0f, 200.0f, "away"),
                                         OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}});
    }
    for (const Edge& edge : EdgesOf(QuestButtonLeft, 395, QuestButtonLeft + 23, 418))
    {
        stretches.push_back({.name = std::format("edge-quest-button {}", edge.note),
                             .start = Start::Character,
                             .presses = {At(Gesture::Hover, 200.0f, 200.0f, "away"),
                                         OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()}});
    }
    return stretches;
}

TEST_F(CharacterScenesTest, TheQuestPressesReplay)
{
    ExpectTheRecording(DataOf(FamilyWindow::Quest, "presses.txt"), TheQuestStretches(), "quest window", {"c10331"});
}

// The NPC's dialog opened from state (quest 0 not started: its answers start at 250; quest 11 in progress with its
// items), answered with each button.
std::vector<Stretch> TheAnswerStretches()
{
    std::vector<Stretch> stretches;
    constexpr int AnswersTop = 250;
    constexpr int AnswerStep = 18;
    constexpr int AnswersColumn = 500;
    const auto answer = [&stretches](std::string name, Start start, std::uint32_t zen, std::vector<ScenePress> presses)
    {
        Stretch stretch{.name = std::move(name), .start = start, .zen = zen};
        stretch.presses = std::move(presses);
        stretches.push_back(std::move(stretch));
    };
    // Answer 1 checks the conditions with the zen: too little shows the failed dialog, enough sends the A2 (with its
    // rand()). Answer 3 sends it; 2 closes with the C1 03 31.
    answer("answer-1-with-too-little-zen", Start::QuestDialog, 100,
           {OnUnit(Gesture::Left, AnswersColumn, AnswersTop + 5, "answer-1"), Idle()});
    answer("answer-1-with-enough-zen", Start::QuestDialog, 5000,
           {OnUnit(Gesture::Left, AnswersColumn, AnswersTop + 5, "answer-1"), Idle()});
    answer("answer-2-closes", Start::QuestDialog, 5000,
           {OnUnit(Gesture::Left, AnswersColumn, AnswersTop + AnswerStep + 5, "answer-2"), Idle()});
    answer("answer-3-accepts", Start::QuestDialog, 5000,
           {OnUnit(Gesture::Left, AnswersColumn, AnswersTop + 2 * AnswerStep + 5, "answer-3"), Idle()});
    answer("answer-past-the-last", Start::QuestDialog, 5000,
           {OnUnit(Gesture::Left, AnswersColumn, AnswersTop + 3 * AnswerStep + 5, "past-the-answers"), Idle()});
    // The hover in red moves with the mouse; the answers are hovered one by one.
    answer("answers-hovered", Start::QuestDialog, 5000,
           {OnUnit(Gesture::Hover, AnswersColumn, AnswersTop + 5, "over-1"),
            OnUnit(Gesture::Hover, AnswersColumn, AnswersTop + AnswerStep + 5, "over-2"),
            OnUnit(Gesture::Hover, AnswersColumn, AnswersTop + 2 * AnswerStep + 5, "over-3"), Idle()});
    // The rows 1 to 17 pixels above the first answer are the first (Q-C870), 18 above is not.
    for (const int above : {1, 10, 17, 18})
    {
        answer(std::format("answer-{}-above-the-first", above), Start::QuestDialog, 5000,
               {OnUnit(Gesture::Left, AnswersColumn, AnswersTop - above, std::format("{}-above", above)), Idle()});
    }
    // The column of the answers is 0x6a either side of 0x236 (Q-C871), whatever the window's place: the lower edge
    // is at 460 (the upper is past the canvas), alone and beside the character.
    for (const bool beside : {false, true})
    {
        const Start start = beside ? Start::QuestDialogBeside : Start::QuestDialog;
        const std::string place = beside ? "beside" : "alone";
        for (const int x : {459, 460, 461})
        {
            answer(std::format("answers-column-{}-x-{}", place, x), start, 5000,
                   {OnUnit(Gesture::Left, x, AnswersTop + 5, std::format("answer-at-{}", x)), Idle()});
        }
        answer(std::format("answers-hovered-{}", place), start, 5000,
               {OnUnit(Gesture::Hover, 470, AnswersTop + 5, "over-1-at-470"),
                OnUnit(Gesture::Hover, 640 - 1, AnswersTop + AnswerStep + 5, "over-2-at-the-right-edge"), Idle()});
        answer(std::format("answer-1-{}", place), start, 5000,
               {OnUnit(Gesture::Left, AnswersColumn, AnswersTop + 5, "answer-1"), Idle()});
        answer(std::format("close-{}", place), start, 5000,
               {OnUnit(Gesture::Hover, (beside ? QuestBeside : QuestAlone) + 30, 405, "close-help"),
                OnUnit(Gesture::Left, (beside ? QuestBeside : QuestAlone) + 30, 405, "close"), Idle()});
    }
    // The finish button with every item sends the A2; with one missing, nothing.
    constexpr int FinishTop = 355;
    for (const bool beside : {false, true})
    {
        const Start start = beside ? Start::QuestInProgressBeside : Start::QuestInProgress;
        const int left = (beside ? QuestBeside : QuestAlone) + 35;
        const std::string place = beside ? "beside" : "alone";
        answer(std::format("finish-with-every-item-{}", place), start, 5000,
               {OnUnit(Gesture::Hover, left + 10, FinishTop + 5, "over-the-finish-button"),
                OnUnit(Gesture::Left, left + 10, FinishTop + 5, "finish"), Idle()});
        answer(std::format("finish-held-{}", place), start, 5000,
               {Held(Unit(left + 10), Unit(FinishTop + 5), "finish-held", 3), Idle()});
    }
    answer("finish-with-one-missing", Start::QuestInProgressMissingOne, 5000,
           {OnUnit(Gesture::Left, QuestAlone + 35 + 10, FinishTop + 5, "finish"), Idle()});
    // The edges of the finish button.
    for (const Edge& edge : EdgesOf(QuestAlone + 35, FinishTop, QuestAlone + 35 + 119, FinishTop + 23))
    {
        answer(std::format("edge-finish {}", edge.note), Start::QuestInProgress, 5000,
               {At(Gesture::Hover, 200.0f, 200.0f, "away"), OnUnit(Gesture::Left, edge.x, edge.y, edge.note), Idle()});
    }
    // The in-progress dialog's answers start under its lines: 129 with one line and one answer.
    answer("in-progress-answer-1", Start::QuestInProgress, 5000,
           {OnUnit(Gesture::Left, AnswersColumn, 129 + 5, "answer-1"), Idle()});
    return stretches;
}

// Q-C870 and Q-C871: the answers are clicked in their screen column (460 to 672), whatever the window's place, so
// beside the character they are drawn at 260 and clicked over the character window; and a press 1 to 17 units above
// the first answer is the first answer's.
TEST_F(CharacterScenesTest, TheAnswersKeepTheirQuirks)
{
    const std::vector<Stretch> all = TheAnswerStretches();
    const auto sends = [this, &all](std::string_view name)
    {
        const auto found = std::ranges::find(all, name, &Stretch::name);
        EXPECT_NE(found, all.end()) << name;
        return found != all.end() && SentInTheFrames(PlayedStretch(*found), "c105a20001");
    };

    EXPECT_FALSE(sends("answers-column-beside-x-459"));
    EXPECT_TRUE(sends("answers-column-beside-x-460"));
    EXPECT_TRUE(sends("answer-1-beside"));
    EXPECT_TRUE(sends("answer-17-above-the-first"));
    EXPECT_FALSE(sends("answer-18-above-the-first"));
}

// A window's panel that notes what the batch holds as its turn begins, and then draws as it does.
class HandOffSpy final : public Client::Ui::IPanel
{
public:
    explicit HandOffSpy(Client::Ui::IPanel& inner) : m_inner(inner) {}

    [[nodiscard]] Client::Core::Expected<void, std::string>
    Draw(Client::Ui::PanelId window, Client::Ui::GameHudContext& context, Client::Ui::PanelRegistry& panels) override
    {
        entering = Client::Tests::HandOffOf(context.sprites);
        return m_inner.Draw(window, context, panels);
    }

    Client::Tests::BatchHandOff entering;

private:
    Client::Ui::IPanel& m_inner;
};

// Lessons 3 and 17: in a real frame, each window enters with the batch's state that EnterAsInTheFrame gives the
// recording's scenes, and the batch's state when it starts ("in") and when the next ported piece starts ("out") are the
// ones of handoff.txt. The pieces of the frame in draw order: the character, the inventory, the quest, the pet and
// panel 0x2000; the next piece of each window is the one after it.
TEST_F(CharacterScenesTest, TheRecordedStatesStartFromARealFrame)
{
    Stretch open{.name = "frame", .horse = true, .raven = true};
    StartAfresh(open);
    Client::Ui::PanelTable& table = m_world->PanelTable();
    constexpr std::array<Client::Ui::PanelId, 5> pieces{Client::Ui::CharacterPanel, Client::Ui::InventoryPanel,
                                                        Client::Ui::QuestPanel, Client::Ui::PetPanel,
                                                        Client::Ui::Panel2000};
    // The windows of the family, as FamilyWindow numbers them, and their place among the pieces.
    constexpr std::array<std::size_t, 3> placeOf{0, 3, 2};
    std::array<Client::Ui::IPanel*, pieces.size()> originals{};
    std::vector<std::unique_ptr<HandOffSpy>> spies;
    for (std::size_t index = 0; index < pieces.size(); ++index)
    {
        originals[index] = table.WindowOf(pieces[index]);
        ASSERT_NE(originals[index], nullptr);
        spies.push_back(std::make_unique<HandOffSpy>(*originals[index]));
        table.RegisterTheWindows(pieces[index], *spies.back());
    }
    // Each opening starts with every panel closed, and its name says all that the frame then has open. The last one
    // takes the raven away: its "out pet" has no label's opaque state before it.
    struct Opening
    {
        Start start;
        std::string_view name;
        bool raven;
        // The panels the frame has open: the character window, the quest's and the pet's.
        std::array<int, 3> open;
    };
    const std::array<Opening, 6> openings{
        Opening{Start::Closed, "closed", true, {0, 0, 0}},
        Opening{Start::Character, "character", true, {1, 0, 0}},
        Opening{Start::QuestList, "quest-alone", true, {0, Client::Quests::QuestListWindow, 0}},
        Opening{
            Start::QuestListBesideTheCharacter, "quest-and-character", true, {1, Client::Quests::QuestListWindow, 0}},
        Opening{Start::CharacterAndPet, "character-and-pet", true, {1, 0, 2}},
        Opening{Start::CharacterAndPet, "character-and-pet-without-raven", false, {1, 0, 2}}};
    std::array<std::vector<RecordedCase>, 3> seams;
    for (const Opening& opening : openings)
    {
        CloseThePanels();
        if (!opening.raven)
            m_world->Hero().darkSpirit.reset();
        OpenAsTheStretchStarts(opening.start);
        m_world->Hud().characterX = 0x1c2;
        Run("real-frame");
        EXPECT_EQ(PanelsOpen(), opening.open) << opening.name;
        EXPECT_EQ(m_world->Hero().darkSpirit.has_value(), opening.raven) << opening.name;
        for (std::size_t window = 0; window < placeOf.size(); ++window)
        {
            SCOPED_TRACE(std::format("opening {} window {}", opening.name, window));
            const auto family = static_cast<Client::Tests::FamilyWindow>(window);
            // What the scene of the recording enters the window with.
            Client::Render::SpriteBatch scene;
            scene.Begin(Screen());
            Client::Tests::EnterAsInTheFrame(scene, m_world->Panels(), family);
            const Client::Tests::BatchHandOff& in = spies[placeOf[window]]->entering;
            EXPECT_EQ(in, Client::Tests::HandOffOf(scene));
            const Client::Tests::BatchHandOff& out = spies[placeOf[window] + 1]->entering;
            for (const auto& [kind, handOff] : {std::pair{"in", in}, std::pair{"out", out}})
            {
                seams[window].push_back(
                    RecordedCase{.name = std::format("{} {} {}", kind, Client::Tests::WindowName(family), opening.name),
                                 .screen = Screen(),
                                 .handOff = handOff});
            }
        }
    }
    for (std::size_t index = 0; index < pieces.size(); ++index)
        table.RegisterTheWindows(pieces[index], *originals[index]);
    for (std::size_t window = 0; window < seams.size(); ++window)
    {
        const auto family = static_cast<Client::Tests::FamilyWindow>(window);
        SCOPED_TRACE(Client::Tests::WindowName(family));
        if (Client::Tests::RecordingGuiData())
        {
            WriteHandOffFile(family, HandOffFileOf(family, false), seams[window]);
            Client::Tests::FailBecauseRecorded(DataOf(family, "handoff.txt"));
            continue;
        }
        const std::vector<RecordedCase> recorded = HandOffFileOf(family, true);
        ASSERT_EQ(recorded.size(), seams[window].size());
        for (std::size_t line = 0; line < recorded.size(); ++line)
        {
            EXPECT_EQ(recorded[line].name, seams[window][line].name);
            EXPECT_EQ(recorded[line].handOff, seams[window][line].handOff) << recorded[line].name;
        }
    }
}

TEST_F(CharacterScenesTest, TheAnswerPressesReplay)
{
    const std::vector<std::string> played =
        ExpectTheRecording(DataOf(FamilyWindow::Quest, "presses-answers.txt"), TheAnswerStretches(),
                           "quest dialog's answers and finish button", {"c105a20001", "c105a20b01", "c10331"});
    // Answer 1 checks the zen (Quests.cpp CheckTheQuestConditions): with too little it shows the failed dialog and
    // sends nothing; with enough it sends the A2.
    const std::vector<std::string> little = LinesOfTheStretch(played, "answer-1-with-too-little-zen");
    const std::vector<std::string> enough = LinesOfTheStretch(played, "answer-1-with-enough-zen");
    EXPECT_FALSE(SentInTheFrames(little, "c105a20001"));
    EXPECT_TRUE(SentInTheFrames(enough, "c105a20001"));
    EXPECT_NE(TextsOfTheFrame(FrameOf(little, "idle hover")), TextsOfTheFrame(FrameOf(enough, "idle hover")));
}

// The same scene with the skin `movida`, whose first stat button is ten units lower (art and zone).
class MovedCharacterScenesTest : public CharacterScenesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

// The document's zones are what the step reads: the button's rows are 125 to 148 in place of 115 to 138.
TEST_F(MovedCharacterScenesTest, AMovedButtonMovesItsClick)
{
    const auto press = [this](int row)
    {
        Stretch stretch{.name = "moved", .start = Start::Character, .points = 5};
        stretch.presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"),
                           OnUnit(Gesture::Left, StatLeft + 10, row, "press"), Idle()};
        return PlayedStretch(stretch);
    };

    EXPECT_FALSE(SentInTheFrames(press(StatTop + 5), "c105f30600"));
    EXPECT_TRUE(SentInTheFrames(press(StatTop + 30), "c105f30600"));
    EXPECT_TRUE(DocumentOpen("personaje"));
}

// The same scene with the example skin, which has the "+" of each stat and the close button in places of its own.
class ExampleCharacterScenesTest : public CharacterScenesTest
{
protected:
    std::string SkinName() const override
    {
        return "ejemplo";
    }

    // The middle of `box`, which a document of the example has from the corner of `window`.
    [[nodiscard]] static ScenePress OnTheMiddleOf(const Client::Kernel::LayoutBox& window,
                                                  const Client::Kernel::LayoutBox& box, const std::string& note,
                                                  Gesture gesture = Gesture::Left)
    {
        return OnUnit(gesture, window.left + box.left + box.width / 2, window.top + box.top + box.height / 2, note);
    }

    // The layout that the window's document gives when it is drawn.
    [[nodiscard]] Client::Kernel::CharacterLayout TheLayout()
    {
        StartAfresh(Stretch{.name = "layout", .start = Start::Character});
        Run("drawn");
        return m_world->Hud().characterLayout;
    }

    // The Dark Lord with five points and the window open, and `press`.
    [[nodiscard]] std::vector<std::string> Pressed(const ScenePress& press, std::uint16_t points = 5)
    {
        Stretch stretch{
            .name = press.note, .start = Start::Character, .heroClass = Client::Tests::DarkLordClass, .points = points};
        stretch.presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"), press, Idle()};
        return PlayedStretch(stretch);
    }
};

TEST_F(ExampleCharacterScenesTest, EachPlusGivesItsPoint)
{
    const Client::Kernel::CharacterLayout layout = TheLayout();
    ASSERT_TRUE(DocumentOpen("ejemplo/personaje"));
    for (std::size_t stat = 0; stat < layout.points.size(); ++stat)
    {
        const std::string packet = std::format("c105f306{:02x}", stat);
        const std::string note = std::format("point-{}", stat);
        SCOPED_TRACE(note);
        const ScenePress press = OnTheMiddleOf(layout.window, layout.points[stat], note);

        EXPECT_TRUE(SentInTheFrames(Pressed(press), packet));
        EXPECT_FALSE(SentInTheFrames(Pressed(press, 0), packet)) << "without points";
        // Where the original has it there is nothing now.
        const int top = StatTop + StatStep * static_cast<int>(stat);
        EXPECT_FALSE(SentInTheFrames(Pressed(OnUnit(Gesture::Left, StatLeft + 10, top + 10, note)), packet));
    }
}

TEST_F(ExampleCharacterScenesTest, TheCloseButtonClosesTheWindow)
{
    const Client::Kernel::CharacterLayout layout = TheLayout();

    static_cast<void>(Pressed(OnUnit(Gesture::Left, CloseLeft + 10, CloseTop + 10, "the original's place")));
    EXPECT_EQ(PanelsOpen()[0], 1);
    static_cast<void>(Pressed(OnTheMiddleOf(layout.window, layout.close, "close")));
    EXPECT_EQ(PanelsOpen()[0], 0);
}

// Their windows draw them in this one's foot, where their own documents have them.
TEST_F(ExampleCharacterScenesTest, TheQuestsAndThePetsButtonsOpenTheirWindows)
{
    static_cast<void>(TheLayout());
    const Client::Kernel::LayoutBox quest = m_world->States().quest.layout.button;
    const Client::Kernel::LayoutBox pet = m_world->States().petWindow.layout.button;
    const auto press = [this](const Client::Kernel::LayoutBox& button, const std::string& note)
    {
        static_cast<void>(Pressed(OnTheMiddleOf({}, button, note)));
        return PanelsOpen();
    };

    EXPECT_NE(quest, Client::Kernel::QuestLayout{}.button);
    EXPECT_NE(pet, Client::Kernel::PetLayout{}.button);
    EXPECT_EQ(press(quest, "quest")[1], Client::Quests::QuestListWindow);
    EXPECT_EQ(press(pet, "pet")[2], 2);
}

// The quest and the pet windows of the example, whose documents have their tabs, their close buttons, the finish button
// and the raven's orders in places of their own.
class ExampleQuestPetScenesTest : public ExampleCharacterScenesTest
{
protected:
    // A Dark Lord with his horse and his raven for the pet window, and the quests' knight.
    [[nodiscard]] static Stretch StretchFrom(Start start)
    {
        const bool pets = start == Start::CharacterAndPet || start == Start::CharacterAndPetOnTheRaven;
        return {.name = "example",
                .start = start,
                .heroClass = pets ? Client::Tests::DarkLordClass : Client::Tests::KnightClass,
                .horse = pets,
                .raven = pets};
    }

    // The layouts that the documents give once they are drawn.
    void DrawOnce(Start start)
    {
        StartAfresh(StretchFrom(start));
        Run("drawn");
    }

    [[nodiscard]] std::vector<std::string> PressedFrom(Start start, const ScenePress& press)
    {
        Stretch stretch = StretchFrom(start);
        stretch.presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"), press, Idle()};
        return PlayedStretch(stretch);
    }

    // The quest window's place in `start`, and its document's layout.
    [[nodiscard]] std::pair<Client::Kernel::LayoutBox, Client::Kernel::QuestLayout> TheQuestLayout(Start start)
    {
        DrawOnce(start);
        const Client::Kernel::QuestLayout layout = m_world->States().quest.layout;
        const bool beside = start == Start::QuestListBesideTheCharacter || start == Start::QuestDialogBeside ||
                            start == Start::QuestInProgressBeside;
        return {beside ? layout.beside : layout.alone, layout};
    }
};

// In the dialog the game spends for the answers any click over the last of them, alone in the window's whole height
// (Q-C870), so its document has the cross in the foot there.
TEST_F(ExampleQuestPetScenesTest, TheQuestsCloseButtonClosesTheWindow)
{
    constexpr std::string_view Closed = "c10331";
    for (const Start start :
         {Start::QuestList, Start::QuestListBesideTheCharacter, Start::QuestDialog, Start::QuestDialogBeside})
    {
        SCOPED_TRACE(static_cast<int>(start));
        const auto [window, layout] = TheQuestLayout(start);
        ASSERT_TRUE(DocumentOpen("ejemplo/misiones"));

        const ScenePress before = OnTheMiddleOf(window, Client::Kernel::QuestLayout{}.close, "the original's place");
        EXPECT_FALSE(SentInTheFrames(PressedFrom(start, before), Closed));
        EXPECT_NE(PanelsOpen()[1], 0);
        EXPECT_TRUE(SentInTheFrames(PressedFrom(start, OnTheMiddleOf(window, layout.close, "close")), Closed));
        EXPECT_EQ(PanelsOpen()[1], 0);
    }
}

TEST_F(ExampleQuestPetScenesTest, TheFinishButtonAndTheAnswersSendTheirs)
{
    constexpr std::string_view Finished = "c105a20b01";
    const auto pressed = [this](Start start, bool original)
    {
        const auto [window, layout] = TheQuestLayout(start);
        const Client::Kernel::LayoutBox finish = original ? Client::Kernel::QuestLayout{}.finish : layout.finish;
        return PressedFrom(start, OnTheMiddleOf(window, finish, "finish"));
    };
    for (const Start start : {Start::QuestInProgress, Start::QuestInProgressBeside})
    {
        SCOPED_TRACE(static_cast<int>(start));
        EXPECT_TRUE(SentInTheFrames(pressed(start, false), Finished));
        EXPECT_FALSE(SentInTheFrames(pressed(start, true), Finished));
    }
    EXPECT_FALSE(SentInTheFrames(pressed(Start::QuestInProgressMissingOne, false), Finished));

    // An answer has no zone: the game takes its click in the row where the view has it, and the document draws it
    // there.
    constexpr int FirstAnswerTop = 250;
    const ScenePress answer = OnUnit(Gesture::Left, QuestAlone + 95, FirstAnswerTop + 9, "answer-1");
    EXPECT_TRUE(SentInTheFrames(PressedFrom(Start::QuestDialog, answer), "c105a20001"));
}

TEST_F(ExampleQuestPetScenesTest, ThePetsTabsAndItsCloseButtonDoTheirs)
{
    DrawOnce(Start::CharacterAndPet);
    ASSERT_TRUE(DocumentOpen("ejemplo/mascota"));
    const Client::Kernel::PetLayout layout = m_world->States().petWindow.layout;
    const Client::Kernel::PetLayout original;
    const auto tabAfter = [this, &layout](Start start, const Client::Kernel::LayoutBox& tab)
    {
        static_cast<void>(PressedFrom(start, OnTheMiddleOf(layout.window, tab, "tab")));
        return static_cast<int>(m_world->States().petWindow.tab);
    };
    EXPECT_EQ(tabAfter(Start::CharacterAndPet, original.tabs[1]), 0);
    EXPECT_EQ(tabAfter(Start::CharacterAndPet, layout.tabs[1]), 1);
    EXPECT_EQ(tabAfter(Start::CharacterAndPetOnTheRaven, original.tabs[0]), 1);
    EXPECT_EQ(tabAfter(Start::CharacterAndPetOnTheRaven, layout.tabs[0]), 0);

    const auto openAfter = [this, &layout](const Client::Kernel::LayoutBox& close)
    {
        static_cast<void>(PressedFrom(Start::CharacterAndPet, OnTheMiddleOf(layout.window, close, "close")));
        constexpr int Open = 2;
        return PanelsOpen()[2] == Open;
    };
    EXPECT_TRUE(openAfter(original.close));
    EXPECT_FALSE(openAfter(layout.close));
}

TEST_F(ExampleQuestPetScenesTest, TheMouseOverAnOrderSaysWhatItDoes)
{
    DrawOnce(Start::CharacterAndPetOnTheRaven);
    const Client::Kernel::PetLayout layout = m_world->States().petWindow.layout;
    std::int32_t help = -1;
    auto& show = m_world->States().petWindow.ports.show;
    show = [&help, inner = show](Client::Pets::PetLayer layer, const Client::Pets::PetView& view)
    {
        if (layer == Client::Pets::PetLayer::Window)
            help = view.commandHelp;
        return inner(layer, view);
    };
    for (std::size_t order = 0; order < layout.commands.size(); ++order)
    {
        Stretch stretch = StretchFrom(Start::CharacterAndPetOnTheRaven);
        stretch.presses = {OnTheMiddleOf(layout.window, layout.commands[order], "order", Gesture::Hover)};
        static_cast<void>(PlayedStretch(stretch));
        EXPECT_EQ(help, static_cast<std::int32_t>(order));
    }
}

// The character's document is drawn at the window's turn: after the party's and before the inventory's.
TEST_F(CharacterScenesTest, TheCharacterIsDrawnAtItsTurn)
{
    StartAfresh(Stretch{.name = "turn", .start = Start::Character});
    m_world->Panels().party = 1;
    m_world->Panels().inventory = 1;
    Run("open");
    struct Shown
    {
        std::string_view window;
        std::size_t point;
    };
    std::vector<Shown> shown;
    Client::Session::RuntimeStates& states = m_world->States();
    states.partyWindow.ports.show = [this, &shown, show = states.partyWindow.ports.show](
                                        Client::Party::PartyLayer layer, const Client::Party::PartyView& view)
    {
        if (layer == Client::Party::PartyLayer::Window)
            shown.push_back({"party", m_guiPoints.size()});
        show(layer, view);
    };
    states.characterPorts.show =
        [this, &shown, show = states.characterPorts.show](const Client::Hud::CharacterView& view)
    {
        shown.push_back({"character", m_guiPoints.size()});
        return show(view);
    };
    states.inventoryPorts.show = [this, &shown, show = states.inventoryPorts.show](
                                     Client::Hud::InventoryLayer layer, const Client::Hud::InventoryView& view)
    {
        if (layer == Client::Hud::InventoryLayer::Window)
            shown.push_back({"inventory", m_guiPoints.size()});
        show(layer, view);
    };

    Run("turn");

    ASSERT_EQ(shown.size(), 3u);
    EXPECT_EQ(shown[0].window, "party");
    EXPECT_EQ(shown[1].window, "character");
    EXPECT_EQ(shown[2].window, "inventory");
    // The character's own point of the GUI is the one right after its port ran, and it drew.
    ASSERT_LT(shown[1].point, m_guiPoints.size());
    EXPECT_TRUE(m_guiPoints[shown[1].point].drew);
    EXPECT_EQ(shown[1].point + 1, shown[2].point);
}

// The skin `movida` moves the close button's click ten units right: 290 to 313 in place of 280 to 303.
TEST_F(MovedCharacterScenesTest, AMovedCloseMovesItsClick)
{
    const auto press = [this](int column)
    {
        Stretch stretch{.name = "moved-close", .start = Start::CharacterAndPet, .horse = true};
        stretch.presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"), OnUnit(Gesture::Left, column, 405, "press"),
                           Idle()};
        static_cast<void>(PlayedStretch(stretch));
        return m_world->Panels().delegated.pet;
    };

    EXPECT_EQ(press(282), 2);
    EXPECT_NE(press(310), 2);
    EXPECT_TRUE(DocumentOpen("mascota"));
}

// A window's panel that notes how many points of the GUI the frame has as its turn begins, and then draws as it does.
class TurnSpy final : public Client::Ui::IPanel
{
public:
    TurnSpy(Client::Ui::IPanel& inner, std::function<void()> note) : m_inner(inner), m_note(std::move(note)) {}

    [[nodiscard]] Client::Core::Expected<void, std::string>
    Draw(Client::Ui::PanelId window, Client::Ui::GameHudContext& context, Client::Ui::PanelRegistry& panels) override
    {
        m_note();
        return m_inner.Draw(window, context, panels);
    }

private:
    Client::Ui::IPanel& m_inner;
    std::function<void()> m_note;
};

// The pet's documents are drawn at the pet's turn: after the quest's and before the panel 0x2000's, the window's and
// then the label's, each at a point of the GUI that drew.
TEST_F(CharacterScenesTest, ThePetIsDrawnAtItsTurn)
{
    StartAfresh(Stretch{.name = "turn", .start = Start::CharacterAndPet, .horse = true, .raven = true});
    Run("open");
    Client::Ui::PanelTable& table = m_world->PanelTable();
    std::vector<std::pair<std::string_view, std::size_t>> shown;
    Client::Ui::IPanel* quest = table.WindowOf(Client::Ui::QuestPanel);
    Client::Ui::IPanel* last = table.WindowOf(Client::Ui::Panel2000);
    ASSERT_NE(quest, nullptr);
    ASSERT_NE(last, nullptr);
    TurnSpy questSpy(*quest, [this, &shown] { shown.emplace_back("quest", m_guiPoints.size()); });
    TurnSpy lastSpy(*last, [this, &shown] { shown.emplace_back("2000", m_guiPoints.size()); });
    table.RegisterTheWindows(Client::Ui::QuestPanel, questSpy);
    table.RegisterTheWindows(Client::Ui::Panel2000, lastSpy);
    Client::Session::RuntimeStates& states = m_world->States();
    states.petWindow.ports.show = [this, &shown, show = states.petWindow.ports.show](Client::Pets::PetLayer layer,
                                                                                     const Client::Pets::PetView& view)
    {
        shown.emplace_back(layer == Client::Pets::PetLayer::Window ? "window" : "label", m_guiPoints.size());
        return show(layer, view);
    };

    Run("turn");
    table.RegisterTheWindows(Client::Ui::QuestPanel, *quest);
    table.RegisterTheWindows(Client::Ui::Panel2000, *last);

    ASSERT_EQ(shown.size(), 4u);
    EXPECT_EQ(shown[0].first, "quest");
    EXPECT_EQ(shown[1].first, "window");
    EXPECT_EQ(shown[2].first, "label");
    EXPECT_EQ(shown[3].first, "2000");
    // Each layer's own point of the GUI is the one right after its port ran, and it drew.
    for (std::size_t layer = 1; layer <= 2; ++layer)
    {
        ASSERT_LT(shown[layer].second, m_guiPoints.size());
        EXPECT_TRUE(m_guiPoints[shown[layer].second].drew);
        EXPECT_EQ(shown[layer].second + 1, shown[layer + 1].second);
    }
}

// The skin `movida` moves the asked items' column and the finish button ten units down: the finish button is clicked
// from 365 to 388 in place of 355 to 378, and the 3D items read the moved column.
TEST_F(MovedCharacterScenesTest, AMovedColumnMovesTheItemsAndTheFinish)
{
    const auto press = [this](int row)
    {
        Stretch stretch{.name = "moved-finish", .start = Start::QuestInProgress};
        stretch.presses = {At(Gesture::Hover, 200.0f, 200.0f, "world"), OnUnit(Gesture::Left, 450 + 45, row, "press"),
                           Idle()};
        return PlayedStretch(stretch);
    };

    EXPECT_FALSE(SentInTheFrames(press(360), "c105a20b01"));
    EXPECT_TRUE(SentInTheFrames(press(385), "c105a20b01"));
    EXPECT_EQ(m_world->States().quest.layout.items.top, 245);
    EXPECT_TRUE(DocumentOpen("misiones"));
}

// The quest's document is drawn at the quest's turn: after the event NPC windows' and before the pet's, at a point of
// the GUI that drew.
TEST_F(CharacterScenesTest, TheQuestIsDrawnAtItsTurn)
{
    StartAfresh(Stretch{.name = "turn", .start = Start::QuestListBesideTheCharacter});
    Run("open");
    Client::Ui::PanelTable& table = m_world->PanelTable();
    std::vector<std::pair<std::string_view, std::size_t>> shown;
    Client::Ui::IPanel* before = table.WindowOf(Client::Ui::EventNpcPanel);
    Client::Ui::IPanel* after = table.WindowOf(Client::Ui::PetPanel);
    ASSERT_NE(before, nullptr);
    ASSERT_NE(after, nullptr);
    TurnSpy beforeSpy(*before, [this, &shown] { shown.emplace_back("event", m_guiPoints.size()); });
    TurnSpy afterSpy(*after, [this, &shown] { shown.emplace_back("pet", m_guiPoints.size()); });
    table.RegisterTheWindows(Client::Ui::EventNpcPanel, beforeSpy);
    table.RegisterTheWindows(Client::Ui::PetPanel, afterSpy);
    Client::Session::RuntimeStates& states = m_world->States();
    states.quest.ports.show = [this, &shown, show = states.quest.ports.show](const Client::Quests::QuestView& view)
    {
        shown.emplace_back("quest", m_guiPoints.size());
        return show(view);
    };

    Run("turn");
    table.RegisterTheWindows(Client::Ui::EventNpcPanel, *before);
    table.RegisterTheWindows(Client::Ui::PetPanel, *after);

    ASSERT_EQ(shown.size(), 3u);
    EXPECT_EQ(shown[0].first, "event");
    EXPECT_EQ(shown[1].first, "quest");
    EXPECT_EQ(shown[2].first, "pet");
    ASSERT_LT(shown[1].second, m_guiPoints.size());
    EXPECT_TRUE(m_guiPoints[shown[1].second].drew);
    EXPECT_EQ(shown[1].second + 1, shown[2].second);
}

// ADR 0031 decision 10: the pet window's document lies on the right canvas and the raven label's on the screen's top
// edge, which at 75 % of a 1080p screen are two places.
TEST_F(CharacterScenesTest, ThePetsDocumentsLieOnTheirCanvasesAt75)
{
    const Client::Tests::ScopedInterfaceScale smaller(75);
    m_gui->Resize(Screen());
    StartAfresh(Stretch{.name = "canvases", .start = Start::CharacterAndPet, .horse = true, .raven = true});

    Run("turn");

    const auto layout = Client::Render::ScreenLayout::For(Screen());
    ASSERT_NE(layout.Transform(Canvas::RightTop), layout.Transform(Canvas::Right));
    std::vector<std::string> seen;
    for (const Client::Gui::GuiWindowFiles& open : m_gui->OpenFiles())
    {
        for (const std::string& file : open.skinFiles)
        {
            const std::string name = std::filesystem::path(file).filename().string();
            if (name != "mascota.rml" && name != "mascota-cuervo.rml")
                continue;
            seen.push_back(name);
            const Canvas canvas = name == "mascota.rml" ? Canvas::Right : Canvas::RightTop;
            EXPECT_EQ(m_gui->CanvasOf(open.window), layout.Transform(canvas)) << name;
        }
    }
    EXPECT_EQ(seen.size(), 2U);
}

// ADR 0031 decision 10: the quest window's document lies on the right canvas, where its clicks and its 3D items are:
// at 100 % of a 1080p screen the HUD's canvas is another place, and at 75 % the screen's top edge is too.
TEST_F(CharacterScenesTest, TheQuestsDocumentLiesOnTheRightCanvas)
{
    for (const int percent : {100, 75})
    {
        SCOPED_TRACE(percent);
        const Client::Tests::ScopedInterfaceScale scale(percent);
        m_gui->Resize(Screen());
        StartAfresh(Stretch{.name = "canvas", .start = Start::QuestListBesideTheCharacter});

        Run("turn");

        const auto layout = Client::Render::ScreenLayout::For(Screen());
        ASSERT_NE(layout.Transform(Canvas::Hud), layout.Transform(Canvas::Right));
        int seen = 0;
        for (const Client::Gui::GuiWindowFiles& open : m_gui->OpenFiles())
        {
            for (const std::string& file : open.skinFiles)
            {
                if (std::filesystem::path(file).filename() != "misiones.rml")
                    continue;
                ++seen;
                EXPECT_EQ(m_gui->CanvasOf(open.window), layout.Transform(Canvas::Right));
            }
        }
        EXPECT_EQ(seen, 1);
    }
}
} // namespace

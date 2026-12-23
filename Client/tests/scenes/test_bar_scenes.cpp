#include "test_game_t16_support.h"

#include "Audio/SoundId.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Gui/BarWindows.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Kernel/ItemState.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Network/Packet.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneContext.h"
#include "Session/GamePanelSet.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/Bytes.h"
#include "support/CodedLetters.h"
#include "support/DocumentBar.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The bar's clicks and helps in a game scene (bar Task 6), where the steps and the helps ask the bar's documents for
// their zones: each press does what it did with the ported rectangles (data/bar/presses.txt, recorded before), a
// window over the bar keeps its press, and the zones are the last draw's. Since bar Task 7 the documents draw the bar,
// a help's text with it, in letters the test reads back (CodedLetters).
namespace
{
using Client::Input::InputEvent;
using Client::Input::Key;
using Client::Input::MouseButton;

constexpr Client::Core::PixelSize Screen{1920, 1080};

std::filesystem::path PressesData()
{
    return std::filesystem::path(MU_CLIENT_BAR_DATA_DIR) / "presses.txt";
}

enum class Gesture : std::uint8_t
{
    Left,
    Right,
    Hover,
    CtrlOne,
};

// A gesture at a point of the Hud canvas, in reference units.
struct Press
{
    std::string_view name;
    Gesture gesture = Gesture::Left;
    float x = 0.0f;
    float y = 0.0f;
};

// Each zone in turn, at its middle (and both sides of some edges), in an order where the panels toggle: the buttons,
// the helps, the skill's hover and button, the list's skills (slot 3 in the first row, 22 in the second) and Ctrl + 1
// on slot 5, the raven's four orders, the quick slots with both buttons, and the strip.
constexpr std::array<Press, 37> Script{{
    {"world", Gesture::Hover, 320.0f, 200.0f},
    {"commands", Gesture::Left, 32.0f, 443.0f},
    {"commands-top", Gesture::Left, 32.0f, 434.0f},
    {"commands-help-bottom", Gesture::Left, 32.0f, 453.0f},
    {"guild", Gesture::Left, 608.0f, 468.0f},
    {"friends", Gesture::Left, 608.0f, 444.0f},
    {"party", Gesture::Left, 360.0f, 464.0f},
    {"character", Gesture::Left, 391.0f, 464.0f},
    {"inventory", Gesture::Left, 422.0f, 464.0f},
    {"inventory-left-in", Gesture::Left, 410.0f, 452.0f},
    {"inventory-left-out", Gesture::Left, 409.5f, 460.0f},
    {"inventory-right-in", Gesture::Left, 433.5f, 460.0f},
    {"inventory-right-out", Gesture::Left, 434.0f, 460.0f},
    {"life", Gesture::Left, 123.0f, 456.0f},
    {"mana", Gesture::Left, 515.0f, 456.0f},
    {"experience", Gesture::Left, 320.0f, 442.0f},
    {"ag", Gesture::Left, 558.0f, 455.0f},
    {"skill-hover", Gesture::Hover, 320.0f, 462.0f},
    {"skill-open", Gesture::Left, 320.0f, 462.0f},
    {"list-slot-3", Gesture::Left, 112.0f, 391.0f},
    {"skill-reopen", Gesture::Left, 320.0f, 462.0f},
    {"list-slot-22", Gesture::Left, 80.0f, 339.0f},
    {"skill-reopen-keys", Gesture::Left, 320.0f, 462.0f},
    {"list-slot-5-ctrl-1", Gesture::CtrlOne, 176.0f, 391.0f},
    {"raven-0", Gesture::Left, 272.0f, 348.0f},
    {"skill-reopen-1", Gesture::Left, 320.0f, 462.0f},
    {"raven-1", Gesture::Left, 304.0f, 348.0f},
    {"skill-reopen-2", Gesture::Left, 320.0f, 462.0f},
    {"raven-2", Gesture::Left, 336.0f, 348.0f},
    {"skill-reopen-3", Gesture::Left, 320.0f, 462.0f},
    {"raven-3", Gesture::Left, 368.0f, 348.0f},
    {"quick-slot-0-left", Gesture::Left, 218.0f, 462.0f},
    {"quick-slot-0-right", Gesture::Right, 218.0f, 462.0f},
    {"quick-slot-1-right", Gesture::Right, 249.0f, 462.0f},
    {"quick-slot-2-right", Gesture::Right, 280.0f, 462.0f},
    {"strip", Gesture::Left, 300.0f, 440.0f},
    {"world-again", Gesture::Hover, 320.0f, 200.0f},
}};

// The repository's skins, with a text after one file's own: a rule that moves a zone or a window.
class BarSkins final : public Client::Gui::ISkinFiles
{
public:
    void Append(std::string file, std::string text)
    {
        m_file = std::move(file);
        m_text = std::move(text);
    }

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        std::optional<std::string> read = m_files.Read(path);
        if (read && !m_file.empty() && path.ends_with(m_file))
            *read += m_text;
        return read;
    }

    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return m_files.Stamp(path);
    }

    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

private:
    Client::Gui::FolderSkinFiles m_files{Client::Tests::RepoDataDir().parent_path() / "Interface"};
    std::string m_file;
    std::string m_text;
};

std::string Escaped(std::string_view text)
{
    std::string escaped;
    for (const char letter : text)
    {
        const auto byte = static_cast<unsigned char>(letter);
        if (byte >= 0x20 && byte < 0x7f && letter != '\\' && letter != '|')
            escaped.push_back(letter);
        else
            escaped += std::format("\\x{:02x}", byte);
    }
    return escaped;
}

// The calls of rand() from `from` to `to`.
std::uint64_t RandomsBetween(std::uint32_t from, std::uint32_t to)
{
    constexpr std::uint64_t Limit = 50'000'000;
    Client::Crt::CrtRandom random(from);
    for (std::uint64_t count = 0; count < Limit; ++count)
    {
        if (random.State() == to)
            return count;
        static_cast<void>(random.Next());
    }
    ADD_FAILURE() << "no rand() count reaches the state";
    return Limit;
}

// The game scene in Lorencia on a 1920 × 1080 screen, with the GUI host as Main makes it, the panels' owners and the
// bar of a hero with 25 skills, the raven and the quick slots' potions.
class BarScenesTest : public Client::Tests::T16::SceneTest
{
protected:
    void SetUp() override
    {
        SceneTest::SetUp();
        if (HasFatalFailure())
            return;
        ASSERT_NO_FATAL_FAILURE(EnterTheGame());
        for (int step = 0; step < 31; ++step)
            Step();
        ASSERT_FALSE(m_scene->Failure().has_value()) << *m_scene->Failure();
        HideTheSiegePanel();
        TheBar();
        static_cast<void>(Sent());
        m_texts = m_target.Texts().size();
        m_guiTexts = m_guiPoints.size();
    }

    // The scene entered with the host, before its first step.
    void EnterTheGame()
    {
        auto created = Client::Gui::GuiHost::Create(Client::Gui::GuiServices{.textures = m_guiTextures,
                                                                             .clock = m_guiClock,
                                                                             .log = m_guiLog,
                                                                             .dataRoot = m_dataRoot,
                                                                             .skins = m_skins,
                                                                             .skin = Skin(),
                                                                             .fonts = Client::Tests::CodedLettersFor},
                                                    Screen);
        ASSERT_TRUE(created.HasValue()) << created.Error();
        m_gui = std::move(created).Value();
        m_target.onGui = [this](const Client::Render::GuiDrawList& list) { RecordTheGui(list); };
        m_panels.emplace(*m_resources, Client::Session::WiresOf(m_online->session));
        m_target.SetScreen(Screen);
        Client::Scenes::SceneContext context = Context();
        context.textMeasure = &m_letters;
        context.gui = m_gui.get();
        m_ownedScene = std::make_unique<Client::Scenes::GameScene>(context, &m_online->session, m_models.get(),
                                                                   &m_data->items->table, &m_models->TextureSlots(),
                                                                   &*m_data->gates, &*m_data->skills, &*m_data->text);
        m_scene = m_ownedScene.get();
        const auto entered = m_scene->Enter();
        ASSERT_TRUE(entered.HasValue()) << entered.Error();
        m_clock.Advance(std::chrono::seconds{4});
    }

    // The host's skin: season1, whose presses presses.txt recorded.
    [[nodiscard]] virtual std::string Skin() const
    {
        return std::string(Client::Gui::Season1Skin);
    }

    void TearDown() override
    {
        if (m_scene != nullptr)
            m_scene->Leave();
        m_ownedScene.reset();
        m_scene = nullptr;
        SceneTest::TearDown();
    }

    // Life 30 of 100, mana 50 of 100, a level, AG 20 of 36, the 25 skills of the bar's tests with a hidden one after
    // them, the raven and the quick slots' apple, mana potion and antidote.
    void TheBar()
    {
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.life = 30;
        own.maxLife = 100;
        own.mana = 50;
        own.maxMana = 100;
        own.level = 1;
        own.experience = 350;
        own.nextExperience = 1000;
        own.bp = 20;
        own.maxBp = 36;
        constexpr std::array<std::uint8_t, 26> Skills{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
                                                      0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12,
                                                      0x13, 0x14, 0x3e, 0x41, 0x4c, 0x2c, 0x18, 0x43};
        for (std::size_t slot = 0; slot < Skills.size(); ++slot)
            own.SetSkillAt(slot, Skills[slot]);
        own.byte6a = 26;
        own.byte6b = 1;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        Hero().skillIndex = 2;
        Hero().darkSpirit.emplace();
        PutItem(0, 0x1c00);
        PutItem(5, 0x1c04);
        PutItem(9, 0x1c08);
    }

    void PutItem(std::size_t cell, std::uint16_t type)
    {
        Client::Kernel::ItemState& item = m_world->Inventory().cells[cell];
        item.id = type;
        item.durability = 3;
        item.occupied = 1;
    }

    // Main's routing (Platform::Sdl::PumpEvents with the host's offer): the game gets what no window took.
    void Send(const InputEvent& event)
    {
        if (!m_gui->Offer(event, m_input))
            m_input.Apply(event);
    }

    // To that point of the 1920 × 1080 screen's Hud canvas, at the interface size now.
    void MoveTo(float x, float y)
    {
        const Client::Render::CanvasTransform hud =
            Client::Render::ScreenLayout::For(Screen).Transform(Client::Render::Canvas::Hud);
        MoveToPixel(hud.X(x), hud.Y(y));
    }

    void MoveToPixel(float x, float y)
    {
        Send({.kind = InputEvent::Kind::Motion, .x = x, .y = y});
    }

    // A frame as Main runs it: the step, the host's update, the draw and the network. Its line: the state after the
    // step and after the draw, and what went to the GameServer.
    std::string Frame(std::string_view label)
    {
        const std::uint32_t before = m_cloth->random.State();
        m_scene->Step(m_input);
        m_input.ConsumeEdges();
        const std::uint32_t stepped = m_cloth->random.State();
        std::string line = std::format("{} step {}", label, StepState(before, stepped));
        m_gui->Update();
        Draw();
        const std::uint32_t drawn = m_cloth->random.State();
        line += std::format(" | draw rand={:08x}+{} texts={}", drawn, RandomsBetween(stepped, drawn), NewTexts());
        static_cast<void>(m_online->session.Poll());
        line += " | sent" + SentPackets();
        m_clock.Advance(Client::Tests::T16::FrameTime);
        if (m_scene->Failure())
            ADD_FAILURE() << label << ": " << *m_scene->Failure();
        return line;
    }

    std::string StepState(std::uint32_t before, std::uint32_t stepped) const
    {
        const Client::Ui::GameUiState& ui = m_world->GameUi();
        const Client::Kernel::MouseState& mouse = m_world->Mouse();
        const std::optional<Client::Audio::SoundId>& sound = m_world->LastSoundId();
        return std::format("rand={:08x}+{} panels={:08x} list={} onUi={} update={}/{} click={} held={} right={} "
                           "skill={} tooltip={}@{},{} keys={} sound={}",
                           stepped, RandomsBetween(before, stepped), OpenPanels(), ui.skillListOpen, ui.mouseOnUi,
                           mouse.updateTime, mouse.updateTimeMax, mouse.pendingClick ? 1 : 0, mouse.leftHeld ? 1 : 0,
                           ui.rightClick ? 1 : 0, m_world->Hero().skillIndex, ui.skillTooltip, ui.skillTooltipX,
                           ui.skillTooltipY, Keys(), sound ? sound->Value() : -1);
    }

    // Whether a window of the host shows that skin document.
    [[nodiscard]] bool DocumentOpen(std::string_view document) const
    {
        const std::string ending = std::format("/{}.rml", document);
        return std::ranges::any_of(m_gui->OpenFiles(),
                                   [&ending](const Client::Gui::GuiWindowFiles& window)
                                   {
                                       return std::ranges::any_of(window.skinFiles, [&ending](const std::string& file)
                                                                  { return file.ends_with(ending); });
                                   });
    }

    [[nodiscard]] std::size_t BarDocumentsOpen() const
    {
        return static_cast<std::size_t>(std::ranges::count_if(
            Client::GameGui::BarDocuments, [this](std::string_view document) { return DocumentOpen(document); }));
    }

    // In place of the bar's 25: skills 1 to `count` in the first slots, all shown.
    void TheFirstSkills(std::uint8_t count)
    {
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        for (std::size_t slot = 0; slot < 0x40; ++slot)
            own.SetSkillAt(slot, slot < count ? static_cast<std::uint8_t>(slot + 1) : std::uint8_t{0});
        own.byte6a = count;
        own.byte6b = 0;
        Hero().skillIndex = 0;
    }

    // F3 11 with 0xfe: the skill learned in that slot (0x4c5070), which reads Skill.bmd as Main's session does.
    void Learn(std::uint8_t slot, std::uint8_t skill)
    {
        m_resources->skills = &*m_data->skills;
        Receive(Client::Tests::Bytes({0xc1, 8, 0xf3, 0x11, 0xfe, 0, slot, skill}));
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
    }

    // A frame whose line the test does not read.
    void Run(std::string_view label)
    {
        static_cast<void>(Frame(label));
    }

    void Button(MouseButton button, bool down)
    {
        Send({.kind = down ? InputEvent::Kind::ButtonDown : InputEvent::Kind::ButtonUp, .button = button});
    }

    // The panels' bits that PanelRegistry finds open, asked with a rand() of its own.
    std::uint32_t OpenPanels() const
    {
        Client::Crt::CrtRandom scratch;
        Client::Ui::PanelRegistry panels(*m_world, scratch);
        std::uint32_t open = 0;
        for (std::uint32_t bit = 1; bit <= Client::Ui::InventoryPanel; bit <<= 1)
        {
            if (panels.IsOpen(bit))
                open |= bit;
        }
        return open;
    }

    std::string Keys() const
    {
        std::string keys;
        const auto& slots = m_world->OwnCharacter().skillKeys[0];
        for (std::size_t slot = 0; slot < slots.size(); ++slot)
        {
            if (slots[slot] != 0xff)
                keys += std::format("{}:{},", slot, slots[slot]);
        }
        return keys.empty() ? "-" : keys;
    }

    // A point of the frame where the GUI drew: the frame's events before it, whether it drew anything, and its texts
    // with how many of the text drawer's came before them.
    struct GuiPoint
    {
        std::size_t frame = 0;
        std::size_t events = 0;
        bool drew = false;
        std::size_t textsBefore = 0;
        std::vector<std::string> texts;
    };

    void RecordTheGui(const Client::Render::GuiDrawList& list)
    {
        m_guiPoints.push_back(GuiPoint{.frame = m_target.frames.size() - 1,
                                       .events = m_target.frames.back().events.size(),
                                       .drew = !list.Commands().empty(),
                                       .textsBefore = m_target.Texts().size(),
                                       .texts = Client::Tests::DecodedGuiTexts(list, m_guiTextures)});
    }

    // The texts drawn since the last call, the text drawer's and the GUI's (a help's, in the bar's documents), in the
    // order the frame drew them.
    std::string NewTexts()
    {
        std::string texts;
        const auto& all = m_target.Texts();
        const auto guiTextsUpTo = [this, &texts](std::size_t drawn)
        {
            for (; m_guiTexts < m_guiPoints.size() && m_guiPoints[m_guiTexts].textsBefore <= drawn; ++m_guiTexts)
            {
                for (const std::string& text : m_guiPoints[m_guiTexts].texts)
                    texts += Escaped(text) + "|";
            }
        };
        for (; m_texts < all.size(); ++m_texts)
        {
            guiTextsUpTo(m_texts);
            texts += Escaped(all[m_texts].text) + "|";
        }
        guiTextsUpTo(all.size());
        return texts.empty() ? "-" : texts;
    }

    std::string SentPackets()
    {
        std::string bytes;
        for (const Client::Network::Packet& packet : Sent().packets)
        {
            bytes += " ";
            for (const std::byte byte : packet.Bytes())
                bytes += std::format("{:02x}", static_cast<unsigned>(byte));
        }
        return bytes.empty() ? " -" : bytes;
    }

    // The press's frames: the mouse there for a frame, then the button or the keys down for one and up for one.
    std::vector<std::string> Play(const Press& press)
    {
        std::vector<std::string> lines;
        MoveTo(press.x, press.y);
        lines.push_back(Frame(std::format("{} move", press.name)));
        switch (press.gesture)
        {
        case Gesture::Hover:
            lines.push_back(Frame(std::format("{} hover", press.name)));
            break;
        case Gesture::Left:
        case Gesture::Right:
        {
            const MouseButton button = press.gesture == Gesture::Left ? MouseButton::Left : MouseButton::Right;
            Send({.kind = InputEvent::Kind::ButtonDown, .button = button});
            lines.push_back(Frame(std::format("{} down", press.name)));
            Send({.kind = InputEvent::Kind::ButtonUp, .button = button});
            lines.push_back(Frame(std::format("{} up", press.name)));
            break;
        }
        case Gesture::CtrlOne:
            Send({.kind = InputEvent::Kind::KeyDown, .key = Key::CtrlLeft});
            Send({.kind = InputEvent::Kind::KeyDown, .key = Key::Digit1});
            lines.push_back(Frame(std::format("{} keys", press.name)));
            Send({.kind = InputEvent::Kind::KeyUp, .key = Key::Digit1});
            Send({.kind = InputEvent::Kind::KeyUp, .key = Key::CtrlLeft});
            lines.push_back(Frame(std::format("{} release", press.name)));
            break;
        }
        return lines;
    }

    std::vector<std::string> PlayTheScript()
    {
        std::vector<std::string> lines;
        for (const Press& press : Script)
        {
            for (std::string& line : Play(press))
                lines.push_back(std::move(line));
        }
        return lines;
    }

    Client::Tests::RecordingSink m_guiSink;
    Client::Core::Log m_guiLog{m_guiSink, Client::Core::LogLevel::Debug};
    Client::Tests::FakeClock m_guiClock;
    Client::Tests::FakeTextureStore m_guiTextures;
    BarSkins m_skins;
    std::unique_ptr<Client::Gui::GuiHost> m_gui;
    std::optional<Client::Session::GamePanelSet> m_panels;
    std::size_t m_texts = 0;
    std::vector<GuiPoint> m_guiPoints;
    std::size_t m_guiTexts = 0;
};

// The recorded frames, without the comments, each without its line end (\n, or \r\n where a checkout gave it).
std::vector<std::string> RecordedPresses(const std::filesystem::path& path = PressesData())
{
    std::ifstream file(path, std::ios::binary);
    std::vector<std::string> lines;
    for (std::string line; std::getline(file, line);)
    {
        if (line.ends_with('\r'))
            line.pop_back();
        if (!line.starts_with('#'))
            lines.push_back(line);
    }
    return lines;
}

// A Windows checkout (core.autocrlf) gives the recording CRLF line ends: its frames read the same.
TEST(BarPressesDataTest, ACrlfCopyReadsTheSameFrames)
{
    const std::vector<std::string> recorded = RecordedPresses();
    ASSERT_FALSE(recorded.empty());
    const Client::Tests::TemporaryFolder folder("bar-presses");
    const std::filesystem::path copy = folder.Path() / "presses.txt";
    {
        std::ofstream crlf(copy, std::ios::binary);
        for (const std::string& frame : recorded)
            crlf << frame << "\r\n";
    }

    const std::vector<std::string> fromCrlf = RecordedPresses(copy);

    ASSERT_EQ(fromCrlf.size(), recorded.size());
    const auto [crlfFrame, recordedFrame] = std::ranges::mismatch(fromCrlf, recorded);
    EXPECT_TRUE(crlfFrame == fromCrlf.end()) << Escaped(*crlfFrame) << "\n" << Escaped(*recordedFrame);
}

// The scene opens the bar's four documents when it enters and closes them when it leaves.
TEST_F(BarScenesTest, TheSceneOpensTheBarsDocumentsAndClosesThemWhenItLeaves)
{
    EXPECT_EQ(BarDocumentsOpen(), Client::GameGui::BarDocuments.size());
    m_scene->Leave();
    EXPECT_EQ(BarDocumentsOpen(), 0u);
    m_scene = nullptr;
}

// Each press on the bar, with the steps and the helps asking the documents' zones, does what it did with the ported
// rectangles (data/bar/presses.txt, recorded at 5623fa3c): the same state after each step, rand() after each draw,
// texts and packets.
TEST_F(BarScenesTest, ThePressesDoWhatTheyDid)
{
    const std::vector<std::string> recorded = RecordedPresses();
    ASSERT_EQ(recorded.size(), 108u);
    ASSERT_EQ(BarDocumentsOpen(), Client::GameGui::BarDocuments.size());

    const std::vector<std::string> played = PlayTheScript();

    ASSERT_EQ(played.size(), recorded.size());
    for (std::size_t frame = 0; frame < played.size(); ++frame)
        EXPECT_EQ(played[frame], recorded[frame]);
}

// The bar's three pieces and its two orbs, which only the bar draws.
constexpr std::array<std::uint16_t, 5> BarPieces{0xe6, 0xe7, 0xe8, 0xea, 0xeb};

// Bar Task 7: the documents draw the bar at its four points, each layer at a 2D end (the batch drawn before it), and
// the batch draws none of the bar's pieces.
TEST_F(BarScenesTest, TheDocumentsDrawTheBarInPlaceOfThePortedQuads)
{
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    const std::size_t frame = m_target.frames.size() - 1;
    const auto& events = m_target.frames[frame].events;
    std::vector<GuiPoint> drawn;
    std::copy_if(m_guiPoints.begin() + static_cast<std::ptrdiff_t>(points), m_guiPoints.end(),
                 std::back_inserter(drawn),
                 [frame](const GuiPoint& point) { return point.frame == frame && point.drew; });
    ASSERT_EQ(drawn.size(), Client::GameGui::BarDocuments.size());
    for (const GuiPoint& point : drawn)
    {
        ASSERT_GT(point.events, 0u);
        EXPECT_EQ(events[point.events - 1].kind, Client::Tests::FrameEvent::Kind::Flush);
    }
    EXPECT_LT(drawn.front().events, drawn.back().events);
    EXPECT_TRUE(std::ranges::none_of(events,
                                     [](const Client::Tests::FrameEvent& event)
                                     {
                                         return event.kind == Client::Tests::FrameEvent::Kind::Quad &&
                                                event.texture.has_value() &&
                                                std::ranges::find(BarPieces, event.texture->value) != BarPieces.end();
                                     }));
}

// A skin's rule after season1's that moves the character's zone over the world.
class MovedZoneTest : public BarScenesTest
{
protected:
    void SetUp() override
    {
        m_skins.Append("barra.rcss", "\n#character-zone { left: 300dp; top: 200dp; }\n");
        BarScenesTest::SetUp();
    }
};

// Moving a zone in a skin moves its click (call 2): a press on the ported rectangle opens nothing, and one where the
// skin put the zone opens the character.
TEST_F(MovedZoneTest, AZoneMovedInTheSkinMovesItsClick)
{
    static_cast<void>(Play({"ported", Gesture::Left, 391.0f, 464.0f}));
    EXPECT_EQ(OpenPanels() & Client::Ui::CharacterPanel, 0u);

    static_cast<void>(Play({"moved", Gesture::Left, 312.0f, 212.0f}));
    EXPECT_NE(OpenPanels() & Client::Ui::CharacterPanel, 0u);
}

// The options panel, moved by its skin over the bar's character button, takes the press there: the game sees none,
// though the button's zone is under the mouse.
TEST_F(BarScenesTest, AWindowOverTheBarKeepsThePress)
{
    m_skins.Append("opciones.rcss", "\n#opciones { top: 250dp; }\n");
    m_world->GameUi().optionsRequested = true;
    Run("opened");
    ASSERT_TRUE(DocumentOpen("opciones"));
    MoveTo(400.0f, 460.0f);
    Run("over");

    Button(MouseButton::Left, true);
    Run("pressed");

    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_FALSE(m_world->Mouse().leftHeld);
    EXPECT_EQ(OpenPanels() & Client::Ui::CharacterPanel, 0u);
    Button(MouseButton::Left, false);
    Run("released");
    EXPECT_TRUE(DocumentOpen("opciones"));
}

// The bar's strip at 300, 440 is no zone and the documents take no press: the game latches it.
TEST_F(BarScenesTest, APressOnTheStripReachesTheGame)
{
    MoveTo(300.0f, 440.0f);
    Run("over");

    Button(MouseButton::Left, true);
    Run("pressed");

    EXPECT_TRUE(m_world->Mouse().pendingClick);
    EXPECT_TRUE(m_world->Mouse().leftHeld);
}

// Call 6: the steps read the zones the last draw laid out. A skill learned in a frame (its F3 11 before the step)
// moves the list's places in that step and its zones from the next frame: at x 300 the step that learns it finds slot
// 0 of the three's list (272 to 304), with its place in the four's (256), and the next one slot 1 of the four's (288
// to 320).
TEST_F(BarScenesTest, TheZonesAreLastFramesLayout)
{
    TheFirstSkills(3);
    m_world->GameUi().skillListOpen = 1;
    MoveTo(300.0f, 390.0f);
    Run("shown");
    Run("over slot 0");
    const Client::Ui::GameUiState& ui = m_world->GameUi();
    ASSERT_EQ(ui.skillTooltip, 0);
    ASSERT_EQ(ui.skillTooltipX, 272 + 16);

    ASSERT_NO_FATAL_FAILURE(Learn(3, 4));
    Run("learned");

    EXPECT_EQ(ui.skillTooltip, 0);
    EXPECT_EQ(ui.skillTooltipX, 256 + 16);
    Run("laid out");
    EXPECT_EQ(ui.skillTooltip, 1);
    EXPECT_EQ(ui.skillTooltipX, 288 + 16);
}

// The same for the raven's orders, whose zones come with the hero's raven (set here as TransitionRaven sets it) while
// the list is open: the step of the frame it comes finds none of them under the mouse, and the next one points at its
// second order.
TEST_F(BarScenesTest, TheRavensOrdersTakeTheMouseFromTheFrameAfterItComes)
{
    Hero().darkSpirit.reset();
    m_world->GameUi().skillListOpen = 1;
    MoveTo(304.0f, 348.0f);
    Run("without the raven");
    Run("still without it");
    const Client::Ui::GameUiState& ui = m_world->GameUi();
    ASSERT_EQ(ui.skillTooltip, -1);

    Hero().darkSpirit.emplace();
    Run("it comes");

    EXPECT_EQ(ui.skillTooltip, -1);
    Run("laid out");
    EXPECT_EQ(ui.skillTooltip, 0x79);
}

// A help of each of the three layers that ask, with its text as data/bar/presses.txt recorded it.
struct FirstDrawHelp
{
    std::string_view name;
    float x = 0.0f;
    float y = 0.0f;
    std::string_view text;
};

void PrintTo(const FirstDrawHelp& help, std::ostream* out)
{
    *out << help.name;
}

class FirstDrawTest : public BarScenesTest, public testing::WithParamInterface<FirstDrawHelp>
{
};

// The first draw after Enter (the fixture's steps draw nothing): the ported helps read the mouse on the drawn screen's
// Hud canvas, and each layer's zones answer there, also those whose layer the frame shows after the help asks (the
// experience at 23, before barra-medidores; the life at 29, before barra; the guild, before barra-frente).
TEST_P(FirstDrawTest, TheFirstDrawShowsTheHelpUnderTheMouse)
{
    const FirstDrawHelp& help = GetParam();
    MoveTo(help.x, help.y);

    const std::string line = Frame("first draw");

    constexpr std::string_view Texts = " texts=";
    const std::size_t from = line.find(Texts) + Texts.size();
    const std::string texts = "|" + line.substr(from, line.find(" | sent", from) - from);
    EXPECT_NE(texts.find(std::format("|{}|", help.text)), std::string::npos) << help.name << ": " << texts;
}

INSTANTIATE_TEST_SUITE_P(BarLayers, FirstDrawTest,
                         testing::Values(FirstDrawHelp{"experience", 320.0f, 442.0f, "Exp : 350/1000"},
                                         FirstDrawHelp{"life", 123.0f, 456.0f, "Vida: 30/100"},
                                         FirstDrawHelp{"guild", 608.0f, 468.0f, "Guild(G)"}),
                         [](const testing::TestParamInfo<FirstDrawHelp>& param)
                         { return std::string(param.param.name); });

// The example skin's bar (skins Task 4): its buttons at its places.
class ExampleBarScenesTest : public BarScenesTest
{
protected:
    [[nodiscard]] std::string Skin() const override
    {
        return "ejemplo";
    }
};

// What a recorded line holds of what a press does: the panels open after its step, and what went to the GameServer.
std::string WhatItDid(const std::string& line)
{
    const std::size_t panels = line.find("panels=");
    const std::size_t sent = line.find("| sent");
    if (panels == std::string::npos || sent == std::string::npos)
        return line;
    return line.substr(0, line.find(' ', panels)).substr(panels) + " " + line.substr(sent);
}

std::string RecordedWhatItDid(std::string_view label)
{
    const std::vector<std::string> recorded = RecordedPresses();
    const auto found = std::ranges::find_if(recorded, [label](const std::string& line)
                                            { return line.starts_with(std::format("{} step ", label)); });
    EXPECT_NE(found, recorded.end()) << label;
    return found == recorded.end() ? std::string() : WhatItDid(*found);
}

// Each button at the middle of its place does what season1's press of it did, in the recording's order: the commands
// window opens and, pressed again, closes; then the guild, the friends, the party, the character and the inventory.
TEST_F(ExampleBarScenesTest, TheExamplesButtonsOpenTheirWindows)
{
    constexpr std::array<Press, 7> Buttons{{
        {"commands", Gesture::Left, 563.0f, 458.0f},
        {"commands-top", Gesture::Left, 563.0f, 458.0f},
        {"guild", Gesture::Left, 608.0f, 468.0f},
        {"friends", Gesture::Left, 608.0f, 444.0f},
        {"party", Gesture::Left, 485.0f, 458.0f},
        {"character", Gesture::Left, 511.0f, 458.0f},
        {"inventory", Gesture::Left, 537.0f, 458.0f},
    }};
    ASSERT_EQ(BarDocumentsOpen(), 2U);

    for (const Press& press : Buttons)
    {
        const std::vector<std::string> played = Play(press);
        ASSERT_EQ(played.size(), 3U);
        EXPECT_EQ(WhatItDid(played[1]), RecordedWhatItDid(std::format("{} down", press.name))) << press.name;
        EXPECT_EQ(WhatItDid(played[2]), RecordedWhatItDid(std::format("{} up", press.name))) << press.name;
        // At level 1 the friends button only answers that they need level 6.
        if (press.name == "friends")
        {
            EXPECT_NE(played[1].find("usar a funcao 'Meu Amigo"), std::string::npos) << played[1];
        }
    }
}

// The party button of season1 at 360, 464 is the example's AG gauge: nothing opens and the hero does not walk, as he
// does for a press on the world above the band.
TEST_F(ExampleBarScenesTest, APressWhereSeason1HadAButtonOpensNothing)
{
    const std::vector<std::string> world = Play({"world", Gesture::Left, 200.0f, 300.0f});
    ASSERT_TRUE(
        std::ranges::any_of(world, [](const std::string& line) { return line.find("| sent -") == std::string::npos; }))
        << world[1];
    for (int frame = 0; frame < 30; ++frame)
        Run("walking");
    const std::uint32_t open = OpenPanels();

    for (const std::string& line : Play({"season1-party", Gesture::Left, 360.0f, 464.0f}))
        EXPECT_NE(line.find("| sent -"), std::string::npos) << line;
    for (int frame = 0; frame < 3; ++frame)
        EXPECT_NE(Frame("after").find("| sent -"), std::string::npos);

    EXPECT_EQ(OpenPanels(), open);
}

// The scene entered, before its first step.
class FirstStepTest : public BarScenesTest
{
protected:
    void SetUp() override
    {
        SceneTest::SetUp();
        if (HasFatalFailure())
            return;
        ASSERT_NO_FATAL_FAILURE(EnterTheGame());
    }
};

// Before the first draw the scene's screen is the 640 × 480 reference (GameFrame::screen), on whose Hud canvas the
// ported step read the mouse: the pixel 391, 464 was the character's button there, and the zones answer the same.
TEST_F(FirstStepTest, TheFirstStepAsksTheZonesWhereThePortedStepLooked)
{
    MoveToPixel(391.0f, 464.0f);
    Button(MouseButton::Left, true);

    Step();

    ASSERT_FALSE(m_scene->Failure().has_value()) << *m_scene->Failure();
    EXPECT_NE(OpenPanels() & Client::Ui::CharacterPanel, 0u);
}

// The interface size that the options' Aceptar sets in a step (ClientSettings::SetInterfaceSize, in the options'
// stage), before the host's windows follow it: the ported steps of that same step read the mouse on the Hud canvas at
// the new size, and so do the zones.
TEST_F(BarScenesTest, TheStepAfterANewInterfaceSizeAsksItsHudCanvas)
{
    Run("drawn at 100 %");
    const Client::Tests::ScopedInterfaceScale smaller(75);
    MoveTo(391.0f, 464.0f);
    Button(MouseButton::Left, true);

    Step();

    EXPECT_NE(OpenPanels() & Client::Ui::CharacterPanel, 0u);
}

// A new screen, on which Main lays the host's windows out before the step (GameClient::FollowTheScreenLayout): until
// the scene draws on it, its steps read the mouse on the last drawn screen (GameFrame::screen), as the ported steps
// did, and so do the zones.
TEST_F(BarScenesTest, TheStepAfterANewScreenAsksTheLastDrawnOne)
{
    Run("drawn at 1920 x 1080");
    constexpr Client::Core::PixelSize Larger{2560, 1440};
    m_target.SetScreen(Larger);
    m_gui->Resize(Larger);
    MoveTo(391.0f, 464.0f);
    Button(MouseButton::Left, true);

    Step();

    EXPECT_NE(OpenPanels() & Client::Ui::CharacterPanel, 0u);
}
} // namespace

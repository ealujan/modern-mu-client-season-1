#include "support/CursorArt.h"
#include "support/GuiScenes.h"

#include "support/BarArt.h"

#include "Assets/ArtSampling.h"
#include "Audio/SoundId.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Network/Packet.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneContext.h"
#include "Network/IdentityObfuscation.h"
#include "Session/GamePanelSet.h"
#include "Session/ServerSession.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "scenes/test_game_t16_support.h"
#include "support/CodedLetters.h"
#include "support/DocumentBar.h"
#include "support/DocumentLedger.h"
#include "support/EventMaps.h"
#include "support/FakeSocket.h"
#include "support/GuiAudit.h"
#include "support/GuiParity.h"
#include "support/LinesInPieces.h"
#include "support/RecordedLanguage.h"
#include "support/RecordingFrameTarget.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
// The steps that settle a world entry before a family's state.
constexpr int SettlingSteps = 31;
constexpr std::chrono::seconds EntryWait{4};
} // namespace

std::uint64_t RandomsBetween(std::uint32_t from, std::uint32_t to)
{
    constexpr std::uint64_t randomLimit = 50'000'000;
    Crt::CrtRandom random(from);
    for (std::uint64_t count = 0; count < randomLimit; ++count)
    {
        if (random.State() == to)
            return count;
        static_cast<void>(random.Next());
    }
    ADD_FAILURE() << "no rand() count reaches the state";
    return randomLimit;
}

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

void GuiSkins::Append(std::string file, std::string text)
{
    m_file = std::move(file);
    m_text = std::move(text);
}

std::string GuiSkins::Season1sOf(std::string_view path)
{
    for (const std::string_view moved : {"skins/movida/", "skins/cambiada/"})
    {
        if (path.starts_with(moved))
            return std::format("skins/season1/{}", path.substr(moved.size()));
    }
    return std::string(path);
}

std::optional<std::string> GuiSkins::Read(std::string_view path) const
{
    std::optional<std::string> read = m_files.Read(path);
    if (!read)
        read = m_tests.Read(path);
    if (!read)
        read = m_files.Read(Season1sOf(path));
    if (read && !m_file.empty() && path.ends_with(m_file))
        *read += m_text;
    if (read)
        read = DocumentLedger::Marked(path, std::move(*read));
    return read;
}

std::optional<std::int64_t> GuiSkins::Stamp(std::string_view path) const
{
    if (const std::optional<std::int64_t> stamp = m_files.Stamp(path))
        return stamp;
    const std::optional<std::int64_t> ofTheTests = m_tests.Stamp(path);
    return ofTheTests ? ofTheTests : m_files.Stamp(Season1sOf(path));
}

bool GuiSkins::HasFolder(std::string_view path) const
{
    return m_files.HasFolder(path) || m_tests.HasFolder(path);
}

GuiScene::GuiScene(Core::PixelSize screen) : m_screen(screen) {}

void GuiScene::SetUp()
{
    SceneTest::SetUp();
    if (HasFatalFailure())
        return;
    if (const std::optional<EntryMap> entry = StartsIn())
    {
        Teleport(entry->map, entry->x, entry->y, entry->gate);
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
    }
    ASSERT_NO_FATAL_FAILURE(EnterTheGame());
    for (int step = 0; step < SettlingSteps; ++step)
        Step();
    ASSERT_FALSE(m_scene->Failure().has_value()) << *m_scene->Failure();
    if (HidesTheSiegePanel())
        HideTheSiegePanel();
    TheWorld();
    static_cast<void>(Sent());
    m_texts = m_target.Texts().size();
    m_guiTexts = m_guiPoints.size();
}

void GuiScene::EnterTheGame()
{
    auto created = Gui::GuiHost::Create(Gui::GuiServices{.textures = m_guiTextures,
                                                         .clock = m_guiClock,
                                                         .log = m_guiLog,
                                                         .dataRoot = m_dataRoot,
                                                         .skins = m_skins,
                                                         .skin = SkinName(),
                                                         .fonts = CodedLettersFor,
                                                         .artSampling = Assets::SamplingOfArt},
                                        m_screen);
    ASSERT_TRUE(created.HasValue()) << created.Error();
    m_gui = std::move(created).Value();
    m_gui->SetLanguage(RecordedLanguage);
    m_target.onGui = [this](const Render::GuiDrawList& list) { RecordTheGui(list); };
    m_panels.emplace(*m_resources, Session::WiresOf(m_online->session));
    m_target.SetScreen(m_screen);
    Scenes::SceneContext context = Context();
    context.textMeasure = &m_letters;
    context.gui = m_gui.get();
    if (LendsTheWorldEntry())
        context.worldEntry = &*m_resources;
    m_ownedScene = std::make_unique<Scenes::GameScene>(context, &m_online->session, m_models.get(),
                                                       &m_data->items->table, &m_models->TextureSlots(),
                                                       &*m_data->gates, &*m_data->skills, &*m_data->text, ChatTables());
    m_scene = m_ownedScene.get();
    const auto entered = m_scene->Enter();
    ASSERT_TRUE(entered.HasValue()) << entered.Error();
    m_clock.Advance(EntryWait);
}

void GuiScene::TearDown()
{
    if (m_scene != nullptr)
        m_scene->Leave();
    m_ownedScene.reset();
    m_scene = nullptr;
    SceneTest::TearDown();
}

void GuiScene::Send(const Input::InputEvent& event)
{
    if (!m_gui->Offer(event, m_input))
        m_input.Apply(event);
}

void GuiScene::Button(Input::MouseButton button, bool down)
{
    Send({.kind = down ? Input::InputEvent::Kind::ButtonDown : Input::InputEvent::Kind::ButtonUp, .button = button});
}

void GuiScene::MoveTo(float x, float y, Render::Canvas canvas)
{
    const Render::CanvasTransform transform = Render::ScreenLayout::For(m_screen).Transform(canvas);
    MoveToPixel(transform.X(x), transform.Y(y));
}

void GuiScene::MoveToPixel(float x, float y)
{
    Send({.kind = Input::InputEvent::Kind::Motion, .x = x, .y = y});
}

std::string GuiScene::FrameLine(std::string_view label, const Probe& probe)
{
    const std::uint32_t before = m_cloth->random.State();
    m_scene->Step(m_input);
    m_input.ConsumeEdges();
    const std::uint32_t stepped = m_cloth->random.State();
    std::string line = std::format("{} step {}", label, StepState(before, stepped));
    m_gui->Update();
    Draw();
    Audit(label);
    const std::uint32_t drawn = m_cloth->random.State();
    line += std::format(" | draw rand={:08x}+{} texts={}", drawn, RandomsBetween(stepped, drawn), NewTexts());
    static_cast<void>(m_online->session.Poll());
    line += " | sent" + SentPackets();
    m_clock.Advance(T16::FrameTime);
    if (m_scene->Failure())
        ADD_FAILURE() << label << ": " << *m_scene->Failure();
    if (probe)
        line += " | " + probe(*this);
    return line;
}

void GuiScene::Run(std::string_view label)
{
    static_cast<void>(FrameLine(label));
}

void GuiScene::Audit(std::string_view label) const
{
    ASSERT_FALSE(m_target.frames.empty()) << label;
    const RecordedFrame& frame = m_target.frames.back();
    ASSERT_TRUE(frame.sceneEnd.has_value()) << label << ": the frame has no end of the scene to audit after";
    const auto name = [](std::optional<Render::TextureSlot> slot)
    { return slot ? std::format("texture slot {:#x}", slot->value) : std::string("without a texture"); };
    for (const std::string& found : PortedDrawingAfterTheScene(frame, name))
        ADD_FAILURE() << label << ": drawn outside the documents: " << found;
}

std::string GuiScene::StepState(std::uint32_t before, std::uint32_t stepped) const
{
    const Ui::GameUiState& ui = m_world->GameUi();
    const Kernel::MouseState& mouse = m_world->Mouse();
    const std::optional<Audio::SoundId>& sound = m_world->LastSoundId();
    return std::format("rand={:08x}+{} panels={:08x} list={} onUi={} update={}/{} click={} held={} right={} "
                       "skill={} tooltip={}@{},{} keys={} sound={}",
                       stepped, RandomsBetween(before, stepped), OpenPanels(), ui.skillListOpen, ui.mouseOnUi,
                       mouse.updateTime, mouse.updateTimeMax, mouse.pendingClick ? 1 : 0, mouse.leftHeld ? 1 : 0,
                       ui.rightClick ? 1 : 0, m_world->Hero().skillIndex, ui.skillTooltip, ui.skillTooltipX,
                       ui.skillTooltipY, Keys(), sound ? sound->Value() : -1);
}

std::uint32_t GuiScene::OpenPanels() const
{
    Crt::CrtRandom scratch;
    Ui::PanelRegistry panels(*m_world, scratch);
    std::uint32_t open = 0;
    for (std::uint32_t bit = 1; bit <= Ui::InventoryPanel; bit <<= 1)
    {
        if (panels.IsOpen(bit))
            open |= bit;
    }
    return open;
}

bool GuiScene::DocumentOpen(std::string_view document) const
{
    const std::string ending = std::format("/{}.rml", document);
    return std::ranges::any_of(m_gui->OpenFiles(),
                               [&ending](const Gui::GuiWindowFiles& window)
                               {
                                   return std::ranges::any_of(window.skinFiles, [&ending](const std::string& file)
                                                              { return file.ends_with(ending); });
                               });
}

std::string GuiScene::Keys() const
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

void GuiScene::RecordTheGui(const Render::GuiDrawList& list)
{
    m_guiPoints.push_back(GuiPoint{.frame = m_target.frames.size() - 1,
                                   .events = m_target.frames.back().events.size(),
                                   .drew = !list.Commands().empty(),
                                   .textsBefore = m_target.Texts().size(),
                                   .texts = {},
                                   .art = {}});
    DocumentLedger::Note(list);
    m_guiPoints.back().texts = DecodedGuiTexts(list, m_guiTextures, &m_guiPoints.back().faint);
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        if (command.texture && !IsGuiText(*command.texture))
            m_guiPoints.back().drawnFrom.push_back(*command.texture);
    }
    const auto nameOf = [this](std::optional<Render::TextureSlot> slot)
    {
        if (!slot.has_value())
            return std::string();
        return IsGuiText(*slot) ? NameOfText(*slot) : std::format("art {}", slot->value);
    };
    const std::vector<DrawnVertex> drawn = VerticesOf(list, nameOf);
    m_guiPoints.back().vertices = drawn.size();
    for (const DrawnVertex& vertex : drawn)
    {
        if (!vertex.texture.empty())
        {
            m_guiPoints.back().textColors.push_back(vertex.color);
            m_guiPoints.back().textBlends.push_back(vertex.blend);
        }
    }
    if (!drawn.empty())
    {
        m_guiPoints.back().firstX = std::bit_cast<float>(drawn.front().bits[0]);
        m_guiPoints.back().firstY = std::bit_cast<float>(drawn.front().bits[1]);
    }
    std::uint32_t hash = m_guiPoints.back().vertexHash;
    const auto add = [&hash](std::uint32_t word)
    {
        for (int shift = 0; shift < 32; shift += 8)
            hash = (hash ^ ((word >> shift) & 0xffu)) * 0x01000193u;
    };
    for (const DrawnVertex& vertex : drawn)
    {
        for (const std::uint32_t bits : vertex.bits)
            add(bits);
        for (const std::uint32_t bits : vertex.color)
            add(bits);
        add(static_cast<std::uint32_t>(vertex.blend));
        for (const char letter : vertex.texture)
            add(static_cast<std::uint32_t>(static_cast<unsigned char>(letter)));
        if (m_keepTheArt && vertex.texture.starts_with("art "))
        {
            DrawnVertex art = vertex;
            art.texture.clear();
            m_guiPoints.back().art.push_back(std::move(art));
        }
    }
    m_guiPoints.back().vertexHash = hash;
}

std::size_t GuiScene::TakeOutTheCursor(std::vector<GuiPoint>& points) const
{
    const BarArt art = CursorDocumentsArt();
    const auto isCursorArt = [this, &art](Render::TextureSlot slot)
    {
        const std::optional<std::uint16_t> known = art.SlotOf(m_guiTextures, slot);
        return known.has_value() && std::ranges::find(CursorArtSlots, *known) != CursorArtSlots.end();
    };
    return std::erase_if(points, [&isCursorArt](const GuiPoint& point)
                         { return !point.drawnFrom.empty() && std::ranges::all_of(point.drawnFrom, isCursorArt); });
}

// TextNamed hashes every byte of the text's texture: once for each content, which comparing tells.
const std::string& GuiScene::NameOfText(Render::TextureSlot slot)
{
    NamedText& named = m_textNames[slot.value];
    const auto text = m_guiTextures.Find(slot);
    if (!text.has_value() || named.name.empty() || named.pixels != text->texture.pixels)
    {
        named.name = TextNamed(m_guiTextures, slot);
        named.pixels = text.has_value() ? text->texture.pixels : std::vector<std::uint8_t>{};
    }
    return named.name;
}

// The texts drawn since the last call, the text drawer's and the GUI's (a help's, in a family's documents), in the
// order the frame drew them. The trade's and the shops' say if the GUI's reader left a faint one out.
std::string GuiScene::NewTexts()
{
    std::string texts;
    bool faint = false;
    const auto& all = m_target.Texts();
    const auto guiTextsUpTo = [this, &texts, &faint](std::size_t drawn)
    {
        for (; m_guiTexts < m_guiPoints.size() && m_guiPoints[m_guiTexts].textsBefore <= drawn; ++m_guiTexts)
        {
            faint = faint || m_guiPoints[m_guiTexts].faint;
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
    if (texts.empty())
        return "-";
    return faint ? MarkedAsFaint(std::move(texts)) : texts;
}

void GuiScene::EnableTheChatRooms()
{
    m_online->session.EnableChatRooms(Session::ChatRoomSockets{.make =
                                                                   [this]
                                                               {
                                                                   auto socket = std::make_unique<FakeSocket>();
                                                                   socket->pollsUntilConnected = 1;
                                                                   socket->sentCopy = &m_roomSent.emplace_back();
                                                                   m_roomSeen.push_back(0);
                                                                   return socket;
                                                               },
                                                               .obfuscation = &Network::IdentityObfuscation::Shared(),
                                                               .paddingSeed = 1});
}

std::string GuiScene::TakeTheChatRoomBytes()
{
    std::string bytes;
    for (std::size_t room = 0; room < m_roomSent.size(); ++room)
    {
        const std::vector<std::byte>& sent = m_roomSent[room];
        if (m_roomSeen[room] == sent.size())
            continue;
        bytes += std::format(" room{}:", room);
        for (; m_roomSeen[room] < sent.size(); ++m_roomSeen[room])
            bytes += std::format("{:02x}", static_cast<unsigned>(sent[m_roomSeen[room]]));
    }
    return bytes;
}

std::string GuiScene::SentPackets()
{
    std::string bytes;
    for (const Network::Packet& packet : Sent().packets)
    {
        bytes += " ";
        for (const std::byte byte : packet.Bytes())
            bytes += std::format("{:02x}", static_cast<unsigned>(byte));
    }
    return bytes.empty() ? " -" : bytes;
}

std::vector<std::string> GuiScene::Play(const ScenePress& press, const Probe& probe)
{
    std::vector<std::string> lines;
    MoveTo(press.reference.x, press.reference.y, press.canvas);
    lines.push_back(FrameLine(std::format("{} move", press.note), probe));
    switch (press.gesture)
    {
    case Gesture::Hover:
        lines.push_back(FrameLine(std::format("{} hover", press.note), probe));
        break;
    case Gesture::Left:
    case Gesture::Right:
    {
        const Input::MouseButton button =
            press.gesture == Gesture::Left ? Input::MouseButton::Left : Input::MouseButton::Right;
        Button(button, true);
        lines.push_back(FrameLine(std::format("{} down", press.note), probe));
        Button(button, false);
        lines.push_back(FrameLine(std::format("{} up", press.note), probe));
        break;
    }
    case Gesture::Text:
    {
        Input::InputEvent event{.kind = Input::InputEvent::Kind::Text};
        event.text = press.text;
        Send(event);
        lines.push_back(FrameLine(std::format("{} text", press.note), probe));
        break;
    }
    case Gesture::Wheel:
    {
        Send({.kind = Input::InputEvent::Kind::Wheel, .wheel = press.notches});
        lines.push_back(FrameLine(std::format("{} wheel", press.note), probe));
        break;
    }
    case Gesture::Drag:
    {
        Button(Input::MouseButton::Left, true);
        lines.push_back(FrameLine(std::format("{} down", press.note), probe));
        MoveTo(press.to.x, press.to.y, press.canvas);
        lines.push_back(FrameLine(std::format("{} drag", press.note), probe));
        Button(Input::MouseButton::Left, false);
        lines.push_back(FrameLine(std::format("{} up", press.note), probe));
        break;
    }
    case Gesture::Held:
    {
        Button(Input::MouseButton::Left, true);
        lines.push_back(FrameLine(std::format("{} down", press.note), probe));
        for (std::int32_t frame = 1; frame < press.frames; ++frame)
            lines.push_back(FrameLine(std::format("{} held {}", press.note, frame), probe));
        Button(Input::MouseButton::Left, false);
        lines.push_back(FrameLine(std::format("{} up", press.note), probe));
        break;
    }
    case Gesture::Key:
    case Gesture::CtrlKey:
    {
        const bool ctrl = press.gesture == Gesture::CtrlKey;
        if (ctrl)
            Send({.kind = Input::InputEvent::Kind::KeyDown, .key = Input::Key::CtrlLeft});
        Send({.kind = Input::InputEvent::Kind::KeyDown, .key = press.key});
        lines.push_back(FrameLine(std::format("{} keys", press.note), probe));
        Send({.kind = Input::InputEvent::Kind::KeyUp, .key = press.key});
        if (ctrl)
            Send({.kind = Input::InputEvent::Kind::KeyUp, .key = Input::Key::CtrlLeft});
        lines.push_back(FrameLine(std::format("{} release", press.note), probe));
        break;
    }
    case Gesture::Type:
        ADD_FAILURE() << "the game scene's scripts do not type: " << press.note;
        break;
    }
    return lines;
}

std::vector<std::string> GuiScene::PlayTheScript(std::span<const ScenePress> script, const Probe& probe)
{
    std::vector<std::string> lines;
    for (const ScenePress& press : script)
    {
        for (std::string& line : Play(press, probe))
            lines.push_back(std::move(line));
    }
    return lines;
}

std::vector<std::string> ReplayAgainst(GuiScene& scene, const std::filesystem::path& path,
                                       std::span<const ScenePress> script, const Probe& probe, std::string_view header)
{
    return CompareOrRecord(path, scene.PlayTheScript(script, probe), header);
}
} // namespace Client::Tests

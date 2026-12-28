#include "support/EventScenes.h"

#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Audio/SoundId.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252BestFit.h"
#include "Events/EventWindowView.h"
#include "Crt/CrtRandom.h"
#include "Events/EventChipWindow.h"
#include "Events/EventsState.h"
#include "FrontEnd/SelectionInventory.h"
#include "Input/Key.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/ActorState.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/PoseBuffer.h"
#include "Monsters/NpcNames.h"
#include "Particles/Sprites.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/ModelBatch.h"
#include "Render/PackedColor.h"
#include "Render/Pass3D.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Tables/TablesState.h"
#include "Ui/ChatInput.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/EditView.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/DialogScenes.h"
#include "support/EventMaps.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeModelLibraries.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/PortedOldEdit.h"
#include "support/RecordingSink.h"

#include <cstdint>
#include <cstddef>
#include <glm/ext/vector_float3.hpp>
#include <functional>
#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <format>
#include <optional>
#include <string>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::uint32_t Seed = 0x5eed0b8fu;

// The talk's kinds (0x30) that open the Devil Square and the Blood Castle windows.
constexpr std::uint8_t TalkDevilSquare = 4;
constexpr std::uint8_t TalkBloodCastle = 6;
// The Rena and the stone (14/21, level 0 and 1).
constexpr std::uint16_t Rena = 0x1c15;
constexpr std::uint8_t DarkKnight = 1;
constexpr std::uint8_t MagicGladiator = 3;

std::string Bits(float value)
{
    return std::format("{:08x}", std::bit_cast<std::uint32_t>(value));
}

std::string SerialText(const std::array<std::byte, 0x40>& serial)
{
    std::string text;
    for (const std::byte letter : serial)
    {
        if (letter == std::byte{0})
            break;
        text += std::format("{:02x}", static_cast<unsigned>(letter));
    }
    return text.empty() ? "-" : text;
}

// The part of the state that both a recorded draw and a press's frame tell.
std::string StateText(const Kernel::WorldState& world)
{
    const Kernel::HudState& hud = world.Hud();
    const Ui::GameUiState& ui = world.GameUi();
    const Kernel::MouseState& mouse = world.Mouse();
    const Events::EventsState& events = world.States().events;
    const Ui::OldEdit& edit = world.ChatInput().dialogEdit;
    std::string levels;
    for (const std::array<std::int32_t, 2>& row : events.devilSquareLevels)
        levels += std::format("{}-{},", row[0], row[1]);
    return std::format("npc={},{} inventory={},{} chips={},{} levels={} muto={},{},{} serial={} "
                       "edit={}@{}:{}-{} focus={} list={} click={},{},{} onUi={} font={} colors={:08x},{:08x} box={}",
                       ui.npcWindowX, ui.npcWindowY, hud.inventoryX, hud.inventoryY, world.Panels().field78abb00,
                       world.Panels().field78abb04, levels, events.mutoNumbers[0], events.mutoNumbers[1],
                       events.mutoNumbers[2], SerialText(events.serial), edit.text.Size(), edit.text.Cursor(),
                       edit.text.SelectionBegin(), edit.text.SelectionEnd(), static_cast<int>(world.ChatInput().focus),
                       ui.focusedList, mouse.pendingClick ? 1 : 0, mouse.releasedClick ? 1 : 0, mouse.leftHeld ? 1 : 0,
                       ui.mouseOnUi, static_cast<int>(hud.dcFont), Render::BitsOf(hud.textColors.text),
                       Render::BitsOf(hud.textColors.background), world.Dialogs().current);
}

// What one drawing owns: the rand(), the 2D and the fake letters.
struct Canvas2D
{
    Crt::CrtRandom random{Seed};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer drawer{cache, sprites, log};
    DialogTextTap text{drawer};
};

// A text's bytes as hex, as the drawing's text drawer keeps it.
void Keep(std::vector<std::string>& texts, const std::string& utf8)
{
    if (utf8.empty())
        return;
    std::string hex;
    for (const char letter : Core::EncodeWindows1252Xp(utf8).value_or(std::string("?")))
        hex += std::format("{:02x}", static_cast<std::uint8_t>(letter));
    texts.push_back(std::move(hex));
}

// The EDIT's texts as its drawing draws them, on a batch of its own that leaves the scene's alone.
void KeepTheEdit(std::vector<std::string>& texts, Kernel::WorldState& world, const Ui::EditView& shown,
                 Core::PixelSize screen)
{
    Canvas2D canvas;
    canvas.sprites.Begin(screen);
    Render::Text::FontKind font = shown.dcFont;
    Render::Text::TextColors colors{};
    const Ui::OldWindowDrawContext drawing{
        .sprites = canvas.sprites, .measure = canvas.text, .dcFont = font, .textColors = colors, .arrowHeld = false};
    DrawTheShownEdit(drawing, canvas.text, world.ChatInput().dialogEdit, shown, true);
    texts.insert(texts.end(), canvas.text.drawn.begin(), canvas.text.drawn.end());
}

void KeepTheNpc(std::vector<std::string>& texts, const Events::EventNpcView& view)
{
    for (const Events::EventRowView& row : view.rows)
        Keep(texts, row.text.text);
    Keep(texts, view.title);
    for (const std::string& line : view.story)
        Keep(texts, line);
}

void KeepTheChips(std::vector<std::string>& texts, const Events::EventChipView& view, Kernel::WorldState& world,
                  Core::PixelSize screen)
{
    constexpr std::size_t TypeTexts = 4;
    Keep(texts, view.title);
    if (view.field)
    {
        for (const std::string& line : view.serialTexts)
            Keep(texts, line);
        KeepTheEdit(texts, world, *view.field, screen);
        Keep(texts, view.confirmText);
    }
    else
        Keep(texts, view.buttonText);
    if (view.closeHelp.shown)
        Keep(texts, view.closeHelp.text);
    for (std::size_t line = 0; line < view.texts.size() && line < TypeTexts; ++line)
        Keep(texts, view.texts[line]);
    Keep(texts, view.result);
    Keep(texts, view.result);
    for (std::size_t count = 0; count < view.counts.size(); ++count)
    {
        if (view.texts.size() > TypeTexts + count)
            Keep(texts, view.texts[TypeTexts + count]);
        Keep(texts, view.counts[count]);
    }
}

// Ports that keep a window's texts in the order the ported window drew them.
Events::EventWindowPorts TextsKept(std::vector<std::string>& texts, Kernel::WorldState& world, Core::PixelSize screen)
{
    return {.show = [&texts, &world, screen](Events::EventWindowLayer layer, const Events::EventWindowViews& views)
            {
                if (layer == Events::EventWindowLayer::Chips)
                    KeepTheChips(texts, *views.chips, world, screen);
                else
                    KeepTheNpc(texts, *views.npc);
            }};
}

// The chips' two 3D items (stage 27) over made-up models: where their triangles fall.
std::vector<std::string> ItemsOf(Canvas2D& canvas, Ui::GameHudContext& context, Kernel::WorldState& world,
                                 Core::PixelSize screen)
{
    TriangleModels uiModels;
    Render::ModelBatch models;
    Kernel::PoseBuffer poseCarry;
    Particles::FrameSprites glow;
    Actors::Drawing::ItemSpecialDrawContext special;
    special.sprites = &glow;
    special.random = &canvas.random;
    special.worldClock = context.worldClock;
    Actors::Drawing::ItemDrawContext itemContext;
    itemContext.special = &special;
    itemContext.selections = &world.States().itemRender.selections;
    models.Begin(Render::Pass3D{});
    auto pass = Items::MakeUiItemPass(screen);
    EXPECT_TRUE(pass.HasValue());
    Items::UiItemResources resources{.batch = models,
                                     .models = uiModels,
                                     .poseCarry = poseCarry,
                                     .itemContext = itemContext,
                                     .flushSprites = [&canvas] { canvas.sprites.Restart(); },
                                     .flushModels = [] {},
                                     .pass = pass.HasValue() ? pass.Value() : Items::UiItemPass{}};
    context.uiItems = &resources;
    const auto drawn = Events::DrawTheEventChipItems(context, world.States().events);
    context.uiItems = nullptr;
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    std::vector<std::string> lines;
    const auto vertices = models.Vertices();
    for (std::size_t index = 0; index + 2 < vertices.size(); index += 3)
    {
        const glm::vec3 origin = vertices[index].position;
        lines.push_back(std::format("origin {} {} {}", Bits(origin.x), Bits(origin.y), Bits(origin.z)));
    }
    const glm::vec3 angles = world.Hud().uiItemAngles;
    lines.push_back(std::format("after rand={:08x} angles {} {} {}", canvas.random.State(), Bits(angles.x),
                                Bits(angles.y), Bits(angles.z)));
    return lines;
}
} // namespace

void EventScene::TheWorld()
{
    m_world->States().tables.npcNames = Monsters::NpcNameTableOf(m_data->npcNames);
}

void EventScene::Clear()
{
    Kernel::WorldState& world = *m_world;
    Events::CloseTheSerialEntry(world);
    world.Panels() = Ui::PanelState{};
    world.Dialogs() = Ui::DialogState{};
    world.DialogBox() = Ui::DialogBoxState{};
    world.Cursor().count = 0;
    // The game reaches its windows through the character selection, which leaves the NPC grids empty: a chaos box
    // that only was constructed counts as full and the inventory does not close. A rand() of its own, not the scene's.
    Crt::CrtRandom selection;
    FrontEnd::ClearSelectionInventory(world, world.States().chaosMix, selection);
    world.Inventory().ClearForInventoryReply();
    world.Mouse().pendingClick = false;
    world.Mouse().releasedClick = false;
    world.Mouse().leftHeld = false;
    Events::EventsState& events = world.States().events;
    events.serial = {};
    events.mutoNumbers = {0xffff, 0xffff, 0xffff};
    events.devilSquareLevels = {};
    world.Hud().inventoryX = 0;
    world.Hud().inventoryY = 0;
    world.Hud().textColors = {};
    world.Hud().dcFont = Render::Text::FontKind::Normal;
    world.GameUi().npcWindowX = 0;
    world.GameUi().npcWindowY = 0;
    world.GameUi().focusedList = 0;
    world.GameUi().mouseOnUi = 0;
    world.ChatInput().dialogEdit.draws = 0;
    world.ChatInput().focus = Ui::ChatFocus::Game;
    world.OwnCharacter().zen = 0;
    inputs = {};
}

void EventScene::TheHero(std::uint8_t characterClass, std::uint16_t level)
{
    m_world->Hero().characterClass = characterClass;
    m_world->OwnCharacter().characterClass = characterClass;
    m_world->OwnCharacter().level = level;
}

EventDrawn EventScene::DrawThePiece(Core::PixelSize screen, const Events::EventWindowPorts* ports)
{
    Kernel::WorldState& world = *m_world;
    Canvas2D canvas;
    canvas.sprites.Begin(screen);
    const BatchHandOff entry = EntryOfTheOpenWindow();
    canvas.sprites.SetBlend(entry.blend);
    canvas.sprites.SetColor(entry.color);
    Ui::GameHudContext context = HudContextOf(world, canvas.random, canvas.sound, canvas.sprites, canvas.text);
    context.texts = &*m_data->text;
    context.items = &m_data->items->table;
    context.skills = &*m_data->skills;
    context.worldClock = inputs.worldClock;
    context.mouse = inputs.mouse;
    context.arrowHeld = inputs.arrowHeld;
    EventDrawn drawn;
    const Events::EventWindowPorts texts = TextsKept(canvas.text.drawn, world, screen);
    world.States().events.windowPorts = ports != nullptr ? ports : &texts;
    Ui::IPanel* windows = world.PanelTable().WindowOf(Ui::EventNpcPanel);
    EXPECT_NE(windows, nullptr);
    if (windows == nullptr)
        return drawn;
    {
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        Ui::PanelRegistry panels(world, canvas.random);
        const auto done = windows->Draw(Ui::EventNpcPanel, context, panels);
        EXPECT_TRUE(done.HasValue()) << done.Error();
    }
    world.States().events.windowPorts = nullptr;
    const auto nameOf = [&canvas](std::optional<Render::TextureSlot> slot)
    { return InventoryTextureName(canvas.store, slot); };
    drawn.vertices = VerticesOf(canvas.sprites, nameOf);
    drawn.out = HandOffOf(canvas.sprites);
    std::string kept;
    for (const std::string& text : canvas.text.drawn)
        kept += text + ",";
    drawn.after =
        std::format("rand={:08x} {} texts={}", canvas.random.State(), StateText(world), kept.empty() ? "-" : kept);
    const std::int32_t chips = world.Panels().field78abb00;
    if (chips != 0 && chips != Events::SerialNumberWindow)
    {
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        drawn.items = ItemsOf(canvas, context, world, screen);
    }
    return drawn;
}

namespace
{
// An EventScene held by the function that reads it.
class HeldEventScene : public EventScene
{
public:
    using EventScene::SetUp;
    using EventScene::TearDown;

    // The state on the client's tables.
    void Open(const EventState& state)
    {
        TheWorld();
        state.open(*this);
    }

    // Its window is an NPC's, not the chips'.
    [[nodiscard]] bool OnAnNpcWindow()
    {
        return MutableWorld().Panels().field78abb00 == 0;
    }

private:
    void TestBody() override {}
};

// Each recorded state whose window is of that kind, with `keep` as its ports' show.
void ShowEachState(Core::PixelSize screen, bool npc,
                   const std::function<void(const std::string& state, Events::EventWindowLayer layer,
                                            const Events::EventWindowViews& views)>& keep)
{
    HeldEventScene scene;
    scene.SetUp();
    if (::testing::Test::HasFatalFailure())
        return;
    for (const EventState& state : EventStates())
    {
        scene.Open(state);
        if (scene.OnAnNpcWindow() != npc)
            continue;
        const Events::EventWindowPorts kept{
            .show = [&keep, &state](Events::EventWindowLayer layer, const Events::EventWindowViews& views)
            { keep(state.name, layer, views); }};
        static_cast<void>(scene.DrawThePiece(screen, &kept));
    }
    scene.TearDown();
}
} // namespace

std::vector<EventNpcShown> ShownNpcViews(Core::PixelSize screen)
{
    std::vector<EventNpcShown> shown;
    ShowEachState(
        screen, true,
        [&shown](const std::string& state, Events::EventWindowLayer layer, const Events::EventWindowViews& views)
        { shown.push_back(EventNpcShown{.state = state, .layer = layer, .view = *views.npc}); });
    return shown;
}

std::vector<EventChipShown> ShownChipViews(Core::PixelSize screen)
{
    std::vector<EventChipShown> shown;
    ShowEachState(
        screen, false,
        [&shown](const std::string& state, Events::EventWindowLayer /*layer*/, const Events::EventWindowViews& views)
        { shown.push_back(EventChipShown{.state = state, .view = *views.chips}); });
    return shown;
}

std::string EventProbe(const GuiScene& scene)
{
    return std::format("open={:08x} {}", scene.OpenPanels(), StateText(scene.World()));
}

namespace
{
EventScene& Of(GuiScene& scene)
{
    return dynamic_cast<EventScene&>(scene);
}

// The Devil Square or the Blood Castle window as the talk's answer opens it, for that hero, the mouse at `mouse`.
EventState Npc(std::string name, std::uint8_t talk, std::uint8_t characterClass, std::uint16_t level,
               Ui::Point mouse = {}, std::int32_t onCursor = 0, std::string sameAs = {})
{
    return {.name = std::move(name),
            .open =
                [=](GuiScene& base)
            {
                EventScene& scene = Of(base);
                scene.Clear();
                scene.TheHero(characterClass, level);
                scene.Packet(Packets::NpcTalk(talk));
                scene.MutableWorld().Cursor().count = onCursor;
                scene.inputs.mouse = mouse;
            },
            .sameAs = std::move(sameAs)};
}

// A chips' window as 94 opens it: the window (1 to 5), how many Renas (window 2: stones) the inventory holds and the
// count the server registered.
void OpenTheChips(EventScene& scene, std::uint8_t window, int items, std::uint32_t registered)
{
    scene.Clear();
    scene.TheHero(DarkKnight, 100);
    for (int item = 0; item < items; ++item)
        PutInventoryItem(scene.MutableWorld(), static_cast<std::size_t>(item), Rena, 1, 1, 1, window == 2 ? 1u : 0u);
    scene.Packet(Packets::ChipWindow(static_cast<std::uint8_t>(window - 1), registered, {0xffff, 0xffff, 0xffff}));
}

struct ChipSetup
{
    std::uint8_t window = 1;
    int items = 0;
    std::uint32_t registered = 0;
    Ui::Point mouse{};
    // The left button: pressed, and let go in this frame.
    bool pressed = false;
    bool released = false;
};

EventState Chips(std::string name, ChipSetup setup, std::string sameAs = {})
{
    return {.name = std::move(name),
            .open =
                [setup](GuiScene& base)
            {
                EventScene& scene = Of(base);
                OpenTheChips(scene, setup.window, setup.items, setup.registered);
                Kernel::MouseState& mouse = scene.MutableWorld().Mouse();
                mouse.pendingClick = setup.pressed;
                mouse.leftHeld = setup.pressed && !setup.released;
                mouse.releasedClick = setup.released;
                scene.inputs.mouse = setup.mouse;
            },
            .sameAs = std::move(sameAs)};
}

struct SerialSetup
{
    std::string_view typed{};
    // The EDIT's draws: the caret shows with draws mod 24 below 12.
    std::int32_t draws = 0;
    int left = 0;
    int selected = 0;
    bool arrowHeld = false;
    Ui::Point mouse{};
    bool pressed = false;
    std::string_view result{};
    float clock = 0.0f;
};

void Key(GuiScene& scene, Input::Key key)
{
    static_cast<void>(scene.Play({.gesture = Gesture::Key, .canvas = Render::Canvas::Right, .key = key, .note = {}}));
}

// The serial number entry as 94 opens it, then typed into through the game's own input.
EventState Serial(std::string name, SerialSetup setup, std::string sameAs = {})
{
    return {.name = std::move(name),
            .open =
                [setup](GuiScene& base)
            {
                EventScene& scene = Of(base);
                OpenTheChips(scene, 3, 0, 0);
                // The first draw gives the EDIT the focus.
                scene.Run("open");
                if (!setup.typed.empty())
                    static_cast<void>(scene.Play({.gesture = Gesture::Text,
                                                  .canvas = Render::Canvas::Right,
                                                  .note = {},
                                                  .text = std::string(setup.typed)}));
                for (int press = 0; press < setup.left; ++press)
                    Key(scene, Input::Key::Left);
                if (setup.selected > 0)
                {
                    scene.Keyboard(Input::Key::ShiftLeft, true);
                    for (int press = 0; press < setup.selected; ++press)
                        Key(scene, Input::Key::Left);
                    scene.Keyboard(Input::Key::ShiftLeft, false);
                }
                if (!setup.result.empty())
                {
                    scene.Packet(Packets::SerialResult(setup.result));
                    // The box that result 0 opens.
                    scene.MutableWorld().Dialogs() = Ui::DialogState{};
                    scene.MutableWorld().DialogBox() = Ui::DialogBoxState{};
                }
                scene.MutableWorld().ChatInput().dialogEdit.draws = setup.draws;
                scene.MutableWorld().Mouse().pendingClick = setup.pressed;
                scene.MutableWorld().Mouse().leftHeld = setup.pressed;
                scene.inputs = {.mouse = setup.mouse, .arrowHeld = setup.arrowHeld, .worldClock = setup.clock};
            },
            .sameAs = std::move(sameAs)};
}

void AddTheDevilSquare(std::vector<EventState>& states)
{
    states.push_back(Npc("plaza-caballero", TalkDevilSquare, DarkKnight, 100));
    states.push_back(Npc("plaza-gladiador", TalkDevilSquare, MagicGladiator, 100));
    constexpr std::array<std::string_view, 6> Rows{"1", "2", "3", "4", "5", "6"};
    for (std::size_t row = 0; row < Rows.size(); ++row)
    {
        const Ui::Point mouse{355, 187 + 40 * static_cast<std::int32_t>(row) + 17};
        states.push_back(Npc(std::format("plaza-encima-fila-{}", Rows[row]), TalkDevilSquare, DarkKnight, 100, mouse));
    }
    states.push_back(Npc("a-mano-plaza-fila-1-con-item-en-el-cursor", TalkDevilSquare, DarkKnight, 100, {355, 204}, 1,
                         "plaza-caballero"));
}

void AddTheBloodCastle(std::vector<EventState>& states)
{
    states.push_back(Npc("castillo-nivel-5-cerrados", TalkBloodCastle, DarkKnight, 5));
    states.push_back(Npc("castillo-nivel-15", TalkBloodCastle, DarkKnight, 15));
    states.push_back(Npc("castillo-nivel-80", TalkBloodCastle, DarkKnight, 80, {}, 0, "castillo-nivel-15"));
    states.push_back(Npc("castillo-nivel-270", TalkBloodCastle, DarkKnight, 270));
    states.push_back(Npc("castillo-nivel-400", TalkBloodCastle, DarkKnight, 400));
    states.push_back(Npc("castillo-gladiador-nivel-15", TalkBloodCastle, MagicGladiator, 15));
    states.push_back(Npc("castillo-gladiador-nivel-270", TalkBloodCastle, MagicGladiator, 270));
    states.push_back(Npc("castillo-encima-abierto", TalkBloodCastle, DarkKnight, 15, {355, 185}));
    states.push_back(
        Npc("castillo-encima-cerrado", TalkBloodCastle, DarkKnight, 15, {355, 220}, 0, "castillo-nivel-15"));
}

// The top button free, hovered, held and released. Hovered without a click it looks as free; let go, as held. A Rena
// or stone window with none (`grey`) draws its button pressed as it draws it free.
void AddTheTopButton(std::vector<EventState>& states, const std::string& name, ChipSetup setup, Ui::Point button,
                     bool grey = false)
{
    states.push_back(Chips(name, setup));
    setup.mouse = button;
    states.push_back(Chips(name + "-encima", setup, name));
    setup.pressed = true;
    states.push_back(Chips(name + "-apretado", setup, grey ? name : std::string()));
    setup.released = true;
    states.push_back(Chips("a-mano-" + name + "-soltado", setup, name + "-apretado"));
}

void AddTheChips(std::vector<EventState>& states)
{
    const Ui::Point chip{545, 242};
    const Ui::Point muto{545, 232};
    AddTheTopButton(states, "rena-sin-fichas", {.window = 1}, chip, true);
    AddTheTopButton(states, "rena-3-fichas", {.window = 1, .items = 3, .registered = 5}, chip);
    AddTheTopButton(states, "piedra-sin-fichas", {.window = 2}, chip, true);
    AddTheTopButton(states, "piedra-2-fichas", {.window = 2, .items = 2, .registered = 7}, chip);
    AddTheTopButton(states, "muto", {.window = 4, .items = 1, .registered = 2}, muto);
    AddTheTopButton(states, "tipo-5", {.window = 5, .items = 2, .registered = 4}, chip);
    // No draw reads the three numbers 96 gives.
    states.push_back({.name = "muto-con-numeros",
                      .open =
                          [](GuiScene& base)
                      {
                          EventScene& scene = Of(base);
                          OpenTheChips(scene, 4, 1, 2);
                          scene.Packet(Packets::MutoNumbers({12, 34, 56}));
                      },
                      .sameAs = "muto"});
    states.push_back({.name = "a-mano-rena-sin-titulo",
                      .open = [](GuiScene& base)
                      {
                          EventScene& scene = Of(base);
                          OpenTheChips(scene, 1, 0, 0);
                          // By hand: a NpcName table without NPC 236. The next Clear does not bring it back.
                          scene.MutableWorld().States().tables.npcNames = Monsters::NpcNameTableOf({});
                      }});
    states.push_back(Chips("rena-ayuda-de-cerrar", {.window = 1, .mouse = {487, 407}}));
}

void AddTheSerial(std::vector<EventState>& states)
{
    constexpr std::string_view Letters = "ABC123DEF456";
    const Ui::Point confirm{545, 301};
    states.push_back(Serial("serie-vacia", {}));
    // No caret shows past the last letter: its column falls at the text's width + 4 and the bitmap is that + 3 wide
    // (engine/Render/EditRows.cpp, PlaceCaret).
    states.push_back(Serial("serie-vacia-sin-cursor", {.draws = 12}, "serie-vacia"));
    states.push_back(Serial("serie-12-letras", {.typed = Letters}));
    states.push_back(Serial("serie-13-letras", {.typed = "ABC123DEF456Z"}, "serie-12-letras"));
    states.push_back(Serial("serie-12-sin-cursor", {.typed = Letters, .draws = 12}, "serie-12-letras"));
    states.push_back(Serial("serie-cursor-movido", {.typed = Letters, .left = 5}));
    states.push_back(
        Serial("serie-cursor-movido-sin-cursor", {.typed = Letters, .draws = 12, .left = 5}, "serie-12-letras"));
    states.push_back(Serial("serie-flecha-apretada", {.typed = Letters, .draws = 12, .left = 5, .arrowHeld = true},
                            "serie-cursor-movido"));
    states.push_back(Serial("serie-seleccion", {.typed = Letters, .selected = 4}));
    states.push_back(Serial("serie-confirmar-encima", {.typed = Letters, .mouse = confirm}));
    states.push_back(Serial("serie-confirmar-apretado", {.typed = Letters, .mouse = confirm, .pressed = true}));
    states.push_back(Serial("serie-resultado-gris", {.result = "premio 12", .clock = 100.0f}));
    states.push_back(Serial("serie-resultado-blanco", {.result = "premio 12", .clock = 400.0f}));
}
} // namespace

std::span<const EventState> EventStates()
{
    static const std::vector<EventState> States = []
    {
        std::vector<EventState> states;
        AddTheDevilSquare(states);
        AddTheBloodCastle(states);
        AddTheChips(states);
        AddTheSerial(states);
        return states;
    }();
    return States;
}
} // namespace Client::Tests

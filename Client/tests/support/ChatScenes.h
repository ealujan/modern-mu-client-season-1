#pragma once

#include "Audio/SoundId.h"
#include "Core/ILogSink.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WorldState.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Session/SessionContexts.h"
#include "Social/DuelView.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/MessageArea.h"
#include "Ui/Widget.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GuiParity.h"
#include "support/RecordingSink.h"
#include "support/WindowPanels.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The chat's scenes (interface step 6, family 5, chat Task 1): the chat log, the chat input, the message area and the
// centred notices in the states of data/chat/ and data/messages/, drawn by the ported code at their points of the
// frame, with the game's own texts and fake letters, so that a text is a textured quad named by its pixels.
//
// The log and the input are drawn by the HUD's own frame (Hud::DrawTheHud), read at the seams the frame has:
// - the log's "in" is the batch at the duel score's port (stage 14, the last port before the log, with the slides and
//   the battle clock, which draw nothing in these worlds, between). It holds while the Slide.bmd banner is idle: with a
//   banner showing (stage 15 draws), the log starts from the banner's out (opaque, no alpha test);
// - the log's "out" and its "after" are what Chat::DrawTheChatLog leaves when it is drawn alone from that "in" (the
//   batch, the DC's font and colours and the rand() as the frame had them at the port). The first window's turn (stage
//   18) comes right after the log, but it writes white, opaque and the text colour 0xffff8080 before any seam can see,
//   so the frame's seam there is only used to check that the log alone draws the same quads and writes the same;
// - the input's "in" is what stage 21 (the Crywolf interface, which starts with the normal blend) leaves of the batch
//   the bar's background leaves (stage 20): no seam sits between stage 21 and the input, so it is derived by running
//   stage 21 on that batch (TheCrywolfInterfaceLeaves);
// - its "out" is the batch when the experience's fill asks the bar for its zone (stage 23, the next ported piece).
// What the frame drew up to the log is the log and what it drew from the end of stage 21 to stage 23 is the input. The
// messages are drawn by Chat::DrawTheMessages in the game, the login and the selection.
namespace Client::Tests
{
// Windows-1252 bytes of the accented names and texts, as the packets bring them.
inline constexpr std::string_view ChatNandu = "\xD1"
                                              "and\xFA";
inline constexpr std::string_view ChatMana = "Man\xE1";
inline constexpr std::string_view ChatQuestion = "\xBF"
                                                 "Vamos a Devias ma\xF1"
                                                 "ana?";

inline constexpr std::array<Core::PixelSize, 2> ChatScreens{{{1024, 768}, {1920, 1080}}};

enum class ChatPiece : std::uint8_t
{
    // The chat log (stage 17), from the frame's start to the first window's turn.
    Log,
    // The chat input (stage 22), from the end of the Crywolf interface to the experience's fill.
    Input,
    // The message area and the centred notices (Chat::DrawTheMessages).
    Messages,
};

enum class ChatWhere : std::uint8_t
{
    Game,
    Login,
    Selection,
};

// The scenes' text drawer: it gives every call to the drawer it holds and notes the bytes of each text drawn, in the
// order of the draws (an empty text too: the boxed ones draw their background alone).
class NotingText final : public Render::Frame::ITextDrawer
{
public:
    explicit NotingText(Render::Frame::ITextDrawer& inner) : m_inner(inner) {}

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        return m_inner.Measure(font, text);
    }
    [[nodiscard]] float LetterGrowth(Render::Text::FontKind font) const override
    {
        return m_inner.LetterGrowth(font);
    }
    void Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        m_drawn.emplace_back(text);
        m_inner.Draw(x, y, text, style);
    }
    void DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        m_drawn.emplace_back(text);
        m_inner.DrawClippedAtLeft(x, y, text, style);
    }
    void DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                     int columns) override
    {
        m_drawn.emplace_back(text);
        m_inner.DrawColumns(x, y, text, style, firstColumn, columns);
    }
    void DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                             int firstColumn, int columns) override
    {
        m_drawn.emplace_back(text);
        m_inner.DrawColumnsAtPixels(pixelX, pixelY, text, style, firstColumn, columns);
    }
    void DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                   const Render::Text::BoxShape& box, bool clampY) override
    {
        m_drawn.emplace_back(text);
        m_inner.DrawBoxed(x, y, text, style, box, clampY);
    }

    // The texts drawn so far, as the bytes the game gave (Windows-1252 for the server's, UTF-8 for the typed).
    [[nodiscard]] const std::vector<std::string>& Drawn() const
    {
        return m_drawn;
    }

private:
    Render::Frame::ITextDrawer& m_inner;
    std::vector<std::string> m_drawn;
};

// A HUD frame's world and its 2D with the text as pixels, fresh for each state.
class ChatScene
{
public:
    static constexpr std::uint32_t Seed = 0x2468ace1u;

    ChatScene(const Tables::GameData& tables, Core::PixelSize size);

    Core::PixelSize screen;
    Kernel::WorldState world;
    Crt::CrtRandom random{Seed};
    WindowPanels windowPanels{world, random};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer drawer{cache, sprites, log};
    NotingText text{drawer};
    const Tables::GameData& data;
    // The game's mouse in the drawn canvas's units, and the left button.
    Ui::Point mouse{-100, -100};
    bool leftDown = false;

    [[nodiscard]] Ui::GameHudContext Context();
};

// A state: its name, what it sets on the world, where the mouse is (in the drawn canvas's units) and whether the left
// button is down.
struct ChatState
{
    std::string_view name;
    ChatPiece piece = ChatPiece::Log;
    ChatWhere where = ChatWhere::Game;
    void (*setUp)(Kernel::WorldState& world) = nullptr;
    Ui::Point mouse{-100, -100};
    bool leftDown = false;
    // The state this one must draw exactly as (a press or a hover the code takes no notice of: the name says which), if
    // any. Every other state draws what no other does (lesson 13).
    std::string_view sameAs{};
};

[[nodiscard]] std::span<const ChatState> ChatStates();
[[nodiscard]] std::span<const ChatState> MessageStates();

// What a state's drawing gave and left: its vertices as the documents must give them, the batch's state it left, and
// what the frame writes besides.
struct DrawnChat
{
    // The vertices, and in `handOff` what the batch holds when the next ported piece starts ("out").
    RecordedCase drawn;
    // What the batch holds when the piece starts ("in"); none for the messages, which set their own state first.
    std::optional<BatchHandOff> in;
    // The line of what the draw wrote, read when the next ported piece starts: the rand(), the DC's font and colors,
    // 0x77f31b8 and 0x77f31bc, the blink counters, the log's frame and the rows' widths, and the bytes (hex) of each
    // text the piece drew, in draw order.
    std::string after;
};

// `state` drawn by the ported code on `screen`. `prepare`, if any, runs on the scene once the state is set up and
// before its frame (the views' tests install the chat's ports there).
[[nodiscard]] DrawnChat DrawnChatState(const ChatState& state, Core::PixelSize screen, const Tables::GameData& data,
                                       const std::function<void(ChatScene&)>& prepare = {});

// A message area's script on a scene without the front end's own frames (which need the loaded world's models): a
// text, a chat line, an error and two notices arriving, the clocks running out (StepTheMessageClocks), the blinks and
// the hover swap. A line for each frame, and the batch's state each left.
[[nodiscard]] std::vector<std::string> MessagesScript(ChatWhere where, Core::PixelSize screen,
                                                      const Tables::GameData& data, std::vector<std::string>& handOffs);

// The name of what a slot draws: the art's file of the HUD's sets, or a text by its pixels.
[[nodiscard]] std::string ChatTextureName(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot);

// The world as a script stretch leaves it: the log, the input and the messages as the game enters, with the log's
// corner as the step puts it (-10, 0x65).
void AsTheGameEnters(Kernel::WorldState& world);

// The server's packets that bring the chat: C1 00 (another's chat), C1 02 (a whisper) and C1 0D (a notice of `type`).
// The texts are Windows-1252 bytes, as the wire has them.
[[nodiscard]] std::vector<std::byte> ChatPacket(std::uint8_t opcode, std::string_view name, std::string_view text);
[[nodiscard]] std::vector<std::byte> NoticePacket(std::uint8_t type, std::string_view text);

// A letter of 6 columns and 13 rows, whatever the font: what the scenes' tests measure the chat with.
class SixColumnMeasure final : public Render::Text::ITextMeasure
{
public:
    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind /*font*/,
                                                   std::string_view text) const override
    {
        return {static_cast<int>(text.size()) * 6, 13};
    }
};

// A batch's state as a line of handoff.txt: the color's four channels (the bits), the blend, the alpha test and the
// texture switch.
[[nodiscard]] std::string HandOffText(const BatchHandOff& handOff);

// What a state's frame holds at a seam of the HUD's frame: the batch, how many vertices and texts were drawn, and the
// line of what the frame had written.
struct Moment
{
    Render::SpriteBatch batch;
    Render::Text::TextColors colors{};
    Render::Text::FontKind font = Render::Text::FontKind::Normal;
    std::uint32_t rand = 0;
};

struct HudSeam
{
    bool seen = false;
    // The frame's batch, text colours, font and rand() at the seam, for the seams a piece is drawn again from.
    std::optional<Moment> moment;
    std::size_t vertices = 0;
    std::size_t texts = 0;
    BatchHandOff handOff{};
    std::string after;
};

// The seams of a HUD frame (see the top of this file), in the order the frame reaches them.
struct HudSeams
{
    HudSeam logIn;
    HudSeam logOut;
    HudSeam barBackground;
    HudSeam inputOut;
};

// What stage 21 (Events::Crywolf::DrawTheCrywolfInterface) leaves of `before` in `state`'s world: the input's "in".
[[nodiscard]] BatchHandOff TheCrywolfInterfaceLeaves(const ChatState& state, Core::PixelSize screen,
                                                     const Tables::GameData& data, const Render::SpriteBatch& before);

// Stands in the first window's turn of the HUD's frame (stage 18) in `world`'s panel table: it calls `seen` with the
// batch and gives the turn to the panel that was there, and puts it back when it goes.
class WindowsSeam final : public Ui::IPanel
{
public:
    WindowsSeam(Kernel::WorldState& world, std::function<void(Ui::GameHudContext&)> seen);
    WindowsSeam(const WindowsSeam&) = delete;
    WindowsSeam& operator=(const WindowsSeam&) = delete;
    WindowsSeam(WindowsSeam&&) = delete;
    WindowsSeam& operator=(WindowsSeam&&) = delete;
    ~WindowsSeam() override;

    [[nodiscard]] Core::Expected<void, std::string> Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                         Ui::PanelRegistry& panels) override;

private:
    Kernel::WorldState& m_world;
    Ui::IPanel* m_inner;
    std::function<void(Ui::GameHudContext&)> m_seen;
};

// Wraps the duel score's port (stage 14 of the HUD's frame, called even with no duel on) in `world`: it calls `seen`
// with the batch and then the port that was there, and puts it back when it goes.
class DuelSeam
{
public:
    DuelSeam(Kernel::WorldState& world, std::function<void()> seen);
    DuelSeam(const DuelSeam&) = delete;
    DuelSeam& operator=(const DuelSeam&) = delete;
    DuelSeam(DuelSeam&&) = delete;
    DuelSeam& operator=(DuelSeam&&) = delete;
    ~DuelSeam();

private:
    Kernel::WorldState& m_world;
    std::function<void(Social::DuelLayer, const Social::DuelView&)> m_inner;
};
} // namespace Client::Tests

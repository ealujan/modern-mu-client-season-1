#pragma once

#include "Audio/SoundId.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Hud/BarView.h"
#include "Kernel/WorldState.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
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
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The chat's scenes (interface step 6, family 5, chat Task 1): the chat log, the chat input, the message area and the
// centred notices in the states of data/chat/ and data/messages/, drawn by the ported code at their points of the
// frame, with the game's own texts and fake letters, so that a text is a textured quad named by its pixels.
//
// The log and the input are drawn by the HUD's own frame (Hud::DrawTheHud), cut where the bar's background is shown
// (stage 20): what the frame drew before it is the log (stages 1 to 19 draw nothing else in these worlds) and what it
// drew between that and the bar's meters is the input (stages 21 to 24). The batch's state at each cut is the one the
// next ported piece gets. The messages are drawn by Chat::DrawTheMessages in the game, the login and the selection.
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
    // The chat log (stage 17), cut at the bar's background.
    Log,
    // The chat input (stage 22), cut between the bar's background and its meters.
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
    Render::Frame::TextCacheDrawer text{cache, sprites, log};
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
};

[[nodiscard]] std::span<const ChatState> ChatStates();
[[nodiscard]] std::span<const ChatState> MessageStates();

// What a state's drawing gave and left: its vertices as the documents must give them, the batch's state it left, and
// what the frame writes besides.
struct DrawnChat
{
    RecordedCase drawn;
    // The line of what the draw wrote: the rand(), the DC's font and colors, 0x77f31b8 and 0x77f31bc, the blink
    // counters, the log's frame and the rows' widths.
    std::string after;
};

// `state` drawn by the ported code on `screen`.
[[nodiscard]] DrawnChat DrawnChatState(const ChatState& state, Core::PixelSize screen, const Tables::GameData& data);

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

// The server's packets that bring the chat: C1 00 (another's chat), C1 02 (a whisper), C1 0D (a notice of `type`) and
// the F3 30 whose last byte is the chat window (the high nibble times 3 the log's lines, the low one tenths of its
// transparency). The texts are Windows-1252 bytes, as the wire has them.
[[nodiscard]] std::vector<std::byte> ChatPacket(std::uint8_t opcode, std::string_view name, std::string_view text);
[[nodiscard]] std::vector<std::byte> NoticePacket(std::uint8_t type, std::string_view text);
[[nodiscard]] std::vector<std::byte> OptionsPacket(std::uint8_t chatWindow);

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

// What the HUD handed the bar's documents, for each layer shown: the vertices drawn before it and the batch's state.
struct HudCut
{
    Hud::BarLayer layer = Hud::BarLayer::Fondo;
    std::size_t vertices = 0;
    BatchHandOff handOff{};
};
} // namespace Client::Tests

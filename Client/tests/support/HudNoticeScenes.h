#pragma once

#include "PersonalShop/ShopSignsView.h"
#include "Audio/SoundId.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Chat/BubblesView.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Hud/HeroNoticesView.h"
#include "Kernel/GameProjection.h"
#include "Kernel/WorldState.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/SlidesView.h"
#include "Ui/TooltipView.h"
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
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The HUD's notices and what is drawn over the heads (interface step 6, family 5, chat Task 2): the status icons, the
// hero's warnings, the macro time and the Slide.bmd banner (the notices), and the chat bubbles and personal shop signs
// (the heads), in the states of data/hud-notices/ and data/heads/, played in the HUD's own frame (Hud::DrawTheHud) with
// the game's own texts and fake letters, so that a text is a textured quad named by its pixels. The notices and the
// banner are drawn by season1's documents (chat Task 9): without them the frame draws only the status help's box, and
// the recorded quads of their states are what the documents must draw. So are the bubbles' and the signs' (chat
// Task 11).
//
// The frame is cut where it gives something away without a source change, as the bar's documents are (Task 1): the
// party's life bars (stage 3, PartyPorts::show), the duel's score (stage 14, DuelPorts::show) and the bar's background
// (stage 20, BarPorts::show). So:
// - the status icons, the warnings, the macro time, the bubbles and the signs (stages 6 to 13) are what the frame drew
//   between the first two cuts; a state wakes one piece and leaves the others idle (an idle piece draws nothing and
//   leaves nothing in the batch but the white that stage 11 sets);
// - the banner (stage 15) is what the frame drew between the second and the third;
// - the hand-offs are read where the piece starts and where the next one does (lesson 17, rulings R5 and R11):
//   * "in" of the icons, the warnings and the macro (stages 6 to 10) is the batch at the party's cut (stage 3, after
//   the
//     party's own show); stages 4 and 5 leave it as it is (no switch holders, an empty health bar queue);
//   * "in" of the bubbles and the signs (stages 12 and 13) is the batch at the duel's cut of a frame with the heads
//   idle
//     (the batch after stages 6 to 11); an idle stage 12 or 13 leaves the batch as it finds it (a test runs both);
//   * "out" of those two is the batch at the duel's cut (stage 14) of the state's own frame; the other of the two
//     stages is idle in a state, so it is the "in" of stage 13 for a bubble and the "out" of stage 12 for a sign;
//   * "in" of the banner (stage 15) is the batch at the duel's cut, and its "out" is the batch of the real frame where
//     the chat log's first port is asked (stage 17): stage 16 draws nothing in these states and the log's fill does
//     not touch the batch. What the banner leaves in the DC is what FillTheSlides gives on copies taken at the duel's
//     cut, because the log's fill writes the DC before any seam;
//   * "out" of the macro is read at the duel's cut too: stage 11 sets the colour white before the event object, so the
//     colour the next piece gets is white whatever the macro leaves, and the blend, the alpha test and the texture
//     survive the idle stages 11 to 13.
// - what a piece leaves in the DC (the font, the text colours) and in the measure and the durability flag
//   (0x77f31b8, 0x77f31bc, 0x77f3b66) is read at those cuts too, because stage 20 resets them: the after line has
//   duel[...] for stages 6 to 13 and banner[...] for stage 15.
namespace Client::Tests
{
// Windows-1252 bytes of the accented names and texts, as the packets bring them.
inline constexpr std::string_view HudNandu = "\xD1"
                                             "and\xFA";
inline constexpr std::string_view HudQuestion = "\xBF"
                                                "Vamos a Devias ma\xF1"
                                                "ana?";

inline constexpr std::array<Core::PixelSize, 2> HudScreens{{{1024, 768}, {1920, 1080}}};

enum class HudLayer : std::uint8_t
{
    // The eight status icons (stage 6).
    Icons,
    // The status help's box, drawn right after the icon it belongs to (Tooltips::PutTheTooltip).
    StatusHelp,
    // The arrows and the bolts, the helper and the summon, and the durability warnings (stages 7 to 9).
    Warnings,
    // The macro brake's text and bar (stage 10).
    Macro,
    // The Slide.bmd banner (stage 15).
    Banner,
    // The chat bubbles (stage 12).
    Bubbles,
    // The personal shop signs (stage 13).
    Signs,
};

[[nodiscard]] std::string_view NameOfHudLayer(HudLayer layer);

// A text the frame drew, in draw order, as the text drawer was asked for it: the mode (D draw, C clipped at the left, K
// columns, P columns at pixels, B boxed), the font and the bytes in hex (R5: the fake letters only know a text's
// length).
class TextTap final : public Render::Frame::ITextDrawer
{
public:
    explicit TextTap(Render::Frame::ITextDrawer& inner) : m_inner(inner) {}

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override;
    void Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override;
    void DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override;
    void DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                     int columns) override;
    void DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                             int firstColumn, int columns) override;
    void DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                   const Render::Text::BoxShape& box, bool clampY) override;

    // Notes a text a document draws in the batch's place, as if this had drawn it: mode D or C.
    void Note(char mode, Render::Text::FontKind font, std::string_view text);

    // The texts drawn since the last call, as "D:6e..;B:.." and so on, and forgets them.
    [[nodiscard]] std::string Take();

private:
    Render::Frame::ITextDrawer& m_inner;
    std::vector<std::string> m_drawn;
};

// What a state's setUp is given: the world it fills with the game's own openers where they can be called, and what
// they measure with. On a real scene (the hand-off test) `projection` is null: the camera gives the places.
struct HudWorld
{
    Kernel::WorldState& world;
    Crt::CrtRandom& random;
    const Tables::GameData& data;
    Core::Log& log;
    const Render::Text::ITextMeasure& measure;
    Core::PixelSize screen;
    Kernel::GameProjection* projection;
};

// A HUD frame's world and its 2D with the text as pixels, fresh for each state.
class HudScene
{
public:
    static constexpr std::uint32_t Seed = 0x1357fdb9u;

    HudScene(const Tables::GameData& tables, Core::PixelSize size);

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
    TextTap tap{text};
    const Tables::GameData& data;
    // The world pass's projection, which the bubbles and the signs read: a flat one, with the eye on the plane, so that
    // an actor at (x, y) lands at the center minus x and plus y in screen pixels (PlaceTheActor).
    Kernel::GameProjection projection{};
    // The game's mouse in the drawn canvas's units.
    Ui::Point mouse{-100, -100};
    // The notices' and the banner's documents: by default they only note in `tap` the texts their documents draw
    // (NoteTheNoticeTexts, NoteTheSlideTexts), so that a frame's line holds them. The bubbles' and the signs' ports, in
    // `world` and here in shopSigns, note theirs the same way (NoteTheBubbleTexts, NoteTheSignTexts).
    Hud::HeroNoticesPorts heroNotices{};
    Ui::SlidesPorts slides{};
    // The signs' document: by default it only notes their texts. The bubbles' is the runtime's (chat.bubblePorts).
    PersonalShop::ShopSignsPorts shopSigns{};
    // The status help's box: by default it only notes its texts (NoteTheTooltipTexts) and takes the box.
    Ui::TooltipPorts tooltips{};

    [[nodiscard]] Ui::GameHudContext Context();
    // What a state's setUp is given for this scene.
    [[nodiscard]] HudWorld AsWorld();
};

// Where the mouse is for a frame, in the drawn canvas's units, read from the world as the earlier frames left it (a
// bubble's box, a queue's band), so that every point comes from the code's own edges at that size.
using HudAim = std::function<Ui::Point(const HudWorld&)>;

struct HudState
{
    std::string name;
    HudLayer layer = HudLayer::Icons;
    std::function<void(HudWorld&)> setUp;
    // For a state of the heads: what the frame with them idle also has, whose batch is the state's "in".
    std::function<void(HudWorld&)> idle{};
    // Frames drawn before the recorded one, each with the mouse of `warmAims` at its index (away past the end).
    int warm = 0;
    std::vector<HudAim> warmAims{};
    // The mouse of the recorded frame; away without it.
    HudAim aim{};
    // Called before every frame of the state, the recorded one last (`frame` is its index): what the state changes
    // while it plays (a second queued text, the blink of the message area).
    std::function<void(HudWorld&, int)> each{};
    // The state opens a window (the party's, the commands'), so the frame draws more after the banner than the HUD's
    // own pieces.
    bool windows = false;
    // The interface size, in percent.
    int percent = 100;
    // The state it must differ from, by name (lesson 13); empty for none. The test asserts the difference.
    std::string twin{};
    // The state it draws exactly as (the code gives both the same quads and the same after line, which the test
    // asserts), by name; `sameOnlyAtWidth` limits either declaration to a screen width (0 for both; at the other the
    // quads must differ). A pair of states that draws the same quads without being declared fails the test (lesson
    // 13).
    std::string sameAs{};
    int sameOnlyAtWidth = 0;
    // The state it draws the same quads as while its after line differs (a text of other letters the fake letters draw
    // alike, or a flag only the probe shows), by name; asserted both ways.
    std::string sameQuadsAs{};
    // For a status help: the icon (0 to 7) whose box the state shows.
    std::size_t iconIndex = 0;
};

[[nodiscard]] std::span<const HudState> HudNoticeStates();
[[nodiscard]] std::span<const HudState> HeadStates();

inline constexpr Ui::Point HudAway{-100, -100};

// The handed-over batch of the cuts, and what the frame wrote besides its quads.
struct DrawnHud
{
    // The layer's vertices and the batch after it ("out").
    RecordedCase drawn;
    // The batch the group gets ("in"); for the banner, the batch at the duel's cut.
    BatchHandOff in{};
    // What the frame drew before the first cut and after the third, which a state must leave empty.
    std::size_t strayBefore = 0;
    std::size_t strayAfter = 0;
    // The line of what the draw wrote: the rand(), the DC's font and colors, 0x77f31b8 and 0x77f31bc, the durability's
    // flags, the tooltip's lines, the bubbles' and signs' boxes, the slide queues, and every text drawn in hex.
    std::string after;
    // What the frame left in the DC, the measure and the durability flag at the duel's cut, and what the banner leaves
    // in the DC (the same text as the after line has).
    std::string duelLeaves;
    std::string bannerLeaves;
};

// What a test does to each scene of a state before its first frame: it installs its ports.
using HudPrepare = std::function<void(HudScene&)>;

// `state` drawn on `screen`, by the ported code unless `prepare` installs ports.
[[nodiscard]] DrawnHud DrawnHudState(const HudState& state, Core::PixelSize screen, const Tables::GameData& data,
                                     const HudPrepare& prepare = {});

// A scene as a state starts: the hero with life and mana, the chat log outside its window, the flat projection. A
// script (the presses' harness) calls it once, then plays frames with `DrawTheHudFrame`.
void StartTheHudScene(HudScene& scene);

// One frame of the HUD on `scene` with its mouse (the batch begins first) and what it left, as the after line records
// it: the rand(), the DC, the probe, the tooltip and the texts of this frame in hex.
[[nodiscard]] std::string DrawTheHudFrame(HudScene& scene);

// The probe of a world as the frame leaves it, for the presses and the after line.
[[nodiscard]] std::string HudProbeOf(Kernel::WorldState& world, Core::PixelSize screen);

// The name of what a slot draws: the art's file of the HUD's sets, or a text by its pixels.
[[nodiscard]] std::string HudTextureName(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot);

// A scene in Lorencia where `talkers` characters, each in view, say a two-line message over their heads and `signs`
// of them have a personal shop sign: what Task 2 measures the crowd with at 1920 x 1080 (and any other size).
// The scene is filled through Chat::AddChatBubble and Social::AddShopTitle, the openers of 0x557170 and 0x4511f0.
// A frame of its HUD is `DrawTheCrowd`.
[[nodiscard]] std::unique_ptr<HudScene> CrowdScene(int talkers, int signs, const Tables::GameData& data,
                                                   Core::PixelSize screen);

// One frame of the crowd's HUD into `scene`'s own batch (it begins it first).
void DrawTheCrowd(HudScene& scene);

// Moves every head of CrowdScene by a reference unit of 1920 x 1080 (3 pixels), one way on even `frame`s and back on
// odd ones: what a frame finds while the hero walks, with every bubble and sign at another pixel.
void StepTheCrowd(HudScene& scene, int frame);

// A scene of the crowd drawn into another batch and text drawer: the frames the backends measure. `into` has Begin
// called; the texts go to `text`.
void DrawTheCrowdInto(HudScene& scene, Render::SpriteBatch& into, Render::Frame::ITextDrawer& text);

// A character of the world at a pixel of the screen, as the flat projection places it (an actor at (x, y) lands at the
// center minus x and plus y): alive, in view, a player without a guild, with `name` (Windows-1252 bytes).
void MakeAHudTalker(HudWorld& world, std::size_t slot, std::string_view name, int pixelX, int pixelY);

// The texts the documents draw of a notices' layer and of the banner, noted in `tap` in draw order as the ported
// drawing drew them: Windows-1252 bytes.
void NoteTheNoticeTexts(TextTap& tap, Hud::HeroNoticeLayer layer, const Hud::HeroNoticesView& view);
void NoteTheSlideTexts(TextTap& tap, const Ui::SlidesView& view);
// The same for the bubbles' and the signs' boxes (mode B).
void NoteTheBubbleTexts(TextTap& tap, const Chat::BubblesView& view);
void NoteTheSignTexts(TextTap& tap, const PersonalShop::ShopSignsView& view);
// The same for a tooltip's box (mode K, as 0x5af090 drew its lines).
void NoteTheTooltipTexts(TextTap& tap, const Ui::TooltipView& view);

// What the HUD's cuts saw: the batch at the party's life bars and at the duel's score, once per frame, what the frame
// had left in its DC and flags at the duel's cut, what the banner leaves in the DC, and the batch where the chat log
// starts (the banner's "out").
struct HudCuts
{
    std::optional<std::size_t> partyVertices;
    std::optional<std::size_t> duelVertices;
    std::optional<std::size_t> barVertices;
    BatchHandOff partyHandOff{};
    BatchHandOff duelHandOff{};
    std::string duelLeaves;
    std::optional<std::string> bannerLeaves;
    std::optional<BatchHandOff> logHandOff;
};

// The batch at the duel's cut of a frame with nothing over the heads and no notice but what `also` sets up: what
// stage 12 starts from.
[[nodiscard]] BatchHandOff HandOffOfTheIdleHeads(Core::PixelSize screen, const Tables::GameData& data,
                                                 const std::function<void(HudWorld&)>& also = {});

// The size of the slice of a layer, for the asserts of the test.
[[nodiscard]] std::size_t VerticesOfLayer(const DrawnHud& drawn);
} // namespace Client::Tests

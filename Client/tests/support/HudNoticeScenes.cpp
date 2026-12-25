#include "support/HudNoticeScenes.h"
#include "PersonalShop/ShopSignsView.h"
#include "Chat/BubblesView.h"
#include "Chat/ChatViews.h"

#include "Chat/ChatBubbles.h"
#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Hud/GameHud.h"
#include "Hud/HeroNoticesView.h"
#include "Hud/ModuleStates.h"
#include "Kernel/ActorState.h"
#include "Kernel/GameProjection.h"
#include "Kernel/HudState.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/PersonalShopState.h"
#include "Core/Windows1252BestFit.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Party/PartyView.h"
#include "PersonalShop/ShopSigns.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Social/DuelView.h"
#include "Social/PersonalShopTitles.h"
#include "Social/SocialState.h"
#include "Tables/GameData.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/TooltipView.h"
#include "Ui/GameHudContext.h"
#include "Ui/SlideBanner.h"
#include "Ui/SlidesView.h"
#include "Ui/UiCanvas.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/OriginalBarZones.h"
#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
std::string_view NameOfHudLayer(HudLayer layer)
{
    switch (layer)
    {
    case HudLayer::Icons:
        return "icons";
    case HudLayer::StatusHelp:
        return "status-help";
    case HudLayer::Warnings:
        return "warnings";
    case HudLayer::Macro:
        return "macro";
    case HudLayer::Banner:
        return "banner";
    case HudLayer::Bubbles:
        return "bubbles";
    case HudLayer::Signs:
        return "signs";
    }
    return "?";
}

namespace
{
std::string HexOf(std::string_view bytes)
{
    std::string hex;
    for (const char letter : bytes)
        hex += std::format("{:02x}", static_cast<std::uint8_t>(letter));
    return hex;
}
} // namespace

Render::Text::TextExtent TextTap::Measure(Render::Text::FontKind font, std::string_view text) const
{
    return m_inner.Measure(font, text);
}

void TextTap::Note(char mode, Render::Text::FontKind font, std::string_view text)
{
    m_drawn.push_back(std::format("{}{}:{}", mode, static_cast<int>(font), HexOf(text)));
}

void TextTap::Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style)
{
    Note('D', style.font, text);
    m_inner.Draw(x, y, text, style);
}

void TextTap::DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style)
{
    Note('C', style.font, text);
    m_inner.DrawClippedAtLeft(x, y, text, style);
}

void TextTap::DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                          int columns)
{
    Note('K', style.font, text);
    m_inner.DrawColumns(x, y, text, style, firstColumn, columns);
}

void TextTap::DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                                  int firstColumn, int columns)
{
    Note('P', style.font, text);
    m_inner.DrawColumnsAtPixels(pixelX, pixelY, text, style, firstColumn, columns);
}

void TextTap::DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                        const Render::Text::BoxShape& box, bool clampY)
{
    Note('B', style.font, text);
    m_inner.DrawBoxed(x, y, text, style, box, clampY);
}

std::string TextTap::Take()
{
    std::string joined;
    for (const std::string& one : m_drawn)
    {
        if (!joined.empty())
            joined += ';';
        joined += one;
    }
    m_drawn.clear();
    return joined;
}

void NoteTheNoticeTexts(TextTap& tap, Hud::HeroNoticeLayer layer, const Hud::HeroNoticesView& view)
{
    const auto note = [&tap](const std::string& utf8)
    {
        if (!utf8.empty())
            tap.Note('D', Render::Text::FontKind::Normal, Core::EncodeWindows1252Xp(utf8).value_or(std::string()));
    };
    if (layer == Hud::HeroNoticeLayer::Macro)
    {
        if (view.macro.shown)
            note("Macro Time");
        return;
    }
    if (layer != Hud::HeroNoticeLayer::Warnings)
        return;
    for (const Hud::AmmoView& ammo : view.ammo)
        note(ammo.text);
    for (const Hud::PetGaugeView* pet : {&view.helper, &view.summon})
    {
        if (pet->shown)
            note(pet->text);
    }
    if (!view.durability.shown)
        return;
    for (const Hud::DurabilityRowView& row : view.durability.rows)
        note(row.text);
}

void NoteTheSlideTexts(TextTap& tap, const Ui::SlidesView& view)
{
    for (const Ui::SlideQueueView& queue : view.queues)
    {
        if (queue.textShown)
        {
            tap.Note('C', queue.bold ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal,
                     Core::EncodeWindows1252Xp(queue.text).value_or(std::string()));
        }
    }
}

void NoteTheBubbleTexts(TextTap& tap, const Chat::BubblesView& view)
{
    const auto note = [&tap](Render::Text::FontKind font, const std::string& text)
    { tap.Note('B', font, Core::EncodeWindows1252Xp(text).value_or(std::string())); };
    for (const Chat::BubbleView& bubble : view.bubbles)
    {
        if (bubble.shop)
        {
            note(Render::Text::FontKind::Bold, bubble.shop->header);
            note(Render::Text::FontKind::Bold, bubble.shop->title);
        }
        for (const Chat::BubbleLineView& line : bubble.lines)
            note(Render::Text::FontKind::Normal, line.text);
    }
}

void NoteTheSignTexts(TextTap& tap, const PersonalShop::ShopSignsView& view)
{
    for (const PersonalShop::ShopSignView& sign : view.signs)
    {
        for (const PersonalShop::ShopSignRowView& row : sign.rows)
        {
            tap.Note('B', row.bold ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal,
                     Core::EncodeWindows1252Xp(row.text).value_or(std::string()));
        }
    }
}

void NoteTheTooltipTexts(TextTap& tap, const Ui::TooltipView& view)
{
    for (const Ui::TooltipLineView& line : view.lines)
    {
        tap.Note('K', line.bold ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal,
                 Core::EncodeWindows1252Xp(line.text).value_or(std::string()));
    }
}

HudScene::HudScene(const Tables::GameData& tables, Core::PixelSize size) : screen(size), data(tables)
{
    sprites.Begin(size);
    heroNotices.show = [this](Hud::HeroNoticeLayer layer, const Hud::HeroNoticesView& view)
    { NoteTheNoticeTexts(tap, layer, view); };
    slides.show = [this](const Ui::SlidesView& view) { NoteTheSlideTexts(tap, view); };
    world.States().chat.bubblePorts.show = [this](const Chat::BubblesView& view) { NoteTheBubbleTexts(tap, view); };
    shopSigns.show = [this](const PersonalShop::ShopSignsView& view) { NoteTheSignTexts(tap, view); };
    tooltips.show = [this](const Ui::TooltipView& view, const Render::CanvasTransform&)
    {
        NoteTheTooltipTexts(tap, view);
        return true;
    };
}

Ui::GameHudContext HudScene::Context()
{
    Ui::GameHudContext context = HudContextOf(world, random, sound, sprites, tap);
    context.texts = &*data.text;
    context.items = &data.items->table;
    context.skills = &*data.skills;
    context.mouse = mouse;
    context.projection = &projection;
    context.chosenServer = std::uint16_t{0};
    context.tooltips = &tooltips;
    return context;
}

HudWorld HudScene::AsWorld()
{
    return HudWorld{.world = world,
                    .random = random,
                    .data = data,
                    .log = log,
                    .measure = tap,
                    .screen = screen,
                    .projection = &projection};
}

std::string HudTextureName(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot)
{
    return InventoryTextureName(store, slot);
}

namespace
{
void PrepareTheWorld(HudScene& scene)
{
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.ClearEquipmentForEntry();
    own.life = 100;
    own.maxLife = 100;
    own.mana = 100;
    own.maxMana = 100;
    for (auto& keys : own.skillKeys)
        keys.fill(0xff);
    scene.world.GameUi().chatModes.placement = 0;
    scene.world.Hud().chatFrame.x = -10;
    scene.world.Hud().chatFrame.y = 0x65;
}

// The flat projection: the eye on the plane of the points (view row z = 0, 0, 0, 1), the center in the middle of the
// screen and a scale of 1, so that an actor at (x, y) lands at (center x - x, center y + y).
void SetTheProjection(Kernel::GameProjection& projection, Core::PixelSize screen)
{
    projection.view = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    projection.horizontalScale = 1.0f;
    projection.verticalScale = 1.0f;
    projection.centerX = screen.width / 2;
    projection.centerY = screen.height / 2;
    projection.screenWidth = screen.width;
    projection.screenHeight = screen.height;
}

std::vector<DrawnVertex> Slice(const std::vector<DrawnVertex>& all, std::size_t from, std::size_t to)
{
    return {all.begin() + static_cast<std::ptrdiff_t>(from), all.begin() + static_cast<std::ptrdiff_t>(to)};
}

// What the frame has left in the DC, the measure and the durability flag (0x77f31b8, 0x77f31bc, 0x77f3b66).
std::string LeavesOf(const Kernel::HudState& hud)
{
    return std::format("font={} text={:08x} background={:08x} durability={} measure={}x{}",
                       static_cast<int>(hud.dcFont), Render::BitsOf(hud.textColors.text),
                       Render::BitsOf(hud.textColors.background), static_cast<int>(hud.durabilityWarning),
                       hud.arrowsTextWidth, hud.arrowsTextHeight);
}

// What the banner leaves in the DC: stage 15's fill on copies of the queues and the DC the frame has at the duel's cut
// (no seam of the frame sits between the banner and the log's fill, which writes the DC itself).
std::string ReplayTheBannerDc(HudScene& scene)
{
    Render::SpriteBatch batch = scene.sprites;
    Render::Frame::TextCacheDrawer text{scene.cache, batch, scene.log};
    const Kernel::HudState& hud = scene.world.Hud();
    Ui::SlideBanner slides = hud.slides;
    Render::Text::FontKind font = hud.dcFont;
    Render::Text::TextColors colors = hud.textColors;
    Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, batch, text);
    context.mouse = scene.mouse;
    {
        const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
        Ui::SlidesView view;
        const auto filled = Ui::FillTheSlides(slides,
                                              Ui::SlideDrawContext{.sprites = batch,
                                                                   .text = text,
                                                                   .dcFont = font,
                                                                   .textColors = colors,
                                                                   .mouseX = context.mouse.x,
                                                                   .mouseY = context.mouse.y,
                                                                   .slidesOn = scene.world.States().chat.slidesOn,
                                                                   .time = &scene.world.Time()},
                                              view);
        EXPECT_TRUE(filled.HasValue()) << (filled.HasValue() ? "" : filled.Error());
    }
    return std::format("font={} text={:08x} background={:08x}", static_cast<int>(font), Render::BitsOf(colors.text),
                       Render::BitsOf(colors.background));
}

// What a frame saw at its cuts, and where the HUD's own frame ran.
HudCuts DrawOneFrame(HudScene& scene)
{
    HudCuts cuts;
    OriginalBarPorts original(scene.mouse);
    Hud::BarPorts ports = *original.Ports();
    const auto shown = ports.show;
    ports.show = [&](Hud::BarLayer layer, const Hud::BarView& view)
    {
        if (layer == Hud::BarLayer::Fondo)
            cuts.barVertices = scene.sprites.Vertices().size();
        if (shown)
            shown(layer, view);
    };
    Session::RuntimeStates& runtime = scene.world.States();
    runtime.partyWindow.ports.show = [&](Party::PartyLayer layer, const Party::PartyView&)
    {
        if (layer != Party::PartyLayer::Life)
            return;
        cuts.partyVertices = scene.sprites.Vertices().size();
        cuts.partyHandOff = HandOffOf(scene.sprites);
    };
    runtime.social.duelPorts.show = [&](Social::DuelLayer layer, const Social::DuelView&)
    {
        if (layer != Social::DuelLayer::Score)
            return;
        cuts.duelVertices = scene.sprites.Vertices().size();
        cuts.duelHandOff = HandOffOf(scene.sprites);
        cuts.duelLeaves = LeavesOf(scene.world.Hud());
        cuts.bannerLeaves = ReplayTheBannerDc(scene);
    };
    // Stage 17's first port: the batch as the banner left it, its document included (stage 16 draws nothing in these
    // states and the log's fill does not touch the batch).
    runtime.chat.ports.place = [&](const Chat::ChatViews&, Chat::ChatLayer layer) -> std::optional<Chat::ChatPlace>
    {
        if (layer == Chat::ChatLayer::Log)
            cuts.logHandOff = HandOffOf(scene.sprites);
        return std::nullopt;
    };
    Ui::GameHudContext context = scene.Context();
    Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
    states.bar = &ports;
    states.heroNotices = &scene.heroNotices;
    states.slides = &scene.slides;
    states.shopSigns = &scene.shopSigns;
    const auto drawn = Hud::DrawTheHud(context, states);
    EXPECT_TRUE(drawn.HasValue()) << (drawn.HasValue() ? "" : drawn.Error());
    runtime.partyWindow.ports = {};
    runtime.social.duelPorts = {};
    runtime.chat.ports = {};
    return cuts;
}

std::uint32_t Bits(float value)
{
    return std::bit_cast<std::uint32_t>(value);
}

std::string TooltipOf(const Tooltips::TooltipLines& lines)
{
    std::string text;
    for (std::size_t at = 0; at < 7; ++at)
        text += std::format("{}/{}/{}:{} ", at, lines.colors[at], lines.bold[at], HexOf(lines.text[at]));
    return text;
}

std::string SlideQueueOf(const Ui::SlideQueue& queue)
{
    return std::format("n={} text={} y={} line={} chunk={},{} a={:08x} s={:08x} v={:08x} p={:08x} max={:08x}",
                       queue.entries.size(), queue.text.size(), queue.y, queue.lineHeight, queue.chunkBytes,
                       queue.chunkWidth, Bits(queue.alpha), Bits(queue.scroll), Bits(queue.velocity), Bits(queue.push),
                       Bits(queue.maxSpeed));
}
} // namespace

std::string HudProbeOf(Kernel::WorldState& world, Core::PixelSize screen)
{
    static_cast<void>(screen);
    const Kernel::HudState& hud = world.Hud();
    std::string bubbles;
    for (std::size_t at = 0; at < world.States().chat.bubbles.size(); ++at)
    {
        const Chat::ChatBubble& bubble = world.States().chat.bubbles[at];
        if (bubble.nameTime <= 0 && bubble.time1 <= 0)
            continue;
        bubbles += std::format("{}:{},{} {}x{} t={},{},{}; ", at, bubble.x, bubble.y, bubble.width, bubble.height,
                               bubble.nameTime, bubble.time1, bubble.time2);
    }
    std::string signs;
    for (const auto& [index, sign] : world.PersonalShop().titles)
    {
        signs += std::format("{}:{},{} hov={} vis={}; ", index, sign.x, sign.y, static_cast<int>(sign.hovered),
                             static_cast<int>(sign.visible));
    }
    std::string warnings;
    for (const Kernel::ItemState& item : world.OwnCharacter().equipment)
        warnings += std::format("{},", static_cast<int>(item.warning));
    return std::format("durability={} warn[{}] macro={} summon={} party={} bubbles[{}] signs[blink={} {}] "
                       "slides[normal {} | bold {} drawn={}]",
                       static_cast<int>(hud.durabilityWarning), warnings, hud.macroTime, hud.summonLife, hud.partyCount,
                       bubbles, world.PersonalShop().signBlink, signs, SlideQueueOf(hud.slides.normal),
                       SlideQueueOf(hud.slides.bold), hud.slides.drawn);
}

namespace
{
// The after line: the rand(), what the frame had left at the duel's cut (stages 6 to 13) and what the banner leaves
// (stage 15), then what stage 20 left, the probe, the tooltip and the texts.
std::string AfterOf(HudScene& scene, const std::string& texts, const HudCuts& cuts)
{
    const Kernel::HudState& hud = scene.world.Hud();
    return std::format("rand={:08x} duel[{}] banner[{}] end[{}] {} tip[{}] texts[{}]", scene.random.State(),
                       cuts.duelLeaves, cuts.bannerLeaves.value_or("none"), LeavesOf(hud),
                       HudProbeOf(scene.world, scene.screen), TooltipOf(hud.tooltip), texts);
}

// The state's frames on `scene`: the warm ones and then the recorded one, whose cuts come back.
HudCuts PlayTheState(HudScene& scene, const HudState& state)
{
    PrepareTheWorld(scene);
    SetTheProjection(scene.projection, scene.screen);
    Chat::ChatRuntime& chat = scene.world.States().chat;
    static_cast<void>(chat);
    HudWorld hudWorld = scene.AsWorld();
    if (state.setUp)
        state.setUp(hudWorld);
    for (int frame = 0; frame <= state.warm; ++frame)
    {
        const bool last = frame == state.warm;
        const auto at = static_cast<std::size_t>(frame);
        if (state.each)
            state.each(hudWorld, frame);
        if (last)
            scene.mouse = state.aim ? state.aim(hudWorld) : HudAway;
        else
            scene.mouse = at < state.warmAims.size() && state.warmAims[at] ? state.warmAims[at](hudWorld) : HudAway;
        scene.sprites.Begin(scene.screen);
        const HudCuts cuts = DrawOneFrame(scene);
        if (last)
            return cuts;
        static_cast<void>(scene.tap.Take());
    }
    return {};
}

} // namespace

void StartTheHudScene(HudScene& scene)
{
    PrepareTheWorld(scene);
    SetTheProjection(scene.projection, scene.screen);
}

std::string DrawTheHudFrame(HudScene& scene)
{
    scene.sprites.Begin(scene.screen);
    const HudCuts cuts = DrawOneFrame(scene);
    return AfterOf(scene, scene.tap.Take(), cuts);
}

DrawnHud DrawnHudState(const HudState& state, Core::PixelSize screen, const Tables::GameData& data,
                       const HudPrepare& prepare)
{
    const ScopedInterfaceScale scale(state.percent);
    HudScene scene(data, screen);
    if (prepare)
        prepare(scene);
    const HudCuts cuts = PlayTheState(scene, state);
    const auto name = [&scene](std::optional<Render::TextureSlot> slot) { return HudTextureName(scene.store, slot); };
    DrawnHud result;
    result.drawn = RecordedCase{.name = state.name, .screen = screen};
    result.after = AfterOf(scene, scene.tap.Take(), cuts);
    if (!cuts.partyVertices || !cuts.duelVertices || !cuts.barVertices || !cuts.bannerLeaves || !cuts.logHandOff)
    {
        ADD_FAILURE() << state.name << ": the frame never reached a cut";
        return result;
    }
    const std::vector<DrawnVertex> all = VerticesOf(scene.sprites, name);
    result.strayBefore = *cuts.partyVertices;
    result.in = cuts.partyHandOff;
    result.duelLeaves = cuts.duelLeaves;
    result.bannerLeaves = *cuts.bannerLeaves;
    if (state.layer == HudLayer::Banner)
    {
        result.in = cuts.duelHandOff;
        result.strayAfter = 0;
        result.strayBefore = *cuts.duelVertices;
        result.drawn.vertices = Slice(all, *cuts.duelVertices, *cuts.barVertices);
        result.drawn.handOff = *cuts.logHandOff;
        return result;
    }
    if (state.layer == HudLayer::Bubbles || state.layer == HudLayer::Signs)
        result.in = HandOffOfTheIdleHeads(screen, data, state.idle);
    result.strayAfter = *cuts.barVertices - *cuts.duelVertices;
    result.drawn.handOff = cuts.duelHandOff;
    // A status help is its box alone: the icons are their document's.
    result.drawn.vertices = Slice(all, *cuts.partyVertices, *cuts.duelVertices);
    return result;
}

BatchHandOff HandOffOfTheIdleHeads(Core::PixelSize screen, const Tables::GameData& data,
                                   const std::function<void(HudWorld&)>& also)
{
    HudScene scene(data, screen);
    HudState idle;
    idle.name = "heads-idle";
    idle.layer = HudLayer::Bubbles;
    idle.setUp = also;
    const HudCuts cuts = PlayTheState(scene, idle);
    EXPECT_TRUE(cuts.duelVertices.has_value()) << "the idle frame never reached the duel's cut";
    return cuts.duelHandOff;
}

std::size_t VerticesOfLayer(const DrawnHud& drawn)
{
    return drawn.drawn.vertices.size();
}

void MakeAHudTalker(HudWorld& world, std::size_t slot, std::string_view name, int pixelX, int pixelY)
{
    Kernel::ActorState& actor = world.world.Actors()[slot];
    actor.alive = true;
    actor.seen = true;
    actor.kind = Kernel::PlayerKind;
    actor.key = static_cast<std::uint16_t>(0x100 + slot);
    actor.word1f2 = 0xffff;
    actor.word376 = 0xff;
    actor.boundsTop = 100.0f;
    actor.name.fill(std::byte{0});
    for (std::size_t at = 0; at < name.size() && at < actor.name.size() - 1; ++at)
        actor.name[at] = static_cast<std::byte>(name[at]);
    actor.position.x = static_cast<float>(world.screen.width / 2 - pixelX);
    actor.position.y = static_cast<float>(pixelY - world.screen.height / 2);
}

// ---- the crowd ---------------------------------------------------------------------------------------------------

namespace
{
constexpr std::size_t FirstTalker = 20;
} // namespace

std::unique_ptr<HudScene> CrowdScene(int talkers, int signs, const Tables::GameData& data, Core::PixelSize screen)
{
    auto scene = std::make_unique<HudScene>(data, screen);
    PrepareTheWorld(*scene);
    SetTheProjection(scene->projection, screen);
    Chat::ChatRuntime& chat = scene->world.States().chat;
    const Chat::ChatBubbleMeasure measure{.measure = scene->tap, .screen = screen, .texts = &*data.text};
    constexpr int Columns = 8;
    for (int at = 0; at < talkers; ++at)
    {
        const std::size_t slot = FirstTalker + static_cast<std::size_t>(at);
        const std::string name = std::format("Jugador{}", at);
        // 8 columns of 70 units of 640 x 480's lattice, 60 units apart: the bubbles overlap in a row.
        HudWorld hudWorld = scene->AsWorld();
        MakeAHudTalker(hudWorld, slot, name, (40 + (at % Columns) * 70) * screen.width / Render::ReferenceWidth,
                       (120 + (at / Columns) * 60) * screen.height / Render::ReferenceHeight);
        const auto said = Chat::AddChatBubble(scene->world, chat, measure, name,
                                              "Hola a todos, vamos a Lorencia ahora mismo si pueden", slot,
                                              Chat::ChatBubbleMode::Chat);
        EXPECT_TRUE(said.HasValue()) << (said.HasValue() ? "" : said.Error());
    }
    for (int at = 0; at < signs && at < talkers; ++at)
    {
        const std::size_t slot = FirstTalker + static_cast<std::size_t>(at * (talkers / std::max(signs, 1)));
        Social::AddShopTitle(scene->world, scene->world.Actors()[slot].key, slot, "Vendo armas y joyas baratas hoy");
    }
    return scene;
}

void StepTheCrowd(HudScene& scene, int frame)
{
    constexpr float Step = 3.0f;
    for (const Chat::ChatBubble& bubble : scene.world.States().chat.bubbles)
    {
        if (bubble.owner)
            scene.world.Actors()[*bubble.owner].position.x += frame % 2 == 0 ? Step : -Step;
    }
}

void DrawTheCrowdInto(HudScene& scene, Render::SpriteBatch& into, Render::Frame::ITextDrawer& text)
{
    Ui::GameHudContext context = scene.Context();
    // The same world and projection, the batch and the texts of the backend.
    Ui::GameHudContext drawn{.world = context.world,
                             .random = context.random,
                             .ownRecordDepth = context.ownRecordDepth,
                             .cellXDepth = context.cellXDepth,
                             .cellYDepth = context.cellYDepth,
                             .hud = context.hud,
                             .crywolfSandOverlay = context.crywolfSandOverlay,
                             .sound = context.sound,
                             .sprites = into,
                             .text = text,
                             .tables = context.tables,
                             .taxes = context.taxes,
                             .itemsState = context.itemsState};
    drawn.texts = context.texts;
    drawn.items = context.items;
    drawn.skills = context.skills;
    drawn.projection = &scene.projection;
    drawn.chosenServer = std::uint16_t{0};
    Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
    states.shopSigns = &scene.shopSigns;
    const auto done = Hud::DrawTheHud(drawn, states);
    EXPECT_TRUE(done.HasValue()) << (done.HasValue() ? "" : done.Error());
}

void DrawTheCrowd(HudScene& scene)
{
    scene.sprites.Begin(scene.screen);
    DrawTheCrowdInto(scene, scene.sprites, scene.tap);
}
} // namespace Client::Tests

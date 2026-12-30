#include "Chat/GameMessages.h"

#include "Actors/ActorName.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Kernel/ActorState.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatLog.h"
#include "Ui/MessageArea.h"
#include "Ui/MessageViews.h"
#include "Ui/MessageLog.h"
#include "Ui/Widget.h"
#include "Audio/SoundId.h"
#include "Chat/ChatRuntime.h"
#include "Ui/ChatInput.h"
#include "Ui/GameUiState.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/CanvasTransform.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Chat
{
Ui::MessageSink MessageSinkOf(Kernel::WorldState& world, ChatRuntime& chat, const Render::Text::ITextMeasure& measure,
                              Core::PixelSize screen)
{
    // The chat log is drawn on the left canvas (ADR 0031): its lines wrap on that area.
    return Ui::MessageSink{
        .log = chat.log,
        .area = chat.area,
        .modes = world.GameUi().chatModes,
        .measure = Ui::ChatMeasure{.measure = measure,
                                   .dcFont = world.Hud().dcFont,
                                   .screen = Render::ScreenLayout::For(screen).CanvasArea(Render::Canvas::Left),
                                   .server = world.Encodings().server},
        .noticeSound = chat.noticeSound};
}

Core::Expected<void, std::string> AddGameMessage(Kernel::WorldState& world, ChatRuntime& chat,
                                                 const Render::Text::ITextMeasure& measure, Core::PixelSize screen,
                                                 std::string_view name, std::string_view text, std::int32_t type)
{
    auto sound = Ui::AddMessage(MessageSinkOf(world, chat, measure, screen), name, text, type);
    if (!sound.HasValue())
        return Core::Unexpected(sound.Error());
    if (sound.Value())
        world.RequestSound(Audio::SoundId{*sound.Value()});
    return {};
}

ChatMessages::ChatMessages(Kernel::WorldState& world, ChatRuntime& chat, const Render::Text::ITextMeasure& measure,
                           std::function<Core::PixelSize()> screen)
    : m_world(world), m_chat(chat), m_measure(measure), m_screen(std::move(screen))
{
}

Core::Expected<void, std::string> ChatMessages::Add(std::string_view name, std::string_view text, std::int32_t type)
{
    const Core::PixelSize screen = m_screen ? m_screen() : Render::ReferenceScreen;
    return AddGameMessage(m_world, m_chat, m_measure, screen, name, text, type);
}

Core::Expected<void, std::string> AddTheEmptyMessages(Kernel::WorldState& world, ChatRuntime& chat,
                                                      const Render::Text::ITextMeasure* measure)
{
    if (measure == nullptr)
        return {};
    // Two empty texts are not measured with a screen other than 640 × 480: ": " reaches neither 0x555190's 256 nor the
    // 20 bytes of 0x45bb20's split.
    for (std::size_t i = 0; i < Ui::MessageAreaRows; ++i)
    {
        if (auto added = AddGameMessage(world, chat, *measure, Render::ReferenceScreen, {}, {}, 0); !added.HasValue())
            return added;
    }
    return {};
}

Core::Expected<void, std::string> StepTheMessageClocks(Kernel::WorldState& world, ChatRuntime& chat,
                                                       const Render::Text::ITextMeasure& measure,
                                                       Core::PixelSize screen)
{
    // ADR 0030: the clocks and the brakes count the 40 ms marks.
    if (!world.Time().ReferenceStep()) // 0x637cf3
        return {};
    Ui::StepTheNoticeClock(chat.area, measure, world.Hud().dcFont);
    auto sound = Ui::StepTheMessageClock(MessageSinkOf(world, chat, measure, screen));
    if (!sound.HasValue())
        return Core::Unexpected(sound.Error());
    if (sound.Value())
        world.RequestSound(Audio::SoundId{*sound.Value()});
    // 0x637d2c and 0x637d44: the chat brake and the macros' one, by one per step (PrintScreen's 0x637cfd, between the
    // clocks and the brakes, does not look at them).
    if (world.ChatInput().brake > 0)
        --world.ChatInput().brake;
    if (world.Hud().macroTime > 0)
        --world.Hud().macroTime;
    return {};
}

void DrawTheMessages(const Kernel::WorldState& world, const ChatRuntime& chat, Kernel::HudState& hud,
                     const Render::CanvasTransform& canvas, const Render::Text::ITextMeasure& measure, Ui::Point mouse,
                     bool inTheGame)
{
    const auto on = [&world, &hud, &measure](Core::PixelSize screen)
    {
        return Ui::MessageFillContext{.screen = screen,
                                      .measure = measure,
                                      .dcFont = hud.dcFont,
                                      .textColors = hud.textColors,
                                      .textWidth = hud.arrowsTextWidth,
                                      .textHeight = hud.arrowsTextHeight,
                                      .time = &world.Time(),
                                      .server = world.Encodings().server};
    };
    Ui::MessagesView filled;
    // Set before the first show: both shows hand the same view.
    filled.areaShown = !inTheGame || world.GameUi().chatModes.placement == 1;
    const auto show = [&chat, &filled](Ui::MessageLayer layer, const Render::CanvasTransform& where)
    {
        if (chat.messagePorts.show)
            chat.messagePorts.show(layer, filled, where);
    };
    // The notices are centered on the center canvas (ADR 0031), the game's Hud in the game; the area stays on the
    // canvas it came with.
    const Render::CanvasTransform center =
        Render::ScreenLayout::For(canvas.screen).Transform(inTheGame ? Render::Canvas::Hud : Render::Canvas::Center);
    Ui::FillTheNotices(chat.area, hud.messageFrame, on(center.area), world.GameUi().chatModes.placement,
                       filled.notices);
    show(Ui::MessageLayer::Notices, center);
    if (!filled.areaShown)
        return;
    const Kernel::ActorState& hero = world.Hero();
    const Ui::MessageAreaView view{.mouseX = mouse.x,
                                   .mouseY = mouse.y,
                                   .chatOpen = world.GameUi().chatOpen,
                                   .heroSafeZone = hero.safeZone != 0,
                                   .heroName = Actors::HeroNameOf(hero),
                                   .showChat = world.GameUi().chatModes.showChat,
                                   .crywolfStage = world.Crywolf().stage};
    Ui::FillTheMessageArea(chat.area, hud.messageFrame, on(canvas.area), view, filled.area);
    show(Ui::MessageLayer::Area, canvas);
}
} // namespace Client::Chat

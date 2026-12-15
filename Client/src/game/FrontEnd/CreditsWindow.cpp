#include "FrontEnd/CreditsWindow.h"

#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "FrontEnd/LoginDrawing.h"
#include "FrontEnd/LoginViews.h"
#include "Ui/WindowZones.h"
#include "Tables/Credits.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Button.h"
#include "Ui/NewUi.h"
#include "Ui/Widget.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::FrontEnd
{
namespace
{
// 0x63f020: the ornament (deco.tga, 189 × 103, unscaled) and the button of message_close_b_all, 54 × 30 with three
// frames.
constexpr int DecoWidth = 0xbd;
constexpr int DecoHeight = 0x67;
constexpr int CloseWidth = 0x36;
constexpr int CloseHeight = 0x1e;
constexpr int CloseLeft = 0x7a;
constexpr int CloseTop = 0x3f;
// 0x6ba884, 0x6ba880 and 0x6ba888.
constexpr float PerWidth = 1.0f / 800.0f;
constexpr float PerHeight = 1.0f / 600.0f;
constexpr float DecoHeightFactor = 0.878333330154419f;
// 0x63fe20: the illustration fades at 0.1275 alpha per ms (0x6ba890 and 0x6ba8a0) and stays 22 s
// (0x6ba898); 8 pairs, im1 to im8.
constexpr double IllustrationFade = 0.1275;
constexpr double IllustrationHoldMs = 22000.0;
constexpr std::uint8_t IllustrationCount = 8;
// 0x6400b0: the bars, at 0.85 per ms (0x6ba8a8 and 0x6ba8b8), and the names row stays 2.3 s
// (0x6ba8b0).
constexpr double BarFade = 0.85;
constexpr double RowHoldMs = 2300.0;
constexpr std::size_t NameRow = 2;
// The states of the two machines: 1 appears (the bar leaves), 2 stays, 3 leaves (the bar comes back).
constexpr int Appearing = 1;
constexpr int Staying = 2;
constexpr int Leaving = 3;
constexpr int Opaque = 0xff;

float ScaleOf(int side, float per)
{
    // fild, fmul by the float and fstp to float: the product in double and rounded once.
    return static_cast<float>(static_cast<double>(side) * static_cast<double>(per));
}
} // namespace

CreditsLayout LayoutCredits(Core::PixelSize screen)
{
    CreditsLayout layout;
    layout.scaleX = ScaleOf(screen.width, PerWidth);
    layout.scaleY = ScaleOf(screen.height, PerHeight);
    const auto decoBottom =
        static_cast<int>(static_cast<double>(screen.height) * static_cast<double>(DecoHeightFactor));
    layout.deco =
        Ui::Rect{.x = screen.width - DecoWidth, .y = decoBottom - DecoHeight, .width = DecoWidth, .height = DecoHeight};
    layout.close = Ui::Rect{
        .x = layout.deco.x + CloseLeft, .y = layout.deco.y + CloseTop, .width = CloseWidth, .height = CloseHeight};
    return layout;
}

CreditsWindow::CreditsWindow(Ui::TextureSizes sizes, std::span<const Tables::CreditEntry> credits)
    : m_sizes(std::move(sizes)), m_credits(credits), m_close(CloseSlot, CloseWidth, CloseHeight)
{
}

void CreditsWindow::Arm()
{
    m_close = Ui::Button(CloseSlot, CloseWidth, CloseHeight);
    m_barAlphas.fill(Opaque);
    m_illustrationState = 0;
    m_open = false;
}

CreditsStep CreditsWindow::Open()
{
    m_open = true;
    CreditsStep step;
    // 0x63fbf0.
    m_illustrationHold = 0.0;
    m_illustrationState = Appearing;
    m_illustration = 0;
    LoadTheIllustration(step);
    m_rowStates.fill(Appearing);
    m_rowHold = 0.0;
    m_next = 0;
    m_nameCount = 0;
    NextGroup(step);
    return step;
}

void CreditsWindow::Close()
{
    m_open = false;
    m_illustrationState = 0;
}

bool CreditsWindow::IsOpen() const
{
    return m_open;
}

Ui::Rect CreditsWindow::Bounds(Core::PixelSize screen) const
{
    return Ui::Rect{.x = 0, .y = 0, .width = screen.width, .height = screen.height};
}

CreditsStep CreditsWindow::Step(const Input::InputState& input, Core::PixelSize screen, double elapsedMs,
                                Ui::NewUiTurn turn)
{
    CreditsStep step;
    if (!m_open)
    {
        return step;
    }
    PlaceTheClose(screen);
    const bool clicked = m_close.Step(input, Ui::MouseOfTheTurn(turn, input, screen), turn.buttonClicked);
    if (!turn.logic)
    {
        return step;
    }
    // 0x63f630: the button closes without sound; Esc (with the mouse's +0x31, always 0) with 0x19. And it
    // goes on: the rows move the same in the step that closed them.
    const bool escape = !clicked && input.TakePress(Input::Key::Escape);
    if (escape && turn.buttonClicked)
    {
        turn.buttonClicked();
    }
    if (clicked || escape)
    {
        Shut(step);
    }
    for (std::size_t row = 0; row < m_rowStates.size(); ++row)
    {
        StepRow(row, elapsedMs, step);
    }
    StepIllustration(elapsedMs, step);
    return step;
}

void CreditsWindow::PlaceTheClose(Core::PixelSize screen)
{
    m_layout = LayoutCredits(screen);
    m_layout.close = Ui::ZoneOr(m_zones, "close", -1, m_layout.close);
    m_close.SetArea(m_layout.close);
}

void CreditsWindow::SetZones(Ui::WindowZones zones)
{
    m_zones = std::move(zones);
}

std::string CreditsWindow::TextOf(std::size_t index) const
{
    return index < m_credits.size() ? Core::DecodeWindows1252(m_credits[index].text) : std::string{};
}

CreditsView CreditsWindow::View(Core::PixelSize screen)
{
    PlaceTheClose(screen);
    const CreditsLayout original = LayoutCredits(screen);
    CreditsView view;
    view.scaleX = original.scaleX;
    view.scaleY = original.scaleY;
    view.decoLeft = original.deco.x;
    view.decoTop = original.deco.y;
    view.illustration = m_illustration;
    view.illustrationAlpha = m_illustrationAlpha;
    view.title = TextOf(m_title);
    view.role = TextOf(m_role);
    view.names = NamesIn(screen);
    view.barAlphas = m_barAlphas;
    view.close = m_close.View();
    return view;
}

void CreditsWindow::Draw(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, Core::PixelSize screen)
{
    if (!m_open)
    {
        return;
    }
    DrawCredits(View(screen), sprites, text, m_sizes, screen);
}

const Ui::Button& CreditsWindow::CloseButton() const
{
    return m_close;
}

int CreditsWindow::IllustrationState() const
{
    return m_illustrationState;
}

std::uint8_t CreditsWindow::Illustration() const
{
    return m_illustration;
}

std::uint8_t CreditsWindow::IllustrationAlpha() const
{
    return m_illustrationAlpha;
}

int CreditsWindow::RowState(std::size_t row) const
{
    return m_rowStates.at(row);
}

std::uint8_t CreditsWindow::BarAlpha(std::size_t row) const
{
    return m_barAlphas.at(row);
}

std::size_t CreditsWindow::TitleIndex() const
{
    return m_title;
}

std::size_t CreditsWindow::RoleIndex() const
{
    return m_role;
}

std::span<const std::size_t> CreditsWindow::NameIndices() const
{
    return std::span(m_names).first(m_nameCount);
}

std::size_t CreditsWindow::NextIndex() const
{
    return m_next;
}

void CreditsWindow::Shut(CreditsStep& step)
{
    // 0x63f9a0: 0x65f6c0 closes it (0x63f5a0 with 0) before sending anything.
    Close();
    ++step.closes;
}

void CreditsWindow::LoadTheIllustration(CreditsStep& step)
{
    // 0x63fc50: the two halves of the pair +0x5c8, transparent (+0x60 at 0) and visible.
    step.illustration = m_illustration;
    m_illustrationAlpha = 0;
}

void CreditsWindow::NextGroup(CreditsStep& step)
{
    using Tables::CreditKind;
    // 0x63ffe0: with the end, sound 0x19 and 0x63f9a0, and it keeps reading.
    if (KindAt(m_next) == static_cast<std::uint8_t>(CreditKind::End))
    {
        step.buttonClickSound = true;
        Shut(step);
    }
    if (KindAt(m_next) == static_cast<std::uint8_t>(CreditKind::Title))
    {
        m_title = m_next++;
    }
    if (KindAt(m_next) == static_cast<std::uint8_t>(CreditKind::Role))
    {
        m_role = m_next++;
    }
    std::size_t count = 0;
    while (count < m_names.size() && KindAt(m_next) == static_cast<std::uint8_t>(CreditKind::Name))
    {
        m_names[count++] = m_next++;
    }
    m_nameCount = count;
}

void CreditsWindow::HoldTheNames(double elapsedMs)
{
    using Tables::CreditKind;
    m_rowHold += elapsedMs;
    if (!(m_rowHold > RowHoldMs))
    {
        return;
    }
    m_rowHold = 0.0;
    m_rowStates[NameRow] = Leaving;
    const std::uint8_t next = KindAt(m_next);
    if (next == static_cast<std::uint8_t>(CreditKind::Name))
    {
        return;
    }
    m_rowStates[1] = Leaving;
    if (next == static_cast<std::uint8_t>(CreditKind::Role))
    {
        return;
    }
    m_rowStates[0] = Leaving;
}

void CreditsWindow::StepRow(std::size_t row, double elapsedMs, CreditsStep& step)
{
    std::uint8_t& alpha = m_barAlphas[row];
    switch (m_rowStates[row])
    {
    case Appearing:
    {
        // _ftol of the product and the subtraction in signed 16 bits (0x6401bf..0x6401c9).
        auto left = static_cast<std::int16_t>(alpha - static_cast<int>(elapsedMs * BarFade));
        if (left <= 0)
        {
            m_rowStates[row] = Staying;
            left = 0;
        }
        alpha = static_cast<std::uint8_t>(left & 0xff);
        return;
    }
    case Staying:
        // Only the names one counts: at 2.3 s the names leave, the role if what follows is not a
        // name and the title if it is not a role either.
        if (row == NameRow)
        {
            HoldTheNames(elapsedMs);
        }
        return;
    case Leaving:
    {
        auto left = static_cast<std::int16_t>(alpha - static_cast<int>(elapsedMs * -BarFade));
        if (left >= Opaque)
        {
            m_rowStates[row] = Appearing;
            left = Opaque;
            if (row == NameRow)
            {
                NextGroup(step);
            }
        }
        alpha = static_cast<std::uint8_t>(left & 0xff);
        return;
    }
    default:
        return;
    }
}

void CreditsWindow::StepIllustration(double elapsedMs, CreditsStep& step)
{
    switch (m_illustrationState)
    {
    case Appearing:
    {
        auto left = static_cast<std::int16_t>(m_illustrationAlpha - static_cast<int>(elapsedMs * -IllustrationFade));
        if (left >= Opaque)
        {
            m_illustrationState = Staying;
            left = Opaque;
        }
        m_illustrationAlpha = static_cast<std::uint8_t>(left & 0xff);
        return;
    }
    case Staying:
        m_illustrationHold += elapsedMs;
        if (!(m_illustrationHold > IllustrationHoldMs))
        {
            return;
        }
        m_illustrationHold = 0.0;
        m_illustrationState = Leaving;
        return;
    case Leaving:
    {
        auto left = static_cast<std::int16_t>(m_illustrationAlpha - static_cast<int>(elapsedMs * IllustrationFade));
        if (left <= 0)
        {
            // +0x5c8 wraps at 8.
            const auto next = static_cast<std::uint8_t>(m_illustration + 1);
            m_illustration = next == IllustrationCount ? std::uint8_t{0} : next;
            m_illustrationState = Appearing;
            LoadTheIllustration(step);
            left = 0;
        }
        m_illustrationAlpha = static_cast<std::uint8_t>(left & 0xff);
        return;
    }
    default:
        return;
    }
}

std::uint8_t CreditsWindow::KindAt(std::size_t index) const
{
    return Tables::CreditKindAt(m_credits, index);
}

std::vector<CreditsName> CreditsWindow::NamesIn(Core::PixelSize screen) const
{
    const int width = screen.width;
    // The 640 × 480 columns of each count, with the width in pixels: 1 across the whole width; 2 in the
    // second and third quarter; 3 in thirds (0, 213 and 426); 4 in quarters.
    struct Columns
    {
        std::array<int, 4> lefts{};
        int width = 0;
    };
    Columns columns;
    switch (m_nameCount)
    {
    case 1:
        columns = Columns{.lefts = {0, 0, 0, 0}, .width = width};
        break;
    case 2:
        columns = Columns{.lefts = {0xa0, 0x140, 0, 0}, .width = width / 4};
        break;
    case 3:
        columns = Columns{.lefts = {0, 0xd5, 0x1aa, 0}, .width = width / 3};
        break;
    case 4:
        columns = Columns{.lefts = {0, 0xa0, 0x140, 0x1e0}, .width = width / 4};
        break;
    default:
        return {};
    }
    std::vector<CreditsName> names;
    for (std::size_t i = 0; i < m_nameCount; ++i)
    {
        names.push_back(CreditsName{.left = columns.lefts[i], .width = columns.width, .text = TextOf(m_names[i])});
    }
    return names;
}
} // namespace Client::FrontEnd

#pragma once

#include "Core/Expected.h"
#include "Input/Key.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What the recordings of a window's presses share (the shop family): the points inside and outside each edge of a box,
// the presses on them, what a frame's line says was sent or drawn, and a seam that reads the batch around a window's
// turn of stage 18.
namespace Client::Tests
{
using Lines = std::vector<std::string>;

// The .5 lands on its own unit at 2.25 pixels a unit. The point is part of the frame's line, so a press that moves
// shows in the recording.
[[nodiscard]] inline ScenePress PressAt(Gesture gesture, int x, int y, std::string note,
                                        Render::Canvas canvas = Render::Canvas::Right)
{
    return {gesture,
            canvas,
            {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f},
            Input::Key{},
            std::format("{}@{},{}", note, x, y)};
}

[[nodiscard]] inline ScenePress Away()
{
    return PressAt(Gesture::Hover, 100, 100, "away");
}

struct Spot
{
    std::string_view name;
    int x = 0;
    int y = 0;
    bool inside = false;
};

// One unit inside and outside each edge of `box`, counted from the corner at (corner, 0).
[[nodiscard]] inline std::array<Spot, 8> EdgesOf(const Kernel::LayoutBox& box, int corner)
{
    const int left = corner + box.left;
    const int right = left + box.width;
    const int top = box.top;
    const int bottom = top + box.height;
    const int x = left + box.width / 2;
    const int y = top + box.height / 2;
    return {{{"izquierda-dentro", left, y, true},
             {"izquierda-fuera", left - 1, y, false},
             {"derecha-dentro", right - 1, y, true},
             {"derecha-fuera", right, y, false},
             {"arriba-dentro", x, top, true},
             {"arriba-fuera", x, top - 1, false},
             {"abajo-dentro", x, bottom - 1, true},
             {"abajo-fuera", x, bottom, false}}};
}

[[nodiscard]] inline ScenePress ClickOn(const Kernel::LayoutBox& box, int corner, std::string note)
{
    return PressAt(Gesture::Left, corner + box.left + box.width / 2, box.top + box.height / 2, std::move(note));
}

// The packets of a frame's line.
[[nodiscard]] inline std::string SentOf(const std::string& line)
{
    const std::size_t from = line.find("| sent");
    return from == std::string::npos ? std::string() : line.substr(from + 6, line.find(" |", from + 6) - from - 6);
}

[[nodiscard]] inline std::size_t SentCount(const Lines& lines, std::string_view packet)
{
    std::size_t count = 0;
    for (const std::string& line : lines)
    {
        const std::string sent = SentOf(line);
        for (std::size_t at = sent.find(std::format(" {}", packet)); at != std::string::npos;
             at = sent.find(std::format(" {}", packet), at + 1))
            ++count;
    }
    return count;
}

// A walk is a C1 xx D3.
[[nodiscard]] inline bool Walked(const Lines& lines)
{
    return std::ranges::any_of(lines,
                               [](const std::string& line)
                               {
                                   const std::string sent = SentOf(line);
                                   const std::size_t at = sent.find("d3");
                                   return at != std::string::npos && at >= 5 && sent.compare(at - 5, 3, " c1") == 0;
                               });
}

[[nodiscard]] inline bool AnySent(const Lines& lines)
{
    return std::ranges::any_of(lines,
                               [](const std::string& line) { return SentOf(line).find('c') != std::string::npos; });
}

// Whether the last frame's line holds `text`.
[[nodiscard]] inline bool Has(const Lines& lines, std::string_view text)
{
    return lines.back().find(text) != std::string::npos;
}

// Whether a frame drew `text`.
[[nodiscard]] inline bool Showed(const Lines& lines, const std::string& text)
{
    const std::string escaped = std::format("{}|", Escaped(text));
    return std::ranges::any_of(lines,
                               [&escaped](const std::string& line)
                               {
                                   const std::size_t from = line.find(" texts=");
                                   const std::size_t to = line.find("| sent", from);
                                   return line.substr(from, to - from).find(escaped) != std::string::npos;
                               });
}

// Stands in the window's turn of stage 18 in the world's panel table and tells the batch before and after.
class WindowSeam final : public Ui::IPanel
{
public:
    WindowSeam(Kernel::WorldState& world, Ui::PanelId window, std::function<BatchHandOff()> read)
        : m_world(world), m_window(window), m_inner(world.PanelTable().WindowOf(window)), m_read(std::move(read))
    {
        m_world.PanelTable().RegisterTheWindows(m_window, *this);
    }
    ~WindowSeam() override
    {
        m_world.PanelTable().RegisterTheWindows(m_window, *m_inner);
    }
    WindowSeam(const WindowSeam&) = delete;
    WindowSeam& operator=(const WindowSeam&) = delete;
    WindowSeam(WindowSeam&&) = delete;
    WindowSeam& operator=(WindowSeam&&) = delete;

    [[nodiscard]] Core::Expected<void, std::string> Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                         Ui::PanelRegistry& panels) override
    {
        in = m_read();
        auto drawn = m_inner->Draw(window, context, panels);
        out = m_read();
        ++draws;
        return drawn;
    }

    BatchHandOff in{};
    BatchHandOff out{};
    int draws = 0;

private:
    Kernel::WorldState& m_world;
    Ui::PanelId m_window;
    Ui::IPanel* m_inner;
    std::function<BatchHandOff()> m_read;
};
} // namespace Client::Tests

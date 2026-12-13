#pragma once

#include "App/IScreen.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Platform/WindowPlan.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tests
{
// The display and the window a new screen goes to, as Main's GameWindow: it offers `offer`, writes each plan down and
// takes it until Refuse. A plan it takes gives the window the plan's size, or the one Picks named.
class FakeScreen final : public App::IScreen
{
public:
    FakeScreen(App::DisplayOffer offer, Core::PixelSize size) : m_offer(std::move(offer)), m_size(size) {}

    [[nodiscard]] App::DisplayOffer ReadDisplay() const override
    {
        return m_offer;
    }

    [[nodiscard]] Core::Status ChangeScreen(const Platform::WindowPlan& plan) override
    {
        m_changes.push_back(plan);
        if (m_answer.HasValue())
            m_size = m_picked.value_or(Core::PixelSize{.width = plan.size.width, .height = plan.size.height});
        return m_answer;
    }

    [[nodiscard]] Core::PixelSize PixelSize() const override
    {
        return m_size;
    }

    void Refuse(const std::string& error)
    {
        m_answer = Core::Unexpected(error);
    }

    // The size the next plans give the window in place of theirs: a fullscreen mode larger than the one asked.
    void Picks(Core::PixelSize size)
    {
        m_picked = size;
    }

    [[nodiscard]] const std::vector<Platform::WindowPlan>& Changes() const
    {
        return m_changes;
    }

private:
    App::DisplayOffer m_offer;
    Core::PixelSize m_size;
    Core::Status m_answer;
    std::optional<Core::PixelSize> m_picked;
    std::vector<Platform::WindowPlan> m_changes;
};
} // namespace Client::Tests

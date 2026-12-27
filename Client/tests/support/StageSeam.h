#pragma once

#include "Core/Expected.h"
#include "Kernel/WorldState.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace Client::Tests
{
// Stands in the panels' dialog's place in the world's panel table, which stage 18 draws last: tells when the stage
// returns.
class StageSeam final : public Ui::IPanelDialog
{
public:
    StageSeam(Kernel::WorldState& world, std::function<void()> returned)
        : m_world(world), m_inner(world.PanelTable().Dialog()), m_returned(std::move(returned))
    {
        m_world.PanelTable().RegisterTheDialog(this);
    }
    ~StageSeam() override
    {
        m_world.PanelTable().RegisterTheDialog(m_inner);
    }
    StageSeam(const StageSeam&) = delete;
    StageSeam& operator=(const StageSeam&) = delete;
    StageSeam(StageSeam&&) = delete;
    StageSeam& operator=(StageSeam&&) = delete;

    [[nodiscard]] Core::Expected<bool, std::string> Answer(Ui::PanelDialogOwner owner, std::uint32_t reason) override
    {
        return m_inner->Answer(owner, reason);
    }
    [[nodiscard]] Core::Expected<void, std::string> StepTheDialog(const Ui::GameUiContext& frame) override
    {
        return m_inner->StepTheDialog(frame);
    }
    [[nodiscard]] Core::Expected<void, std::string> DrawTheDialog(Ui::GameHudContext& context) override
    {
        auto drawn = m_inner->DrawTheDialog(context);
        m_returned();
        return drawn;
    }

private:
    Kernel::WorldState& m_world;
    Ui::IPanelDialog* m_inner;
    std::function<void()> m_returned;
};
} // namespace Client::Tests

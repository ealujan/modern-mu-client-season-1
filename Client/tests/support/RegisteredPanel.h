#pragma once

#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelRegistry.h"

#include <type_traits>
#include <utility>

namespace Client::Tests
{
// One module's panel over `world`, in its table while it lives, registered as Session::GamePanelSet registers it: by
// its ids, by the windows it draws if it draws some, and as the panels' dialog if it answers it. The panel gets `world`
// first when it takes it.
template <typename Panel> class RegisteredPanel
{
public:
    template <typename... Arguments>
    explicit RegisteredPanel(Kernel::WorldState& world, Arguments&&... arguments)
        : m_world(world), m_panel(Make(world, std::forward<Arguments>(arguments)...))
    {
        m_world.Runtime().panelTable.Register(Panel::Ids, m_panel);
        if constexpr (requires { Panel::Windows; })
            m_world.Runtime().panelTable.RegisterTheWindows(Panel::Windows, m_panel);
        if constexpr (std::is_base_of_v<Ui::IPanelDialog, Panel>)
            m_world.Runtime().panelTable.RegisterTheDialog(&m_panel);
    }
    RegisteredPanel(const RegisteredPanel&) = delete;
    RegisteredPanel& operator=(const RegisteredPanel&) = delete;
    RegisteredPanel(RegisteredPanel&&) = delete;
    RegisteredPanel& operator=(RegisteredPanel&&) = delete;
    ~RegisteredPanel()
    {
        Ui::PanelTable& table = m_world.Runtime().panelTable;
        if constexpr (std::is_base_of_v<Ui::IPanelDialog, Panel>)
            if (table.Dialog() == &m_panel)
                table.RegisterTheDialog(nullptr);
        table.Unregister(m_panel);
    }

    [[nodiscard]] Panel& Get()
    {
        return m_panel;
    }

private:
    template <typename... Arguments>
    [[nodiscard]] static Panel Make(Kernel::WorldState& world, Arguments&&... arguments)
    {
        if constexpr (std::is_constructible_v<Panel, Kernel::WorldState&, Arguments...>)
            return Panel(world, std::forward<Arguments>(arguments)...);
        else
            return Panel(std::forward<Arguments>(arguments)...);
    }

    Kernel::WorldState& m_world;
    Panel m_panel;
};
} // namespace Client::Tests

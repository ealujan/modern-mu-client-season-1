#pragma once

#include "Session/Subscription.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"

#include <QDockWidget>

#include <cstdint>
#include <functional>
#include <vector>

class QFormLayout;
class QVBoxLayout;
class QWidget;

namespace Client::Session
{
class EditorSession;
class ToolInput;
} // namespace Client::Session

namespace Client::Ui
{
class InspectorDock final : public QDockWidget
{
public:
    InspectorDock(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent = nullptr);

    void RefreshTool();

private:
    struct Inspected
    {
        Tools::Pick pick;
        std::uint8_t world = 0;
        bool serverGate = false;
        bool clientGate = false;

        friend bool operator==(const Inspected&, const Inspected&) = default;
    };

    void ShowSculptOptions();
    void ShowTileOptions();
    void ShowAttributeOptions();
    void ShowSnapOptions();
    void ShowObjectOptions();
    void ShowSpawnOptions();
    void ShowGateOptions();

    void RefreshSelection();
    void InspectObject(QFormLayout& form, Tools::PickedObject pick);
    void InspectSpawn(QFormLayout& form, Tools::PickedSpawn pick);
    void InspectGate(QFormLayout& form, Tools::PickedGate pick);
    void ApplyEdit(Tools::ToolResult edit);
    [[nodiscard]] Inspected Inspecting() const;

    Session::EditorSession& m_session;
    Session::ToolInput& m_input;
    QFormLayout* m_options = nullptr;
    QVBoxLayout* m_selectionLayout = nullptr;
    QWidget* m_selectionPanel = nullptr;
    Inspected m_inspected;
    std::vector<std::function<void()>> m_syncSelection;
    Session::Subscription m_subscription;
};
} // namespace Client::Ui

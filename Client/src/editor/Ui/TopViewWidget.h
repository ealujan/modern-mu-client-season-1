#pragma once

#include "Core/Expected.h"
#include "Session/Subscription.h"
#include "TopView/Image.h"
#include "TopView/Markers.h"
#include "TopView/Viewport.h"

#include <QImage>
#include <QtCore/qtmetamacros.h>
#include <QString>
#include <QWidget>
#include <Qt>

#include <glm/ext/vector_float2.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QFocusEvent;
class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QPainter;
class QResizeEvent;
class QWheelEvent;

namespace Client::Session
{
class EditorSession;
class ToolInput;
struct Preview;
} // namespace Client::Session

namespace Client::Tools
{
enum class ToolError : std::uint8_t;
}

namespace Client::Ui
{
class TopViewWidget final : public QWidget
{
    Q_OBJECT

public:
    TopViewWidget(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent = nullptr);

    void SetMode(TopView::ViewMode mode);
    void CenterOn(glm::vec2 world);

Q_SIGNALS:
    void HoveredCell(int x, int y);
    void ToolFailed(const QString& message);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void OnSessionEvent(const Session::Event& event);
    void RefreshImage();
    void RefreshMarkers();

    void DrawGrid(QPainter& painter) const;
    void DrawMarkers(QPainter& painter) const;
    void DrawPreview(QPainter& painter) const;
    void DrawBrush(QPainter& painter, const Session::Preview& preview, bool vertices) const;

    void FinishPointerGesture();
    void TrackPointer(glm::vec2 pixel);
    void ReportHoveredCell();
    void ReportToolResult(const Core::Expected<void, Tools::ToolError>& result);

    Session::EditorSession& m_session;
    Session::ToolInput& m_input;
    TopView::Viewport m_viewport;
    TopView::ViewMode m_mode = TopView::ViewMode::Heights;
    bool m_firstResize = true;
    bool m_hasTileColors = false;
    std::array<TopView::Rgb, 256> m_tileColors{};
    QImage m_image;
    std::vector<TopView::Marker> m_markers;
    std::optional<glm::vec2> m_hoverPixel;
    glm::vec2 m_panPosition{};
    Qt::MouseButton m_panButton = Qt::NoButton;
    bool m_toolPressed = false;
    bool m_spaceDown = false;
    Session::Subscription m_subscription;
};
} // namespace Client::Ui

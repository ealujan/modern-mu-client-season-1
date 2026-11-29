#include "Ui/TopViewWidget.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Document/Command.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Project/WorldTiles.h"
#include "Session/EditorSession.h"
#include "Session/Subscription.h"
#include "Session/ToolInput.h"
#include "Session/ToolSettings.h"
#include "Terrain/TerrainDefines.h"
#include "Tools/Brush.h"
#include "Tools/PaintTiles.h"
#include "TopView/BrushCells.h"
#include "TopView/Image.h"
#include "TopView/Markers.h"
#include "TopView/TileColors.h"
#include "TopView/Viewport.h"
#include "Ui/QtConversions.h"

#include <QBrush>
#include <QByteArray>
#include <QColor>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QLineF>
#include <QMimeData>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QResizeEvent>
#include <QString>
#include <QWheelEvent>
#include <QWidget>
#include <Qt>

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace Client::Ui
{
namespace
{
constexpr float WorldSize = static_cast<float>(Data::Terrain::TerrainSide) * Terrain::CellSize;
constexpr float GridThreshold = 8.0f;
constexpr float ObjectLabelThreshold = 16.0f;
constexpr float WheelUnitsPerStep = 120.0f;
constexpr float WheelPixelsPerStep = 40.0f;
constexpr float ZoomChangePerStep = 0.2f;
constexpr double PointMarkerRadius = 2.0;
constexpr double LabelOffset = 4.0;
constexpr double VertexSampleScale = 0.5;
constexpr float PreviewOpacity = 0.65f;

bool InsideWorld(glm::vec2 point)
{
    return point.x >= 0.0f && point.x < WorldSize && point.y >= 0.0f && point.y < WorldSize;
}

bool AffectsImage(Document::DocumentFile file, std::uint8_t shownWorld)
{
    using Document::FileKind;
    return file.world == shownWorld && (file.kind == FileKind::Mapping || file.kind == FileKind::Attributes ||
                                        file.kind == FileKind::Heights || file.kind == FileKind::ServerAttributes);
}

bool AffectsMarkers(Document::DocumentFile file, std::uint8_t shownWorld)
{
    using Document::FileKind;
    return (file.world == shownWorld && file.kind == FileKind::Objects) || file.kind == FileKind::Spawns ||
           file.kind == FileKind::ServerGates || file.kind == FileKind::ClientGates;
}

struct DropItem
{
    int type = 0;
    bool model = false;
};

std::optional<DropItem> ReadDrop(const QMimeData& mime)
{
    const QString modelFormat = QString::fromLatin1(ModelMimeType);
    const QString monsterFormat = QString::fromLatin1(MonsterMimeType);
    const bool model = mime.hasFormat(modelFormat);
    if (!model && !mime.hasFormat(monsterFormat))
    {
        return std::nullopt;
    }

    bool ok = false;
    const int type = mime.data(model ? modelFormat : monsterFormat).toInt(&ok);
    if (!ok || type < 0 || (model && type > std::numeric_limits<std::int16_t>::max()))
    {
        return std::nullopt;
    }
    return DropItem{type, model};
}

void AcceptCopy(QDropEvent& event)
{
    event.setDropAction(Qt::CopyAction);
    event.accept();
}

QColor MarkerColor(TopView::MarkerKind kind)
{
    switch (kind)
    {
    case TopView::MarkerKind::Object:
        return QColor(140, 218, 251);
    case TopView::MarkerKind::FixedSpawn:
    case TopView::MarkerKind::AreaSpawn:
        return QColor(132, 230, 166);
    case TopView::MarkerKind::Gate:
        return QColor(241, 169, 245);
    }
    return QColor(Qt::white);
}

} // namespace

TopViewWidget::TopViewWidget(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent)
    : QWidget(parent), m_session(session), m_input(input),
      m_viewport({static_cast<float>(width()), static_cast<float>(height())}),
      m_subscription(session.Subscribe([this](const Session::Event& event) { OnSessionEvent(event); }))
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);
    RefreshImage();
    RefreshMarkers();
}

void TopViewWidget::SetMode(TopView::ViewMode mode)
{
    if (m_mode == mode)
    {
        return;
    }
    m_mode = mode;
    RefreshImage();
    update();
}

void TopViewWidget::CenterOn(glm::vec2 world)
{
    m_viewport.CenterOn(world);
    ReportHoveredCell();
    update();
}

void TopViewWidget::OnSessionEvent(const Session::Event& event)
{
    const auto world = m_session.ShownWorld();
    switch (event.kind)
    {
    case Session::EventKind::World:
        m_hasTileColors = false;
        m_viewport.Fit();
        RefreshImage();
        RefreshMarkers();
        ReportHoveredCell();
        break;
    case Session::EventKind::Selection:
        RefreshMarkers();
        break;
    case Session::EventKind::Document:
        if (std::ranges::any_of(event.change.files, [world](auto file) { return AffectsImage(file, world); }))
        {
            RefreshImage();
        }
        if (std::ranges::any_of(event.change.files, [world](auto file) { return AffectsMarkers(file, world); }))
        {
            RefreshMarkers();
        }
        break;
    case Session::EventKind::Saved:
        return;
    }
    update();
}

void TopViewWidget::RefreshImage()
{
    const auto world = m_session.ShownWorld();
    const auto& worlds = m_session.State().worlds;
    const auto entry = worlds.find(world);
    if (entry == worlds.end())
    {
        m_image = {};
        return;
    }
    if (m_mode == TopView::ViewMode::Tiles && !m_hasTileColors)
    {
        m_tileColors = TopView::TileColors(m_session.Tiles(world).textures);
        m_hasTileColors = true;
    }
    m_image = ToQImage(TopView::WorldImage(entry->second, m_mode, m_tileColors));
}

void TopViewWidget::RefreshMarkers()
{
    m_markers = TopView::WorldMarkers(m_session.State(), m_session.ShownWorld(), m_session.GetSelection());
}

void TopViewWidget::paintEvent(QPaintEvent* event)
{
    QPainter painter(this);
    painter.fillRect(event->rect(), QColor(25, 28, 32));
    if (m_image.isNull())
    {
        return;
    }
    const QRectF worldRect(ToQt(m_viewport.ToPixel({0.0f, 0.0f})), ToQt(m_viewport.ToPixel({WorldSize, WorldSize})));
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.drawImage(worldRect, m_image);
    DrawGrid(painter);
    DrawMarkers(painter);
    DrawPreview(painter);
}

void TopViewWidget::DrawGrid(QPainter& painter) const
{
    if (m_viewport.PixelsPerCell() < GridThreshold)
    {
        return;
    }
    painter.setPen(QColor(0, 0, 0, 72));
    for (std::size_t index = 0; index <= Data::Terrain::TerrainSide; ++index)
    {
        const float offset = static_cast<float>(index) * Terrain::CellSize;
        painter.drawLine(
            QLineF(ToQt(m_viewport.ToPixel({offset, 0.0f})), ToQt(m_viewport.ToPixel({offset, WorldSize}))));
        painter.drawLine(
            QLineF(ToQt(m_viewport.ToPixel({0.0f, offset})), ToQt(m_viewport.ToPixel({WorldSize, offset}))));
    }
}

void TopViewWidget::DrawMarkers(QPainter& painter) const
{
    const bool objectLabelsVisible = m_viewport.PixelsPerCell() >= ObjectLabelThreshold;
    for (const TopView::Marker& marker : m_markers)
    {
        const QPointF first = ToQt(m_viewport.ToPixel(marker.a));
        const QPointF last = ToQt(m_viewport.ToPixel(marker.b));
        const QRectF bounds = QRectF(first, last).normalized();
        if (!bounds.adjusted(-LabelOffset, -LabelOffset, LabelOffset, LabelOffset).intersects(rect()))
        {
            continue;
        }
        const QColor color = marker.selected ? QColor(Qt::yellow) : MarkerColor(marker.kind);
        painter.setPen(QPen(color, marker.selected ? 2.0 : 1.0));
        if (marker.a == marker.b)
        {
            painter.setBrush(QBrush(color));
            painter.drawEllipse(first, PointMarkerRadius, PointMarkerRadius);
        }
        else
        {
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(bounds);
        }
        if (marker.selected || marker.kind != TopView::MarkerKind::Object || objectLabelsVisible)
        {
            painter.drawText(bounds.topRight() + QPointF(LabelOffset, -LabelOffset),
                             QString::fromStdString(marker.label));
        }
    }
}

void TopViewWidget::DrawPreview(QPainter& painter) const
{
    if (!m_hoverPixel || m_panButton != Qt::NoButton)
    {
        return;
    }
    const Session::Preview preview = m_input.PreviewAt(m_viewport.ToWorld(*m_hoverPixel));
    if (preview.kind == Session::Preview::Kind::Rectangle)
    {
        painter.setPen(QPen(Qt::yellow, 1.0, Qt::DashLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(QRectF(ToQt(m_viewport.ToPixel(preview.a)), ToQt(m_viewport.ToPixel(preview.b))).normalized());
        return;
    }
    if (preview.kind != Session::Preview::Kind::Brush)
    {
        return;
    }

    const Session::ToolKind tool = m_input.Tool();
    if (tool != Session::ToolKind::Sculpt)
    {
        DrawBrush(painter, preview, false);
    }
    if (tool == Session::ToolKind::Sculpt ||
        (tool == Session::ToolKind::PaintTiles && m_input.Settings().tiles.layer == Tools::TileLayer::Overlay))
    {
        DrawBrush(painter, preview, true);
    }
}

void TopViewWidget::DrawBrush(QPainter& painter, const Session::Preview& preview, bool vertices) const
{
    const double scale = vertices ? VertexSampleScale : 1.0;
    const double size = std::max(1.0, static_cast<double>(m_viewport.PixelsPerCell()) * scale);
    for (const TopView::CellWeight cell : TopView::BrushCells(preview.a, preview.radius, vertices))
    {
        const QPointF point = ToQt(m_viewport.ToPixel(Tools::VertexPosition(cell.x, cell.y)));
        const double offset = vertices ? size / 2.0 : 0.0;
        const QColor color = QColor::fromRgbF(1.0f, 1.0f, 0.0f, cell.weight * PreviewOpacity);
        painter.fillRect(QRectF(point.x() - offset, point.y() - offset, size, size), color);
    }
}

void TopViewWidget::resizeEvent(QResizeEvent* event)
{
    m_viewport.Resize({static_cast<float>(event->size().width()), static_cast<float>(event->size().height())});
    if (m_firstResize)
    {
        m_viewport.Fit();
        m_firstResize = false;
    }
    ReportHoveredCell();
}

void TopViewWidget::TrackPointer(glm::vec2 pixel)
{
    if (pixel.x >= 0.0f && pixel.x < static_cast<float>(width()) && pixel.y >= 0.0f &&
        pixel.y < static_cast<float>(height()))
    {
        m_hoverPixel = pixel;
    }
    else
    {
        m_hoverPixel.reset();
    }
    ReportHoveredCell();
    update();
}

void TopViewWidget::ReportHoveredCell()
{
    if (m_hoverPixel && !m_image.isNull())
    {
        const glm::vec2 world = m_viewport.ToWorld(*m_hoverPixel);
        if (InsideWorld(world))
        {
            HoveredCell(static_cast<int>(world.x / Terrain::CellSize), static_cast<int>(world.y / Terrain::CellSize));
            return;
        }
    }
    HoveredCell(-1, -1);
}

void TopViewWidget::ReportToolResult(const Core::Expected<void, Tools::ToolError>& result)
{
    if (!result.HasValue() && result.Error() != Tools::ToolError::OutsideTheGrid)
    {
        ToolFailed(ToolErrorText(result.Error()));
    }
}

bool TopViewWidget::event(QEvent* event)
{
    if (event->type() == QEvent::UngrabMouse)
    {
        FinishPointerGesture();
    }
    return QWidget::event(event);
}

void TopViewWidget::FinishPointerGesture()
{
    if (m_panButton != Qt::NoButton)
    {
        m_panButton = Qt::NoButton;
        unsetCursor();
    }
    if (m_toolPressed)
    {
        m_toolPressed = false;
        m_input.FinishGesture();
    }
}

void TopViewWidget::mousePressEvent(QMouseEvent* event)
{
    if (m_panButton != Qt::NoButton || m_toolPressed)
    {
        event->ignore();
        return;
    }
    const glm::vec2 pixel = ToGlm(event->position());
    const glm::vec2 world = m_viewport.ToWorld(pixel);
    if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && m_spaceDown))
    {
        m_panButton = event->button();
        m_panPosition = pixel;
        setCursor(Qt::ClosedHandCursor);
    }
    else if (event->button() == Qt::LeftButton && InsideWorld(world))
    {
        const auto result = m_input.Press(world, ModifiersOf(event->modifiers()));
        m_toolPressed = result.HasValue();
        ReportToolResult(result);
    }
    else
    {
        event->ignore();
        return;
    }
    TrackPointer(pixel);
    event->accept();
}

void TopViewWidget::mouseMoveEvent(QMouseEvent* event)
{
    if ((m_toolPressed && !event->buttons().testFlag(Qt::LeftButton)) ||
        (m_panButton != Qt::NoButton && !event->buttons().testFlag(m_panButton)))
    {
        FinishPointerGesture();
    }
    const glm::vec2 pixel = ToGlm(event->position());
    if (m_panButton != Qt::NoButton)
    {
        m_viewport.Pan(pixel - m_panPosition);
        m_panPosition = pixel;
    }
    else if (m_toolPressed)
    {
        ReportToolResult(m_input.Move(m_viewport.ToWorld(pixel), ModifiersOf(event->modifiers())));
    }
    TrackPointer(pixel);
}

void TopViewWidget::mouseReleaseEvent(QMouseEvent* event)
{
    const glm::vec2 pixel = ToGlm(event->position());
    if (m_panButton != Qt::NoButton && event->button() == m_panButton)
    {
        m_viewport.Pan(pixel - m_panPosition);
        m_panButton = Qt::NoButton;
        unsetCursor();
    }
    else if (event->button() == Qt::LeftButton && m_toolPressed)
    {
        m_toolPressed = false;
        ReportToolResult(m_input.Release(m_viewport.ToWorld(pixel), ModifiersOf(event->modifiers())));
    }
    else
    {
        event->ignore();
        return;
    }
    TrackPointer(pixel);
    event->accept();
}

void TopViewWidget::leaveEvent(QEvent* event)
{
    m_hoverPixel.reset();
    ReportHoveredCell();
    update();
    QWidget::leaveEvent(event);
}

void TopViewWidget::wheelEvent(QWheelEvent* event)
{
    const int pixelDelta = event->pixelDelta().y();
    const float steps = pixelDelta == 0 ? static_cast<float>(event->angleDelta().y()) / WheelUnitsPerStep
                                        : static_cast<float>(pixelDelta) / WheelPixelsPerStep;
    if (steps == 0.0f)
    {
        event->ignore();
        return;
    }
    const glm::vec2 pixel = ToGlm(event->position());
    const float change = steps * ZoomChangePerStep;
    const float factor = change > 0.0f ? 1.0f + change : 1.0f / (1.0f - change);
    m_viewport.ZoomAt(pixel, factor);
    TrackPointer(pixel);
    event->accept();
}

void TopViewWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Space)
    {
        m_spaceDown = true;
    }
    else if (event->key() == Qt::Key_Delete)
    {
        ReportToolResult(m_input.DeleteSelection());
    }
    else if (event->key() == Qt::Key_D && event->modifiers() == Qt::ControlModifier)
    {
        ReportToolResult(m_input.DuplicateSelection());
    }
    else if (event->key() == Qt::Key_Escape)
    {
        m_session.Select({});
    }
    else
    {
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

void TopViewWidget::keyReleaseEvent(QKeyEvent* event)
{
    if (event->key() != Qt::Key_Space)
    {
        QWidget::keyReleaseEvent(event);
        return;
    }
    if (!event->isAutoRepeat())
    {
        m_spaceDown = false;
    }
    event->accept();
}

void TopViewWidget::focusOutEvent(QFocusEvent* event)
{
    m_spaceDown = false;
    FinishPointerGesture();
    QWidget::focusOutEvent(event);
}

void TopViewWidget::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->possibleActions().testFlag(Qt::CopyAction) && ReadDrop(*event->mimeData()))
    {
        AcceptCopy(*event);
    }
    else
    {
        event->ignore();
    }
}

void TopViewWidget::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->possibleActions().testFlag(Qt::CopyAction) && ReadDrop(*event->mimeData()) &&
        InsideWorld(m_viewport.ToWorld(ToGlm(event->position()))))
    {
        AcceptCopy(*event);
    }
    else
    {
        event->ignore();
    }
}

void TopViewWidget::dropEvent(QDropEvent* event)
{
    const auto item = ReadDrop(*event->mimeData());
    const glm::vec2 world = m_viewport.ToWorld(ToGlm(event->position()));
    if (!item || !InsideWorld(world) || !event->possibleActions().testFlag(Qt::CopyAction))
    {
        event->ignore();
        return;
    }
    const auto result = item->model ? m_input.DropModel(static_cast<std::int16_t>(item->type), world)
                                    : m_input.DropMonster(item->type, world);
    if (result.HasValue())
    {
        AcceptCopy(*event);
    }
    else
    {
        event->ignore();
        ReportToolResult(result);
    }
}
} // namespace Client::Ui

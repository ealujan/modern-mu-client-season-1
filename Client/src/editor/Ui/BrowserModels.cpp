#include "Ui/BrowserModels.h"

#include "Assets/LorenciaModelFiles.h"
#include "Data/Models/ModelFiles.h"
#include "Data/Textures/Texture.h"
#include "Document/DocumentState.h"
#include "Maps/MapId.h"
#include "Maps/WorldFolder.h"
#include "Project/WorldTiles.h"
#include "ServerData/MonsterTypes.h"
#include "Session/EditorSession.h"
#include "TopView/Image.h"
#include "TopView/TileColors.h"
#include "Ui/QtConversions.h"

#include <QAbstractTableModel>
#include <QByteArray>
#include <QColor>
#include <QIcon>
#include <QImage>
#include <QMimeData>
#include <QModelIndex>
#include <QObject>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <Qt>
#include <QtCore/qcontainerfwd.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace Client::Ui
{
namespace
{
constexpr int TypeColumn = 0;
constexpr int NameColumn = 1;
constexpr int DetailColumn = 2;
constexpr int ThumbnailSize = 32;

QImage TileImage(const Data::Textures::Texture& texture)
{
    if (texture.width <= 0 || texture.height <= 0 || texture.textureWidth < texture.width ||
        texture.textureHeight < texture.height || texture.textureWidth > Data::Textures::TextureMaxSide ||
        texture.textureHeight > Data::Textures::TextureMaxSide)
    {
        return {};
    }
    const auto channels = Data::Textures::BytesPerPixel(texture.format);
    const auto stride = static_cast<std::size_t>(texture.textureWidth) * channels;
    const auto lastRow = static_cast<std::size_t>(texture.height - 1) * stride;
    if (lastRow + static_cast<std::size_t>(texture.width) * channels > texture.pixels.size())
    {
        return {};
    }
    const auto format =
        texture.format == Data::Textures::PixelFormat::Rgb ? QImage::Format_RGB888 : QImage::Format_RGBA8888;
    const QImage image(texture.pixels.data(), texture.width, texture.height, static_cast<int>(stride), format);
    return image.scaled(ThumbnailSize, ThumbnailSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).copy();
}

QIcon TileIcon(const Project::WorldTiles& tiles, std::size_t value, TopView::Rgb fallback)
{
    if (value < tiles.textures.size() && tiles.textures[value])
    {
        const QImage image = TileImage(*tiles.textures[value]);
        if (!image.isNull())
        {
            return QIcon(QPixmap::fromImage(image));
        }
    }
    QPixmap swatch(ThumbnailSize, ThumbnailSize);
    swatch.fill(QColor(fallback.r, fallback.g, fallback.b));
    return QIcon(swatch);
}
} // namespace

BrowserModels::BrowserModels(BrowserKind kind, QObject* parent) : QAbstractTableModel(parent), m_kind(kind) {}

void BrowserModels::Refresh(const Session::EditorSession& session)
{
    beginResetModel();
    m_rows.clear();
    const auto& state = session.State();
    if (m_kind == BrowserKind::Monsters)
    {
        m_rows.reserve(state.monsterTypes.size());
        for (const ServerData::MonsterType& monster : state.monsterTypes)
        {
            m_rows.push_back({monster.index, QString::fromStdString(monster.name), true, {}});
        }
    }
    else if (m_kind == BrowserKind::Tiles)
    {
        AddTiles(session.Tiles(session.ShownWorld()));
    }
    else if (const auto world = state.worlds.find(session.ShownWorld()); world != state.worlds.end())
    {
        AddModels(world->second);
    }
    endResetModel();
}

void BrowserModels::AddModels(const Document::World& world)
{
    const auto lorencia = Maps::WorldFolderNumber(static_cast<std::uint8_t>(Maps::LorenciaMap));
    if (world.number == lorencia)
    {
        for (const Data::Models::ModelFile& file : Assets::LorenciaModelFiles())
        {
            m_rows.push_back({file.model,
                              QString::fromStdString(Data::Models::ModelFileName(file.name, file.number)),
                              world.models.test(file.model),
                              {}});
        }
        return;
    }

    m_rows.reserve(world.models.size());
    for (std::size_t value = 0; value < world.models.size(); ++value)
    {
        const auto type = static_cast<int>(value);
        m_rows.push_back({type,
                          QString::fromStdString(Data::Models::ModelFileName("Object", type + 1)),
                          world.models.test(value),
                          {}});
    }
}

void BrowserModels::AddTiles(const Project::WorldTiles& tiles)
{
    const auto colors = TopView::TileColors({});
    const auto count = std::min(tiles.paths.size(), colors.size());
    m_rows.reserve(count);
    for (std::size_t value = 0; value < count; ++value)
    {
        m_rows.push_back({static_cast<int>(value), QString::fromStdString(tiles.paths[value]), true,
                          TileIcon(tiles, value, colors[value])});
    }
}

int BrowserModels::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

int BrowserModels::columnCount(const QModelIndex& parent) const
{
    if (parent.isValid())
    {
        return 0;
    }
    return m_kind == BrowserKind::Monsters ? NameColumn + 1 : DetailColumn + 1;
}

QVariant BrowserModels::data(const QModelIndex& index, int role) const
{
    if (!index.isValid())
    {
        return {};
    }
    const auto& row = m_rows[static_cast<std::size_t>(index.row())];
    if (role == Qt::UserRole)
    {
        return row.type;
    }
    if (role == Qt::DecorationRole && m_kind == BrowserKind::Tiles && index.column() == DetailColumn)
    {
        return row.thumbnail;
    }
    if (role != Qt::DisplayRole)
    {
        return {};
    }
    switch (index.column())
    {
    case TypeColumn:
        return row.type;
    case NameColumn:
        return row.name;
    case DetailColumn:
        if (m_kind == BrowserKind::Models)
        {
            return row.present ? QString::fromLatin1("Yes") : QString::fromLatin1("No");
        }
        break;
    default:
        break;
    }
    return {};
}

QVariant BrowserModels::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
    {
        return QAbstractTableModel::headerData(section, orientation, role);
    }
    switch (section)
    {
    case TypeColumn:
        if (m_kind == BrowserKind::Tiles)
        {
            return QString::fromLatin1("Value");
        }
        return m_kind == BrowserKind::Models ? QString::fromLatin1("Type") : QString::fromLatin1("Number");
    case NameColumn:
        if (m_kind == BrowserKind::Models)
        {
            return QString::fromLatin1("File");
        }
        return m_kind == BrowserKind::Tiles ? QString::fromLatin1("Path") : QString::fromLatin1("Name");
    case DetailColumn:
        return m_kind == BrowserKind::Models ? QString::fromLatin1("Present") : QString::fromLatin1("Preview");
    default:
        return {};
    }
}

bool BrowserModels::CanDrag(std::size_t row) const
{
    return row < m_rows.size() &&
           (m_kind == BrowserKind::Monsters || (m_kind == BrowserKind::Models && m_rows[row].present));
}

Qt::ItemFlags BrowserModels::flags(const QModelIndex& index) const
{
    auto result = QAbstractTableModel::flags(index);
    if (index.isValid() && CanDrag(static_cast<std::size_t>(index.row())))
    {
        result |= Qt::ItemIsDragEnabled;
    }
    return result;
}

Qt::DropActions BrowserModels::supportedDragActions() const
{
    return m_kind == BrowserKind::Tiles ? Qt::IgnoreAction : Qt::CopyAction;
}

QStringList BrowserModels::mimeTypes() const
{
    switch (m_kind)
    {
    case BrowserKind::Models:
        return {QString::fromLatin1(ModelMimeType)};
    case BrowserKind::Monsters:
        return {QString::fromLatin1(MonsterMimeType)};
    case BrowserKind::Tiles:
        return {};
    }
    return {};
}

QMimeData* BrowserModels::mimeData(const QModelIndexList& indexes) const
{
    if (indexes.isEmpty() || indexes.first().model() != this)
    {
        return nullptr;
    }
    const auto row = static_cast<std::size_t>(indexes.first().row());
    if (!CanDrag(row))
    {
        return nullptr;
    }
    const auto formats = mimeTypes();
    auto* mime = new QMimeData;
    mime->setData(formats.first(), QByteArray::number(m_rows[row].type));
    return mime;
}
} // namespace Client::Ui

#pragma once

#include <QAbstractTableModel>
#include <QIcon>
#include <QModelIndex>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <Qt>
#include <QtCore/qcontainerfwd.h>

#include <cstddef>
#include <cstdint>
#include <vector>

class QMimeData;
class QObject;

namespace Client::Document
{
struct World;
}

namespace Client::Project
{
struct WorldTiles;
}

namespace Client::Session
{
class EditorSession;
}

namespace Client::Ui
{
enum class BrowserKind : std::uint8_t
{
    Models,
    Tiles,
    Monsters,
};

class BrowserModels final : public QAbstractTableModel
{
public:
    BrowserModels(BrowserKind kind, QObject* parent);

    void Refresh(const Session::EditorSession& session);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;
    [[nodiscard]] Qt::DropActions supportedDragActions() const override;
    [[nodiscard]] QStringList mimeTypes() const override;
    [[nodiscard]] QMimeData* mimeData(const QModelIndexList& indexes) const override;

private:
    struct Row
    {
        int type = 0;
        QString name;
        bool present = false;
        QIcon thumbnail;
    };

    [[nodiscard]] bool CanDrag(std::size_t row) const;
    void AddModels(const Document::World& world);
    void AddTiles(const Project::WorldTiles& tiles);

    BrowserKind m_kind;
    std::vector<Row> m_rows;
};
} // namespace Client::Ui

#include "Ui/BrowserDock.h"

#include "Session/EditorSession.h"
#include "Session/Subscription.h"
#include "Session/ToolInput.h"
#include "Session/ToolSettings.h"
#include "Ui/BrowserModels.h"

#include <QAbstractItemView>
#include <QDockWidget>
#include <QHeaderView>
#include <QLineEdit>
#include <QModelIndex>
#include <QSize>
#include <QSortFilterProxyModel>
#include <QString>
#include <QTabWidget>
#include <QTableView>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include <cstdint>

namespace Client::Ui
{
BrowserDock::BrowserDock(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent)
    : QDockWidget(QString::fromLatin1("Browser"), parent), m_input(input),
      m_models(new BrowserModels(BrowserKind::Models, this)), m_tiles(new BrowserModels(BrowserKind::Tiles, this)),
      m_subscription(session.Subscribe(
          [this, &session](const Session::Event& event)
          {
              if (event.kind == Session::EventKind::World)
              {
                  m_models->Refresh(session);
                  m_tiles->Refresh(session);
              }
          }))
{
    auto* tabs = new QTabWidget(this);
    setWidget(tabs);

    auto* monsters = new BrowserModels(BrowserKind::Monsters, this);
    m_models->Refresh(session);
    m_tiles->Refresh(session);
    monsters->Refresh(session);
    AddTab(*tabs, *m_models, BrowserKind::Models, QString::fromLatin1("Models"));
    AddTab(*tabs, *m_tiles, BrowserKind::Tiles, QString::fromLatin1("Tiles"));
    AddTab(*tabs, *monsters, BrowserKind::Monsters, QString::fromLatin1("Monsters"));
}

void BrowserDock::AddTab(QTabWidget& tabs, BrowserModels& model, BrowserKind kind, const QString& title)
{
    constexpr int IconSize = 32;
    constexpr int TileRowHeight = 36;
    auto* page = new QWidget(&tabs);
    auto* layout = new QVBoxLayout(page);
    auto* filter = new QLineEdit(page);
    filter->setPlaceholderText(QString::fromLatin1("Filter %1").arg(title.toLower()));
    filter->setAccessibleName(filter->placeholderText());
    layout->addWidget(filter);

    auto* proxy = new QSortFilterProxyModel(page);
    proxy->setSourceModel(&model);
    proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    proxy->setFilterKeyColumn(-1);
    connect(filter, &QLineEdit::textChanged, proxy, &QSortFilterProxyModel::setFilterFixedString);

    auto* table = new QTableView(page);
    table->setAccessibleName(title);
    table->setModel(proxy);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setSortingEnabled(true);
    table->sortByColumn(0, Qt::AscendingOrder);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    if (kind == BrowserKind::Tiles)
    {
        table->setIconSize(QSize(IconSize, IconSize));
        table->verticalHeader()->setDefaultSectionSize(TileRowHeight);
    }
    else
    {
        table->setDragDropMode(QAbstractItemView::DragOnly);
        table->setDefaultDropAction(Qt::CopyAction);
    }
    connect(table, &QTableView::doubleClicked, this, [this, kind](const QModelIndex& index) { Choose(kind, index); });

    layout->addWidget(table);
    tabs.addTab(page, title);
}

void BrowserDock::Choose(BrowserKind kind, const QModelIndex& index)
{
    if (!index.isValid() || (kind == BrowserKind::Models && !index.flags().testFlag(Qt::ItemIsDragEnabled)))
    {
        return;
    }
    auto settings = m_input.Settings();
    const int type = index.data(Qt::UserRole).toInt();
    Session::ToolKind tool = Session::ToolKind::Select;
    switch (kind)
    {
    case BrowserKind::Models:
        settings.objectType = static_cast<std::int16_t>(type);
        tool = Session::ToolKind::Objects;
        break;
    case BrowserKind::Tiles:
        settings.tiles.tile = static_cast<std::uint8_t>(type);
        tool = Session::ToolKind::PaintTiles;
        break;
    case BrowserKind::Monsters:
        settings.spawn.type = type;
        tool = Session::ToolKind::Spawns;
        break;
    }
    m_input.SetSettings(settings);
    m_input.SetTool(tool);
    ToolChosen();
}
} // namespace Client::Ui

#include "Ui/ProblemsDock.h"

#include "Checks/Finding.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Session/EditorSession.h"
#include "Session/Location.h"
#include "Session/Subscription.h"
#include "Ui/QtConversions.h"

#include <QDockWidget>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QHeaderView>
#include <QPointF>
#include <QString>
#include <QtCore/qtmetamacros.h>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <cstddef>
#include <utility>
#include <variant>

namespace Client::Ui
{
namespace
{
constexpr int RefreshDelayMs = 500;

QString DescribePlace(const Session::Problem& problem)
{
    if (problem.where)
    {
        return QStringLiteral("World %1").arg(problem.where->world);
    }
    if (const auto* file = std::get_if<Checks::FilePlace>(&problem.finding.place))
    {
        return QString::fromStdString(Document::OriginalName(file->file));
    }
    return {};
}
} // namespace

ProblemsDock::ProblemsDock(Session::EditorSession& session, Session::ToolInput&, QWidget* parent)
    : QDockWidget(QStringLiteral("Problems"), parent), m_session(session),
      m_showOriginals(new QCheckBox(QStringLiteral("Show the originals' own"), this)), m_table(new QTableWidget(this)),
      m_timer(new QTimer(this))
{
    setObjectName(QStringLiteral("problemsDock"));
    m_showOriginals->setObjectName(QStringLiteral("showOriginalProblems"));
    m_table->setObjectName(QStringLiteral("problemEntries"));
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels(
        {QStringLiteral("Severity"), QStringLiteral("Code"), QStringLiteral("Place"), QStringLiteral("Message")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);

    auto* body = new QWidget(this);
    auto* layout = new QVBoxLayout(body);
    layout->addWidget(m_showOriginals);
    layout->addWidget(m_table);
    setWidget(body);

    m_timer->setSingleShot(true);
    m_timer->setInterval(RefreshDelayMs);
    connect(m_timer, &QTimer::timeout, this, &ProblemsDock::Refresh);
    connect(m_showOriginals, &QCheckBox::toggled, this, &ProblemsDock::Refresh);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &ProblemsDock::GoToProblem);
    m_subscription = session.Subscribe(
        [this](const Session::Event& event)
        {
            if (event.kind == Session::EventKind::Document)
            {
                m_table->setEnabled(false);
                m_timer->start();
            }
        });
    Refresh();
}

void ProblemsDock::Refresh()
{
    if (m_session.IsStroking())
    {
        m_timer->start();
        return;
    }
    m_timer->stop();
    m_rows.clear();
    for (auto& problem : m_session.Problems())
    {
        if (!problem.original || m_showOriginals->isChecked())
        {
            m_rows.push_back(std::move(problem));
        }
    }
    m_table->setRowCount(static_cast<int>(m_rows.size()));
    for (std::size_t index = 0; index < m_rows.size(); ++index)
    {
        const auto& problem = m_rows[index];
        const int row = static_cast<int>(index);
        const auto severity =
            problem.finding.severity == Checks::Severity::Error ? QStringLiteral("Error") : QStringLiteral("Warning");
        m_table->setItem(row, 0, new QTableWidgetItem(severity));
        m_table->setItem(row, 1, new QTableWidgetItem(QString::fromUtf8(problem.finding.code)));
        m_table->setItem(row, 2, new QTableWidgetItem(DescribePlace(problem)));
        m_table->setItem(row, 3, new QTableWidgetItem(QString::fromStdString(problem.finding.message)));
    }
    m_table->setEnabled(true);
}

void ProblemsDock::GoToProblem(int row)
{
    if (m_timer->isActive() || row < 0 || static_cast<std::size_t>(row) >= m_rows.size())
    {
        return;
    }
    const auto where = m_rows[static_cast<std::size_t>(row)].where;
    if (!where || !m_session.State().worlds.contains(where->world))
    {
        return;
    }
    m_session.ShowWorld(where->world);
    if (std::holds_alternative<std::monostate>(where->pick))
    {
        m_session.Select({});
    }
    else
    {
        m_session.Select({where->pick});
    }
    emit FocusRequested(ToQt(where->point));
}
} // namespace Client::Ui

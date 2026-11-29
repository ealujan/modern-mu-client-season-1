#include "Ui/Prompts.h"

#include "Ui/QtConversions.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QObject>
#include <QPushButton>
#include <QString>
#include <QWidget>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Ui
{
namespace
{
class FolderField
{
public:
    FolderField(QWidget& parent, const QString& caption)
        : m_row(&parent), m_path(&m_row), m_browse(QStringLiteral("Browse…"), &m_row), m_layout(&m_row)
    {
        m_layout.setContentsMargins(0, 0, 0, 0);
        m_layout.addWidget(&m_path);
        m_layout.addWidget(&m_browse);
        QObject::connect(&m_browse, &QPushButton::clicked, &m_row,
                         [this, caption]
                         {
                             const QString chosen = QFileDialog::getExistingDirectory(&m_row, caption, m_path.text());
                             if (!chosen.isEmpty())
                             {
                                 m_path.setText(chosen);
                             }
                         });
    }

    QWidget* Row()
    {
        return &m_row;
    }

    const QLineEdit& Edit() const
    {
        return m_path;
    }

private:
    QWidget m_row;
    QLineEdit m_path;
    QPushButton m_browse;
    QHBoxLayout m_layout;
};

std::optional<std::filesystem::path> ChooseFolder(QWidget* parent, const QString& caption)
{
    const QString chosen = QFileDialog::getExistingDirectory(parent, caption);
    if (chosen.isEmpty())
    {
        return std::nullopt;
    }
    return ToPath(chosen);
}
} // namespace

QtPrompts::QtPrompts(QWidget* parent) : m_parent(parent) {}

std::optional<std::filesystem::path> QtPrompts::ProjectToOpen()
{
    return ChooseFolder(m_parent, QStringLiteral("Open Project"));
}

std::optional<NewProject> QtPrompts::ProjectToCreate()
{
    QDialog dialog(m_parent);
    FolderField project(dialog, QStringLiteral("Project Folder"));
    FolderField client(dialog, QStringLiteral("Client Data Folder"));
    FolderField server(dialog, QStringLiteral("Server Data Folder"));
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QFormLayout form(&dialog);
    dialog.setWindowTitle(QStringLiteral("New Project"));
    form.addRow(QStringLiteral("Project folder"), project.Row());
    form.addRow(QStringLiteral("Client data folder"), client.Row());
    form.addRow(QStringLiteral("Server data folder"), server.Row());
    form.addRow(&buttons);
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    QPushButton* ok = buttons.button(QDialogButtonBox::Ok);
    const auto updateOk = [&]
    {
        ok->setEnabled(!project.Edit().text().isEmpty() && !client.Edit().text().isEmpty() &&
                       !server.Edit().text().isEmpty());
    };
    for (const QLineEdit* edit : {&project.Edit(), &client.Edit(), &server.Edit()})
    {
        QObject::connect(edit, &QLineEdit::textChanged, &dialog, updateOk);
    }
    updateOk();

    if (dialog.exec() != QDialog::Accepted)
    {
        return std::nullopt;
    }
    return NewProject{ToPath(project.Edit().text()), {ToPath(client.Edit().text()), ToPath(server.Edit().text())}};
}

std::optional<std::filesystem::path> QtPrompts::ExportFolder()
{
    return ChooseFolder(m_parent, QStringLiteral("Export Project"));
}

SaveChoice QtPrompts::AskToSave()
{
    const auto choice = QMessageBox::warning(
        m_parent, QStringLiteral("Unsaved Changes"), QStringLiteral("Save your changes before leaving this project?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (choice == QMessageBox::Save)
    {
        return SaveChoice::Save;
    }
    if (choice == QMessageBox::Discard)
    {
        return SaveChoice::Discard;
    }
    return SaveChoice::Cancel;
}

void QtPrompts::ShowError(std::string_view title, std::string_view message)
{
    QMessageBox::critical(m_parent, QString::fromStdString(std::string(title)),
                          QString::fromStdString(std::string(message)));
}

void QtPrompts::ShowWarning(std::string_view title, std::string_view message)
{
    QMessageBox::warning(m_parent, QString::fromStdString(std::string(title)),
                         QString::fromStdString(std::string(message)));
}
} // namespace Client::Ui

#include "Ui/MainWindow.h"

#include "Ui/QtConversions.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <QtCore/qcontainerfwd.h>
#include <QWidget>

int main(int argc, char* argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("muworldeditor"));
    QCoreApplication::setApplicationVersion(QStringLiteral(MU_VERSION));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("project"), QStringLiteral("Project folder to open."),
                                 QStringLiteral("[project]"));
    parser.process(application);

    const QStringList arguments = parser.positionalArguments();
    if (arguments.size() > 1)
    {
        parser.showHelp(1);
    }
    Client::Ui::MainWindow window;
    if (!arguments.empty())
    {
        window.OpenProject(Client::Ui::ToPath(arguments.front()));
    }
    window.show();
    return QApplication::exec();
}

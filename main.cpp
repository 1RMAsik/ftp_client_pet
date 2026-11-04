#include "mainwindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Coursework"));
    QCoreApplication::setApplicationName(QStringLiteral("FTP Client"));

    MainWindow window;
    window.show();
    return app.exec();
}

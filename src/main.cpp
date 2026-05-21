#include "MainWindow.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("雨壳终端");
    QApplication::setOrganizationName("雨壳终端");
    QApplication::setApplicationVersion("0.1.0");

    MainWindow window;
    window.resize(1280, 820);
    window.show();

    return QApplication::exec();
}

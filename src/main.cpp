#include <QApplication>

#include "MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("OpenClassCamera"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QApplication::setStyle(QStringLiteral("Fusion"));

    MainWindow window;
    window.show();
    window.showFullScreen(); // 默认全屏（展台风格），F11 切换
    return app.exec();
}

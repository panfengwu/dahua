#include <QApplication>

#include "player.h"
#include "qt_window.h"
#include "sdk.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    InitSDK();

    DahuaQtWindow window;
    window.show();

    const int result = app.exec();

    CleanupPlayer();
    CleanupSDK();
    return result;
}

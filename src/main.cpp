#include "robotcontrolwindow.h"

#include <QApplication>
#include <QFontDatabase>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

    // Load bundled Be Vietnam Pro fonts for consistent cross-platform rendering
    for (const char* weight : {"Regular", "Medium", "SemiBold", "Bold"})
        QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/BeVietnamPro-%1.ttf").arg(weight));
    QFont font(QStringLiteral("Be Vietnam Pro"));
    font.setPixelSize(14);
    font.setHintingPreference(QFont::PreferNoHinting);
    app.setFont(font);

    RobotControlWindow window(app.arguments().contains(QStringLiteral("--offline")));
    window.resize(1000, 680);
    window.show();
    return app.exec();
}

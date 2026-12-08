#include "manualwindow.h"

#include <QApplication>
#include <QFontDatabase>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

    // Nạp font Be Vietnam Pro (đóng gói sẵn trong app, máy nào cũng hiển thị giống nhau)
    for (const char* weight : {"Regular", "Medium", "SemiBold", "Bold"})
        QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/BeVietnamPro-%1.ttf").arg(weight));
    QFont font(QStringLiteral("Be Vietnam Pro"));
    font.setPixelSize(14);
    font.setHintingPreference(QFont::PreferNoHinting);
    app.setFont(font);

    ManualWindow window(app.arguments().contains("--offline"));
    window.resize(1000, 680);
    window.show();
    return app.exec();
}

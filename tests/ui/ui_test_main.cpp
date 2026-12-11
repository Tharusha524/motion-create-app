#include <QApplication>
#include <QStandardPaths>

#include <gtest/gtest.h>

int main(int argc, char** argv)
{
    // Widgets are created but never shown, so the tests do not need a visible
    // desktop. Set QT_QPA_PLATFORM=offscreen to run on a headless machine.
    QStandardPaths::setTestModeEnabled(true);
    qputenv("CF_AUDIO_BACKEND", "null"); // never use real speakers or microphones in tests
    QApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

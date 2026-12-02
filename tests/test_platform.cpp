// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include "platform/ScreenSaverInhibitor.h"

using namespace kp;

class TestPlatform : public QObject {
    Q_OBJECT
private slots:
    // Keep the screen awake only while video is actually playing.
    void inhibitOnlyWhilePlayingVideo() {
        QVERIFY(ScreenSaverInhibitor::shouldInhibit(true, false, false, true));
        QVERIFY(!ScreenSaverInhibitor::shouldInhibit(true, true, false, true));   // paused
        QVERIFY(!ScreenSaverInhibitor::shouldInhibit(true, false, true, true));   // idle
        QVERIFY(!ScreenSaverInhibitor::shouldInhibit(true, false, false, false)); // audio only
        QVERIFY(!ScreenSaverInhibitor::shouldInhibit(false, false, false, true)); // pref off
    }
};

QTEST_APPLESS_MAIN(TestPlatform)
#include "test_platform.moc"

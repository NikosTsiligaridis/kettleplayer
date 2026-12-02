// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QSignalSpy>
#include "ui/SeekBar.h"

using namespace kp;

class TestSeekBar : public QObject {
    Q_OBJECT
private slots:
    void mapsEdgesAndMiddle() {
        // 1000 px wide, 8 px margins, 100 s clip.
        QCOMPARE(SeekBar::timeForX(8, 1000, 8, 100), 0.0);
        QCOMPARE(SeekBar::timeForX(992, 1000, 8, 100), 100.0);
        QCOMPARE(SeekBar::timeForX(500, 1000, 8, 100), 50.0);
    }

    void clampsOutsideTrack() {
        QCOMPARE(SeekBar::timeForX(-50, 1000, 8, 100), 0.0);
        QCOMPARE(SeekBar::timeForX(5000, 1000, 8, 100), 100.0);
    }

    void roundTrips() {
        for (double t : {0.0, 1.5, 43.8, 99.0}) {
            const double x = SeekBar::xForTime(t, 640, 8, 100);
            QVERIFY(qAbs(SeekBar::timeForX(x, 640, 8, 100) - t) < 1e-9);
        }
    }

    void zeroDurationIsSafe() {
        QCOMPARE(SeekBar::timeForX(300, 1000, 8, 0), 0.0);
    }

    // Regression for "clicking the progress bar doesn't jump": a single click
    // anywhere on the row must request a seek to that position immediately.
    void clickAnywhereSeeks() {
        SeekBar bar;
        bar.resize(1000, 22);
        bar.setDuration(100);
        QSignalSpy spy(&bar, &SeekBar::seekRequested);
        QTest::mouseClick(&bar, Qt::LeftButton, {}, QPoint(500, 3));   // not on the thumb
        QVERIFY(spy.count() >= 1);
        QVERIFY(qAbs(spy.first().at(0).toDouble() - 50.0) < 0.2);
        // Release sends the exact (frame-accurate) seek.
        QCOMPARE(spy.last().at(1).toBool(), true);
    }

    void clockFormat() {
        QCOMPARE(formatClock(0), QString("00:00:00"));
        QCOMPARE(formatClock(43.8), QString("00:00:43"));
        QCOMPARE(formatClock(3725), QString("01:02:05"));
    }
};

QTEST_MAIN(TestSeekBar)
#include "test_seekbar.moc"

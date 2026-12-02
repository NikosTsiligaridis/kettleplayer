// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QKeyEvent>
#include "input/Hotkeys.h"
#include "app/CommandId.h"

using namespace kp;

class TestHotkeys : public QObject {
    Q_OBJECT
private slots:
    void defaultsBindSpaceToPlayPause() {
        Hotkeys h;
        QCOMPARE(h.bindings().value(QStringLiteral("Space")), Command::PlayPause);
        QCOMPARE(h.bindings().value(QStringLiteral("M")), Command::Mute);
    }

    void rebindMovesCommandToNewKey() {
        Hotkeys h;
        h.rebind(Command::Mute, QStringLiteral("K"));
        QCOMPARE(h.bindings().value(QStringLiteral("K")), Command::Mute);
        QVERIFY(!h.bindings().contains(QStringLiteral("M")));   // old key removed
    }

    void applyOverridesFromTokens() {
        Hotkeys h;
        h.applyOverrides({{QStringLiteral("play-pause"), QStringLiteral("P")}});
        QCOMPARE(h.bindings().value(QStringLiteral("P")), Command::PlayPause);
        QVERIFY(!h.bindings().contains(QStringLiteral("Space")));
    }

    // Numpad keys carry Qt::KeypadModifier and must not collide with the
    // top-row digits (1-5 = window sizes in PotPlayer).
    void numpadDistinctFromTopRow() {
        Hotkeys h;
        QKeyEvent num9(QEvent::KeyPress, Qt::Key_9, Qt::KeypadModifier);
        QKeyEvent num5(QEvent::KeyPress, Qt::Key_5, Qt::KeypadModifier);
        QKeyEvent top2(QEvent::KeyPress, Qt::Key_2, Qt::NoModifier);
        QKeyEvent ctrlNum6(QEvent::KeyPress, Qt::Key_6, Qt::ControlModifier | Qt::KeypadModifier);
        QCOMPARE(h.commandForEvent(&num9), Command::ZoomIn);
        QCOMPARE(h.commandForEvent(&num5), Command::FrameReset);
        QCOMPARE(h.commandForEvent(&top2), Command::WindowNormal);
        QCOMPARE(h.commandForEvent(&ctrlNum6), Command::PanRight);
    }

    // Qt delivers Shift+. as key '>' with Shift held. The audio-sync defaults
    // (Shift+, Shift+. Shift+/) must still fire; plain . and , stay subtitle sync.
    void shiftedSymbolsMatchUnshiftedBindings() {
        Hotkeys h;
        QKeyEvent shiftDot(QEvent::KeyPress, Qt::Key_Greater, Qt::ShiftModifier, QStringLiteral(">"));
        QKeyEvent shiftComma(QEvent::KeyPress, Qt::Key_Less, Qt::ShiftModifier, QStringLiteral("<"));
        QKeyEvent shiftSlash(QEvent::KeyPress, Qt::Key_Question, Qt::ShiftModifier, QStringLiteral("?"));
        QKeyEvent dot(QEvent::KeyPress, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
        QKeyEvent greaterKey(QEvent::KeyPress, Qt::Key_Greater, Qt::NoModifier, QStringLiteral(">"));
        QCOMPARE(h.commandForEvent(&shiftDot), Command::AudSyncInc);
        QCOMPARE(h.commandForEvent(&shiftComma), Command::AudSyncDec);
        QCOMPARE(h.commandForEvent(&shiftSlash), Command::AudSyncReset);
        QCOMPARE(h.commandForEvent(&dot), Command::SubSyncInc);
        QCOMPARE(h.commandForEvent(&greaterKey), Command::SubSyncInc);   // layouts with an unshifted '>'
    }

    void unknownTokenIgnored() {
        Hotkeys h;
        const int before = h.bindings().size();
        h.applyOverrides({{QStringLiteral("does-not-exist"), QStringLiteral("K")}});
        QCOMPARE(h.bindings().size(), before);   // no spurious binding added
    }
};

QTEST_APPLESS_MAIN(TestHotkeys)
#include "test_hotkeys.moc"

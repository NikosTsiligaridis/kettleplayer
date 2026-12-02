// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/CommandLine.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "platform/Mpris.h"
#include "platform/SingleInstance.h"

#include <QApplication>
#include <QSurfaceFormat>
#include <QTimer>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequence>
#include <QListWidget>
#include <QOpenGLWidget>
#include <QOpenGLContext>
#include <QOffscreenSurface>
#include <QMessageBox>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QHash>
#include <QTabWidget>
#include <cstdio>
#include <QCommandLineParser>

#include <clocale>

// True when an OpenGL context with the default format can be made current.
static bool openGlWorks() {
    QOpenGLContext ctx;
    if (!ctx.create())
        return false;
    QOffscreenSurface surface;
    surface.setFormat(ctx.format());
    surface.create();
    const bool ok = ctx.makeCurrent(&surface);
    if (ok)
        ctx.doneCurrent();
    return ok;
}

int main(int argc, char** argv) {
    // GL context for the mpv render API. Must be set BEFORE QApplication.
    // Ask for *desktop* OpenGL: on Wayland/EGL Qt otherwise tends to hand out
    // OpenGL ES, where CUDA/VA-API interop for 10-bit (P010) frames breaks and
    // renders as horizontal line garbage. KP_GL=gles forces ES for drivers
    // without desktop GL on EGL.
    {
        QSurfaceFormat fmt;
        const bool forceGles = qgetenv("KP_GL") == "gles";
        fmt.setRenderableType(forceGles ? QSurfaceFormat::OpenGLES
                                        : QSurfaceFormat::OpenGL);
        if (!forceGles) {
            fmt.setVersion(3, 3);
            fmt.setProfile(QSurfaceFormat::CoreProfile);
        }
        fmt.setDepthBufferSize(0);     // mpv needs neither; no QPainter on GL
        fmt.setStencilBufferSize(0);
        fmt.setSwapInterval(1);   // vsync
        QSurfaceFormat::setDefaultFormat(fmt);
    }

    QApplication app(argc, argv);

    // libmpv requires LC_NUMERIC="C"; Qt may set a locale from the environment,
    // so reset it after QApplication is constructed (and keep it reset).
    std::setlocale(LC_NUMERIC, "C");

    QCoreApplication::setApplicationName(QStringLiteral("KettlePlayer"));
    QCoreApplication::setOrganizationName(QStringLiteral("KettlePlayer"));
    QCoreApplication::setApplicationVersion(QStringLiteral(KP_VERSION));
    // Wayland compositors map windows to their .desktop file (and its Icon=)
    // through this name; the explicit icon covers desktops that use it.
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.NikosTsiligaridis.KettlePlayer"));
    {
        QIcon icon;
        for (int sz : {16, 24, 32, 48, 64, 128, 256})
            icon.addFile(QStringLiteral(":/icons/%1x%1/apps/kettleplayer.png").arg(sz), QSize(sz, sz));
        QApplication::setWindowIcon(icon);
    }

    kp::applyDarkTheme(app);

    // Parse our PotPlayer-style CLI (everything after the program name).
    QStringList args = app.arguments();
    if (!args.isEmpty())
        args.removeFirst();
    const kp::CliOptions opts = kp::parseCommandLine(args);

    // Single-instance: forward to a running instance unless /new.
    kp::SingleInstance single(QStringLiteral("kettleplayer"));
    if (!opts.newInstance && single.sendToRunning(args))
        return 0;   // handed off; the running window opens the content

    // Video is drawn with OpenGL; without it Qt crashes on the first paint
    // (Qt 6.4 does, e.g. when its Wayland EGL plugin is missing). Say so instead.
    if (QGuiApplication::platformName() != QLatin1String("offscreen") && !openGlWorks()) {
        QMessageBox::critical(nullptr, QStringLiteral("KettlePlayer"),
            QObject::tr("KettlePlayer can't start because OpenGL isn't available.\n\n"
                        "Video is drawn with OpenGL. Check that your graphics driver is installed."));
        return 1;
    }

    kp::MainWindow window;
    single.startServer();
    QObject::connect(&single, &kp::SingleInstance::messageReceived,
                     &window, &kp::MainWindow::handleRemoteOpen);

    // Desktop media integration (media keys, GNOME/KDE widgets).
    kp::MprisService mpris(window.player(), &window);

    window.show();
    window.applyCli(opts);

#ifdef KP_DEV_HOOKS
    // Test hook: KP_RUN_COMMANDS="toggle-fullscreen,toggle-playlist" dispatches
    // keymap command tokens shortly after startup (scripted UI checks).
    if (qEnvironmentVariableIsSet("KP_RUN_COMMANDS")) {
        const QStringList cmds = qEnvironmentVariable("KP_RUN_COMMANDS")
                                     .split(QLatin1Char(','), Qt::SkipEmptyParts);
        // Tokens run in order from 700 ms; "@<ms>" waits, "qa-key" posts a key
        // press into the app (exercises real input paths, e.g. cancelling).
        int at = 700;
        for (const QString& c : cmds) {
            if (c.startsWith(QLatin1Char('@'))) {
                at += c.mid(1).toInt();
                continue;
            }
            QTimer::singleShot(at, &window, [&window, c] {
                // "qa-dialog-key:Return" → that key into the open dialog's focused widget.
                if (c.startsWith(QLatin1String("qa-dialog-key:"))) {
                    const QKeyCombination k = QKeySequence::fromString(c.section(QLatin1Char(':'), 1))[0];
                    for (QWidget* w : QApplication::topLevelWidgets())
                        if (w != &window && w->isVisible() && w->inherits("QDialog")) {
                            QWidget* target = w->focusWidget() ? w->focusWidget() : w;
                            const QString text = (k.key() >= 0x20 && k.key() < 0x7f
                                                  && !(k.keyboardModifiers() & ~Qt::ShiftModifier))
                                ? QString(QChar(char16_t(k.key()))).toLower() : QString();   // so text fields type it
                            QCoreApplication::postEvent(target, new QKeyEvent(QEvent::KeyPress, k.key(),
                                                                              k.keyboardModifiers(), text));
                        }
                    return;
                }
                // "qa-focus-playlist": put keyboard focus in the playlist (as a click would).
                if (c == QLatin1String("qa-focus-playlist")) {
                    if (auto* list = window.findChild<QListWidget*>())
                        list->setFocus(Qt::MouseFocusReason);
                    return;
                }
                // "qa-focus-key:Space" → that key into whatever has focus (else the window).
                if (c.startsWith(QLatin1String("qa-focus-key:"))) {
                    const QKeyCombination k = QKeySequence::fromString(c.section(QLatin1Char(':'), 1))[0];
                    QWidget* target = QApplication::focusWidget() ? QApplication::focusWidget() : &window;
                    std::fprintf(stderr, "[kettle] key %s -> %s\n", qPrintable(c.section(QLatin1Char(':'), 1)),
                                 target->metaObject()->className());
                    QCoreApplication::postEvent(target, new QKeyEvent(QEvent::KeyPress, k.key(), k.keyboardModifiers()));
                    return;
                }
                // "qa-mouse:left|left2|middle|right|back|forward|wheelup|wheeldown|wheelleft|wheelright"
                // → that click (left2 = double-click) or wheel notch on the video.
                if (c.startsWith(QLatin1String("qa-mouse:"))) {
                    QWidget* video = window.findChild<QOpenGLWidget*>();
                    if (!video)
                        return;
                    const QString what = c.section(QLatin1Char(':'), 1);
                    const QPointF local(video->width() / 2.0, video->height() / 2.0);
                    const QPointF global = video->mapToGlobal(local);
                    auto send = [&](QEvent::Type t, Qt::MouseButton b) {
                        QMouseEvent e(t, local, global, b, t == QEvent::MouseButtonRelease ? Qt::NoButton : b,
                                      Qt::NoModifier);
                        QApplication::sendEvent(video, &e);
                    };
                    auto wheel = [&](QPoint delta) {
                        QWheelEvent e(local, global, QPoint(), delta, Qt::NoButton, Qt::NoModifier,
                                      Qt::NoScrollPhase, false);
                        QApplication::sendEvent(video, &e);
                    };
                    const QHash<QString, Qt::MouseButton> buttons{
                        {QStringLiteral("left"), Qt::LeftButton}, {QStringLiteral("left2"), Qt::LeftButton},
                        {QStringLiteral("middle"), Qt::MiddleButton}, {QStringLiteral("back"), Qt::BackButton},
                        {QStringLiteral("forward"), Qt::ForwardButton}};
                    if (buttons.contains(what)) {
                        const Qt::MouseButton b = buttons.value(what);
                        send(QEvent::MouseButtonPress, b);
                        send(QEvent::MouseButtonRelease, b);
                        if (what == QLatin1String("left2")) {
                            send(QEvent::MouseButtonDblClick, b);
                            send(QEvent::MouseButtonRelease, b);
                        }
                    } else if (what == QLatin1String("right")) {
                        QContextMenuEvent e(QContextMenuEvent::Mouse, local.toPoint(), global.toPoint());
                        QApplication::sendEvent(video, &e);
                    } else if (what == QLatin1String("wheelup")) { wheel({0, 120}); }
                    else if (what == QLatin1String("wheeldown")) { wheel({0, -120}); }
                    else if (what == QLatin1String("wheelleft")) { wheel({120, 0}); }
                    else if (what == QLatin1String("wheelright")) { wheel({-120, 0}); }
                    std::fprintf(stderr, "[kettle] mouse %s\n", qPrintable(what));
                    return;
                }
                // "qa-dialog-tab:5" → show that tab in the open dialog.
                if (c.startsWith(QLatin1String("qa-dialog-tab:"))) {
                    for (QWidget* w : QApplication::topLevelWidgets())
                        if (w != &window && w->isVisible())
                            if (auto* tabs = w->findChild<QTabWidget*>())
                                tabs->setCurrentIndex(c.section(QLatin1Char(':'), 1).toInt());
                    return;
                }
                if (c == QLatin1String("qa-key")) {
                    QCoreApplication::postEvent(&window, new QKeyEvent(QEvent::KeyPress, Qt::Key_A,
                                                                      Qt::NoModifier, QStringLiteral("a")));
                    return;
                }
                if (!window.runCommandToken(c))
                    std::fprintf(stderr, "[kettle] unknown command: %s\n", qPrintable(c));
            });
        }
    }

    // Test hook: KP_SNAPSHOT=/path.png [KP_SNAPSHOT_DELAY_MS=3000] renders this
    // window (including the GL video surface) to a PNG via QWidget::grab() and
    // quits. Independent of compositor focus/frame callbacks and of the display
    // being awake; captures only our own window.
    if (qEnvironmentVariableIsSet("KP_SNAPSHOT")) {
        const QString out = qEnvironmentVariable("KP_SNAPSHOT");
        const int delay = qEnvironmentVariableIsSet("KP_SNAPSHOT_DELAY_MS")
            ? qEnvironmentVariableIntValue("KP_SNAPSHOT_DELAY_MS") : 3000;
        QTimer::singleShot(delay, &window, [&window, out] {
            const bool ok = window.grab().save(out);
            std::fprintf(stderr, "[kettle] snapshot %s: %s\n", ok ? "saved" : "FAILED",
                         qPrintable(out));
            // Open dialogs too, as <out>-dialogN.png (our own windows only).
            int n = 0;
            for (QWidget* w : QApplication::topLevelWidgets()) {
                if (w == &window || !w->isVisible() || !w->isWindow() || w->inherits("QMenu"))
                    continue;
                QString p = out;
                p.insert(p.lastIndexOf(QLatin1Char('.')), QStringLiteral("-dialog%1").arg(++n));
                std::fprintf(stderr, "[kettle] snapshot %s: %s (%s)\n",
                             w->grab().save(p) ? "saved" : "FAILED", qPrintable(p),
                             qPrintable(w->windowTitle()));
            }
            QCoreApplication::quit();
        });
    }
#endif // KP_DEV_HOOKS

    return app.exec();
}

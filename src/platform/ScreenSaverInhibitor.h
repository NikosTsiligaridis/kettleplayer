// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

namespace kp {

class MpvWidget;

// Keeps the screen awake while video is actually playing. mpv only
// does this for its own windows; with the libmpv render API the embedding app
// must do it. Uses org.freedesktop.ScreenSaver Inhibit/UnInhibit (KDE, GNOME,
// most desktops). Inhibits when: video output active && not paused && not idle.
class ScreenSaverInhibitor : public QObject {
    Q_OBJECT
public:
    explicit ScreenSaverInhibitor(MpvWidget* mpv, QObject* parent = nullptr);
    ~ScreenSaverInhibitor() override;

    void setEnabled(bool on);            // user preference (default on)
    bool isInhibiting() const { return m_cookie != 0; }

    // Pure decision function (unit-tested).
    static bool shouldInhibit(bool enabled, bool paused, bool idle, bool hasVideo);

private slots:
    void onProperty(const QString& name, const QVariant& value);

private:
    void reevaluate();
    void inhibit();
    void release();

    bool m_enabled = true;
    bool m_paused = true;
    bool m_idle = true;
    bool m_hasVideo = false;
    uint m_cookie = 0;
    bool m_pending = false;
};

} // namespace kp

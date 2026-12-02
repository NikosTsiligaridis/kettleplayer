// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QOpenGLWidget>
#include <QVariant>
#include <atomic>
#include <QSet>
#include <QString>
#include <QStringList>

struct mpv_handle;
struct mpv_render_context;

namespace kp {

// QOpenGLWidget that embeds libmpv's render API. Owns the mpv handle and the
// GL render context. This is the low-level engine surface: everything higher
// (PlayerController, commands) goes through command()/setProperty()/property().
//
// Threading: libmpv fires its render-update and wakeup callbacks from its own
// threads; both are marshalled onto the GUI thread via queued signals.
class MpvWidget : public QOpenGLWidget {
    Q_OBJECT
public:
    explicit MpvWidget(QWidget* parent = nullptr);
    ~MpvWidget() override;

    // Fire-and-forget mpv command, e.g. {"loadfile", path} or {"cycle","pause"}.
    void command(const QStringList& args);

    void setProperty(const QString& name, const QVariant& value);
    QVariant property(const QString& name) const;           // may be invalid
    double propertyDouble(const QString& name, double fallback = 0.0) const;
    bool propertyBool(const QString& name, bool fallback = false) const;

    // Ask mpv to notify propertyChanged() whenever `name` changes.
    void observeProperty(const QString& name);

    bool isValid() const { return m_mpv != nullptr; }

signals:
    void fileLoaded();
    void endFile();
    void propertyChanged(const QString& name, const QVariant& value);
    void mpvMessage(const QString& text);   // log / warnings

protected:
    void initializeGL() override;
    void paintGL() override;

private slots:
    void maybeUpdate();     // queued from render-update callback
    void onMpvEvents();     // queued from wakeup callback

private:
    static void onUpdateStatic(void* ctx);
    static void onWakeupStatic(void* ctx);
    void handleEvent(void* event);

    mpv_handle* m_mpv = nullptr;
    mpv_render_context* m_renderCtx = nullptr;
    QSet<QString> m_observed;
    bool m_idle = true;

    // Render-loop diagnostics (KP_MPV_LOG set): printed once per second.
    bool m_diag = false;
    std::atomic<int> m_statUpdateCb{0};
    int m_statFrameFlag = 0;
    int m_statPaints = 0;
    qint64 m_statRenderNs = 0;
};

} // namespace kp

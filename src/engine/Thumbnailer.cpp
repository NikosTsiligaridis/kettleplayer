// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/Thumbnailer.h"

#include <QGuiApplication>
#include <QScreen>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QOffscreenSurface>
#include <QElapsedTimer>
#include <QHash>
#include <QDebug>
#include <atomic>
#include <cmath>
#include <memory>

#include <mpv/client.h>
#include <mpv/render_gl.h>

namespace kp {

// Lives on the Thumbnailer's thread; owns its GL context, FBO and mpv.
class ThumbnailWorker : public QObject {
    Q_OBJECT
public:
    ThumbnailWorker(QOffscreenSurface* surface, int pixelWidth)
        : m_surface(surface), m_pixelWidth(pixelWidth) {}
    ~ThumbnailWorker() override { shutdown(); }

    // Coalescing request slot (called cross-thread via the mutex).
    void post(double t) {
        QMutexLocker lock(&m_mutex);
        const bool idle = !m_hasPending;
        m_pendingT = t;
        m_hasPending = true;
        if (idle)
            QMetaObject::invokeMethod(this, &ThumbnailWorker::process, Qt::QueuedConnection);
    }

public slots:
    void open(const QString& path) {
        if (!ensureInit())
            return;
        m_cache.clear();
        m_path = path;
        m_loaded = false;
        if (path.isEmpty()) {
            const char* stop[] = {"stop", nullptr};
            mpv_command(m_mpv, stop);
            return;
        }
        const QByteArray p = path.toUtf8();
        const char* cmd[] = {"loadfile", p.constData(), nullptr};
        mpv_command(m_mpv, cmd);
        m_loaded = waitFor(MPV_EVENT_PLAYBACK_RESTART, 8000);
    }

    void shutdown() {
        if (m_ctx && m_surface)
            m_ctx->makeCurrent(m_surface);
        m_fbo.reset();
        if (m_render) mpv_render_context_free(m_render);
        m_render = nullptr;
        if (m_mpv) mpv_destroy(m_mpv);
        m_mpv = nullptr;
        if (m_ctx) m_ctx->doneCurrent();
        m_ctx.reset();
    }

signals:
    void ready(double seconds, const QImage& image);

private:
    void process() {
        double t;
        {
            QMutexLocker lock(&m_mutex);
            if (!m_hasPending) return;
            t = m_pendingT;
            m_hasPending = false;
        }
        if (!m_loaded || !m_render)
            return;
        const int key = static_cast<int>(std::floor(t));
        if (auto it = m_cache.constFind(key); it != m_cache.constEnd()) {
            emit ready(t, *it);
            return;
        }
        const QImage img = renderAt(key);
        if (!img.isNull()) {
            if (m_cache.size() > 400) m_cache.clear();
            m_cache.insert(key, img);
            emit ready(t, img);
        }
    }

    bool ensureInit() {
        if (m_mpv)
            return true;
        m_ctx = std::make_unique<QOpenGLContext>();
        m_ctx->setFormat(m_surface->format());
        if (!m_ctx->create() || !m_ctx->makeCurrent(m_surface)) {
            qWarning() << "thumbnailer: no GL context";
            m_ctx.reset();
            return false;
        }
        m_mpv = mpv_create();
        for (auto [k, v] : {std::pair{"vo", "libmpv"}, {"hwdec", "auto-safe"}, {"aid", "no"},
                            {"sid", "no"}, {"sub-auto", "no"}, {"pause", "yes"},
                            {"keep-open", "yes"}, {"hr-seek", "no"}, {"config", "no"},
                            {"load-scripts", "no"}, {"ytdl", "no"}, {"osd-level", "0"},
                            {"audio-display", "no"}, {"cache", "no"}})
            mpv_set_option_string(m_mpv, k, v);
        if (mpv_initialize(m_mpv) < 0) {
            mpv_destroy(m_mpv);
            m_mpv = nullptr;
            return false;
        }
        mpv_opengl_init_params gl{[](void*, const char* name) -> void* {
            auto* c = QOpenGLContext::currentContext();
            return c ? reinterpret_cast<void*>(c->getProcAddress(QByteArray(name))) : nullptr;
        }, nullptr};
        mpv_render_param params[]{
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
            {MPV_RENDER_PARAM_INVALID, nullptr}};
        if (mpv_render_context_create(&m_render, m_mpv, params) < 0) {
            m_render = nullptr;
            return false;
        }
        mpv_render_context_set_update_callback(m_render, [](void* self) {
            static_cast<ThumbnailWorker*>(self)->m_frameReady = true;
        }, this);
        return true;
    }

    bool waitFor(mpv_event_id id, int timeoutMs) {
        QElapsedTimer t; t.start();
        while (t.elapsed() < timeoutMs) {
            mpv_event* ev = mpv_wait_event(m_mpv, 0.05);
            if (ev->event_id == id) return true;
            if (ev->event_id == MPV_EVENT_END_FILE) return false;
        }
        return false;
    }

    QImage renderAt(int seconds) {
        m_ctx->makeCurrent(m_surface);
        const QByteArray ts = QByteArray::number(seconds);
        const char* seek[] = {"seek", ts.constData(), "absolute+keyframes", nullptr};
        m_frameReady = false;
        if (mpv_command(m_mpv, seek) < 0 || !waitFor(MPV_EVENT_PLAYBACK_RESTART, 3000))
            return {};
        // Wait for the frame to reach the VO, then render it.
        QElapsedTimer t; t.start();
        while (t.elapsed() < 1500) {
            if (m_frameReady.exchange(false)
                && (mpv_render_context_update(m_render) & MPV_RENDER_UPDATE_FRAME))
                break;
            mpv_wait_event(m_mpv, 0.01);
        }
        double dw = 16, dh = 9;
        mpv_get_property(m_mpv, "dwidth", MPV_FORMAT_DOUBLE, &dw);
        mpv_get_property(m_mpv, "dheight", MPV_FORMAT_DOUBLE, &dh);
        const int w = m_pixelWidth;
        const int h = std::max(1, static_cast<int>(std::lround(w * dh / std::max(1.0, dw))));
        if (!m_fbo || m_fbo->size() != QSize(w, h))
            m_fbo = std::make_unique<QOpenGLFramebufferObject>(QSize(w, h));
        mpv_opengl_fbo target{static_cast<int>(m_fbo->handle()), w, h, 0};
        int flip = 0;
        mpv_render_param rp[]{{MPV_RENDER_PARAM_OPENGL_FBO, &target},
                              {MPV_RENDER_PARAM_FLIP_Y, &flip},
                              {MPV_RENDER_PARAM_INVALID, nullptr}};
        mpv_render_context_render(m_render, rp);
        m_ctx->functions()->glFinish();
        return m_fbo->toImage(false).convertToFormat(QImage::Format_RGB32);
    }

    QOffscreenSurface* m_surface;
    int m_pixelWidth;
    std::unique_ptr<QOpenGLContext> m_ctx;
    std::unique_ptr<QOpenGLFramebufferObject> m_fbo;
    mpv_handle* m_mpv = nullptr;
    mpv_render_context* m_render = nullptr;
    std::atomic<bool> m_frameReady{false};
    QString m_path;
    bool m_loaded = false;
    QHash<int, QImage> m_cache;
    QMutex m_mutex;
    double m_pendingT = 0;
    bool m_hasPending = false;
};

Thumbnailer::Thumbnailer(QObject* parent) : QObject(parent) {
    m_surface = new QOffscreenSurface();
    m_surface->setFormat(QSurfaceFormat::defaultFormat());
    m_surface->create();                              // GUI thread, as Qt requires
    // Render at the highest scale of any screen so the preview is sharp everywhere.
    qreal dpr = 1.0;
    for (const QScreen* s : QGuiApplication::screens())
        dpr = std::max(dpr, s->devicePixelRatio());
    m_worker = new ThumbnailWorker(m_surface, static_cast<int>(m_width * dpr));
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &ThumbnailWorker::ready, this, &Thumbnailer::ready, Qt::QueuedConnection);
    m_thread.setObjectName(QStringLiteral("thumbnailer"));
    m_thread.start();
}

Thumbnailer::~Thumbnailer() {
    QMetaObject::invokeMethod(m_worker, &ThumbnailWorker::shutdown, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
    delete m_surface;
}

void Thumbnailer::setFile(const QString& localPath) {
    QMetaObject::invokeMethod(m_worker, [w = m_worker, localPath] { w->open(localPath); },
                              Qt::QueuedConnection);
}

void Thumbnailer::request(double seconds) {
    m_worker->post(seconds);
}

} // namespace kp

#include "Thumbnailer.moc"

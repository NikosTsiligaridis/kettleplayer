// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/MpvWidget.h"


#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QElapsedTimer>
#include <QTimer>
#include <QWindow>
#include <QSurfaceFormat>
#include <QMetaObject>
#include <QDebug>

#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <cstring>
#include <stdexcept>

namespace kp {

static void* getProcAddress(void* /*ctx*/, const char* name) {
    QOpenGLContext* glctx = QOpenGLContext::currentContext();
    if (!glctx)
        return nullptr;
    return reinterpret_cast<void*>(glctx->getProcAddress(QByteArray(name)));
}

// Convert an mpv_node to a QVariant (scalars + arrays/maps enough for our use).
static QVariant nodeToVariant(const mpv_node* node) {
    switch (node->format) {
    case MPV_FORMAT_STRING: return QString::fromUtf8(node->u.string);
    case MPV_FORMAT_FLAG:   return node->u.flag != 0;
    case MPV_FORMAT_INT64:  return static_cast<qlonglong>(node->u.int64);
    case MPV_FORMAT_DOUBLE: return node->u.double_;
    case MPV_FORMAT_NODE_ARRAY: {
        QVariantList list;
        for (int i = 0; i < node->u.list->num; ++i)
            list << nodeToVariant(&node->u.list->values[i]);
        return list;
    }
    case MPV_FORMAT_NODE_MAP: {
        QVariantMap map;
        for (int i = 0; i < node->u.list->num; ++i)
            map.insert(QString::fromUtf8(node->u.list->keys[i]),
                       nodeToVariant(&node->u.list->values[i]));
        return map;
    }
    default:
        return QVariant();
    }
}

MpvWidget::MpvWidget(QWidget* parent) : QOpenGLWidget(parent) {
    m_mpv = mpv_create();
    if (!m_mpv) {
        qWarning() << "KettlePlayer: failed to create mpv context";
        return;
    }

    // --- Core playback options ----------------------------------------------
    mpv_set_option_string(m_mpv, "vo", "libmpv");
    mpv_set_option_string(m_mpv, "hwdec", "auto-safe");   // HW decode + SW fallback
    mpv_set_option_string(m_mpv, "gpu-api", "opengl");
    mpv_set_option_string(m_mpv, "keep-open", "yes");     // don't auto-close at EOF
    mpv_set_option_string(m_mpv, "idle", "yes");
    mpv_set_option_string(m_mpv, "osc", "no");            // we draw our own UI
    mpv_set_option_string(m_mpv, "input-default-bindings", "no");
    mpv_set_option_string(m_mpv, "input-vo-keyboard", "no");
    mpv_set_option_string(m_mpv, "config", "no");
    mpv_set_option_string(m_mpv, "ytdl", "yes");          // URL support via yt-dlp
    mpv_set_option_string(m_mpv, "sub-auto", "fuzzy");    // sidecar autoload
    mpv_set_option_string(m_mpv, "screenshot-directory", "~/Pictures");

    // Engine log level for diagnostics: KP_MPV_LOG=v (or debug/info/warn).
    const QByteArray logLevel = qEnvironmentVariableIsSet("KP_MPV_LOG")
        ? qgetenv("KP_MPV_LOG") : QByteArray("warn");
    mpv_request_log_messages(m_mpv, logLevel.constData());

    if (mpv_initialize(m_mpv) < 0) {
        qWarning() << "KettlePlayer: mpv_initialize failed";
        mpv_destroy(m_mpv);
        m_mpv = nullptr;
        return;
    }

    mpv_set_wakeup_callback(m_mpv, &MpvWidget::onWakeupStatic, this);

    m_diag = qEnvironmentVariableIsSet("KP_DIAG");
    if (m_diag) {
        auto* t = new QTimer(this);
        connect(t, &QTimer::timeout, this, [this] {
            const qreal dpr = devicePixelRatioF();
            qWarning().noquote() << QStringLiteral(
                "[kettle] 1s: updCb=%1 frames=%2 paints=%3 avgRender=%4ms widget=%5x%6 "
                "fbo=%7x%8 | pos=%9 vo-frames-shown=%10 drops=%11 delayed=%12")
                .arg(m_statUpdateCb.exchange(0)).arg(m_statFrameFlag).arg(m_statPaints)
                .arg(m_statPaints ? m_statRenderNs / 1e6 / m_statPaints : 0.0, 0, 'f', 1)
                .arg(width()).arg(height())
                .arg(int(width() * dpr)).arg(int(height() * dpr))
                .arg(propertyDouble(QStringLiteral("time-pos")), 0, 'f', 2)
                .arg(property(QStringLiteral("estimated-frame-number")).toString())
                .arg(property(QStringLiteral("frame-drop-count")).toString())
                .arg(property(QStringLiteral("vo-delayed-frame-count")).toString());
            m_statFrameFlag = 0; m_statPaints = 0; m_statRenderNs = 0;
        });
        t->start(1000);
    }

    // Properties the UI reacts to (info overlay, transport state).
    for (const char* p : {"pause", "time-pos", "duration", "volume", "mute",
                          "speed", "track-list", "media-title",
                          "hwdec-current", "video-params", "eof-reached", "idle-active"}) {
        observeProperty(QString::fromUtf8(p));
    }
    // Idle screen (PotPlayer-style logo) while nothing is loaded.
    connect(this, &MpvWidget::propertyChanged, this, [this](const QString& n, const QVariant& v) {
        if (n == QLatin1String("idle-active") && v.toBool() != m_idle) {
            m_idle = v.toBool();
            update();
        }
    });
}

MpvWidget::~MpvWidget() {
    makeCurrent();
    if (m_renderCtx)
        mpv_render_context_free(m_renderCtx);
    m_renderCtx = nullptr;
    if (m_mpv)
        mpv_destroy(m_mpv);
    m_mpv = nullptr;
}

// ---- GL lifecycle -----------------------------------------------------------
void MpvWidget::initializeGL() {
    if (!m_mpv)
        return;

    if (qEnvironmentVariableIsSet("KP_GLINFO")) {
        const QSurfaceFormat f = context()->format();
        qWarning().noquote() << QStringLiteral(
            "[kettle] GL context: %1 %2.%3 profile=%4 rgba=%5/%6/%7/%8 widget-fbo-dpr=%9")
            .arg(context()->isOpenGLES() ? QStringLiteral("GLES") : QStringLiteral("GL"))
            .arg(f.majorVersion()).arg(f.minorVersion()).arg(int(f.profile()))
            .arg(f.redBufferSize()).arg(f.greenBufferSize()).arg(f.blueBufferSize())
            .arg(f.alphaBufferSize()).arg(devicePixelRatioF());
        if (const QSurfaceFormat wf = window()->windowHandle()
                ? window()->windowHandle()->format() : QSurfaceFormat(); true)
            qWarning().noquote() << QStringLiteral("[kettle] window surface rgba=%1/%2/%3/%4")
                .arg(wf.redBufferSize()).arg(wf.greenBufferSize())
                .arg(wf.blueBufferSize()).arg(wf.alphaBufferSize());
    }

    mpv_opengl_init_params glInit{};
    glInit.get_proc_address = &getProcAddress;
    glInit.get_proc_address_ctx = nullptr;

    // NOTE: deliberately NOT enabling MPV_RENDER_PARAM_ADVANCED_CONTROL. In that
    // mode libmpv requires that the render thread never makes synchronous calls
    // into the core (deadlock risk), but a QOpenGLWidget renders on the GUI
    // thread, which reads/sets properties synchronously all the time. Matches
    // mpv's official Qt example; the only loss is direct rendering for
    // software decode.
    mpv_render_param params[]{
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };

    if (mpv_render_context_create(&m_renderCtx, m_mpv, params) < 0) {
        qWarning() << "KettlePlayer: failed to create mpv render context";
        m_renderCtx = nullptr;
        return;
    }
    mpv_render_context_set_update_callback(m_renderCtx,
                                           &MpvWidget::onUpdateStatic, this);
}

void MpvWidget::paintGL() {
    if (m_idle || !m_renderCtx) {
        // Nothing loaded: clear to the idle colour; the logo is drawn by the
        // raster IdleScreen overlay (no QPainter inside mpv's GL context).
        auto* gl = context()->functions();
        gl->glClearColor(0x12 / 255.f, 0x12 / 255.f, 0x12 / 255.f, 1.f);
        gl->glClear(GL_COLOR_BUFFER_BIT);
        return;
    }

    // Same rounding Qt uses for the widget's FBO (QSize * qreal → qRound);
    // truncating instead is off by a pixel at fractional scale factors.
    const QSize px = size() * devicePixelRatioF();
    mpv_opengl_fbo fbo{};
    fbo.fbo = static_cast<int>(defaultFramebufferObject());
    fbo.w = px.width();
    fbo.h = px.height();

    int flipY = 1;
    // Don't let libmpv sleep inside render() until the frame's display time.
    // Measured at 4K60: blocking cost ~8 ms of every 16.7 ms frame on the GUI
    // thread; non-blocking renders in ~0.6 ms with identical frame delivery
    // (60/s, no drops). mpv still picks the current frame; Qt's vsync paces it.
    int blockForTarget = 0;
    mpv_render_param params[]{
        {MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
        {MPV_RENDER_PARAM_FLIP_Y, &flipY},
        {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &blockForTarget},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    QElapsedTimer t;
    if (m_diag) t.start();
    mpv_render_context_render(m_renderCtx, params);
    if (m_diag) { ++m_statPaints; m_statRenderNs += t.nsecsElapsed(); }
}

// ---- Static callbacks (mpv threads) → queued to GUI thread ------------------
void MpvWidget::onUpdateStatic(void* ctx) {
    auto* self = static_cast<MpvWidget*>(ctx);
    ++self->m_statUpdateCb;
    QMetaObject::invokeMethod(self, "maybeUpdate", Qt::QueuedConnection);
}

void MpvWidget::onWakeupStatic(void* ctx) {
    auto* self = static_cast<MpvWidget*>(ctx);
    QMetaObject::invokeMethod(self, "onMpvEvents", Qt::QueuedConnection);
}

void MpvWidget::maybeUpdate() {
    if (!m_renderCtx)
        return;
    const uint64_t flags = mpv_render_context_update(m_renderCtx);
    if (flags & MPV_RENDER_UPDATE_FRAME) {
        if (m_diag) ++m_statFrameFlag;
        update();
    }
}

void MpvWidget::onMpvEvents() {
    if (!m_mpv)
        return;
    while (true) {
        mpv_event* ev = mpv_wait_event(m_mpv, 0);
        if (ev->event_id == MPV_EVENT_NONE)
            break;
        handleEvent(ev);
    }
}

void MpvWidget::handleEvent(void* event) {
    auto* ev = static_cast<mpv_event*>(event);
    switch (ev->event_id) {
    case MPV_EVENT_FILE_LOADED:
        emit fileLoaded();
        break;
    case MPV_EVENT_END_FILE:
        emit endFile();
        break;
    case MPV_EVENT_PROPERTY_CHANGE: {
        auto* prop = static_cast<mpv_event_property*>(ev->data);
        QVariant value;
        switch (prop->format) {
        case MPV_FORMAT_DOUBLE:
            value = *static_cast<double*>(prop->data); break;
        case MPV_FORMAT_FLAG:
            value = (*static_cast<int*>(prop->data) != 0); break;
        case MPV_FORMAT_STRING:
            value = QString::fromUtf8(*static_cast<char**>(prop->data)); break;
        case MPV_FORMAT_NODE:
            value = nodeToVariant(static_cast<mpv_node*>(prop->data)); break;
        default:
            break;
        }
        emit propertyChanged(QString::fromUtf8(prop->name), value);
        break;
    }
    case MPV_EVENT_LOG_MESSAGE: {
        auto* msg = static_cast<mpv_event_log_message*>(ev->data);
        emit mpvMessage(QStringLiteral("[%1] %2").arg(QString::fromUtf8(msg->prefix),
                                                     QString::fromUtf8(msg->text).trimmed()));
        break;
    }
    default:
        break;
    }
}

// ---- Command / property surface --------------------------------------------
void MpvWidget::command(const QStringList& args) {
    if (!m_mpv || args.isEmpty())
        return;
    QList<QByteArray> store;
    store.reserve(args.size());
    for (const QString& a : args)
        store << a.toUtf8();
    std::vector<const char*> argv;
    argv.reserve(store.size() + 1);
    for (const QByteArray& b : store)
        argv.push_back(b.constData());
    argv.push_back(nullptr);
    mpv_command_async(m_mpv, 0, argv.data());
}

void MpvWidget::setProperty(const QString& name, const QVariant& value) {
    if (!m_mpv)
        return;
    const QByteArray key = name.toUtf8();
    switch (value.typeId()) {
    case QMetaType::Bool: {
        int flag = value.toBool() ? 1 : 0;
        mpv_set_property(m_mpv, key.constData(), MPV_FORMAT_FLAG, &flag);
        break;
    }
    case QMetaType::Double:
    case QMetaType::Float: {
        double d = value.toDouble();
        mpv_set_property(m_mpv, key.constData(), MPV_FORMAT_DOUBLE, &d);
        break;
    }
    case QMetaType::Int:
    case QMetaType::LongLong: {
        int64_t n = value.toLongLong();
        mpv_set_property(m_mpv, key.constData(), MPV_FORMAT_INT64, &n);
        break;
    }
    default: {
        const QByteArray v = value.toString().toUtf8();
        const char* s = v.constData();
        mpv_set_property(m_mpv, key.constData(), MPV_FORMAT_STRING, &s);
        break;
    }
    }
}

QVariant MpvWidget::property(const QString& name) const {
    if (!m_mpv)
        return {};
    mpv_node node;
    if (mpv_get_property(m_mpv, name.toUtf8().constData(),
                         MPV_FORMAT_NODE, &node) < 0)
        return {};
    const QVariant v = nodeToVariant(&node);
    mpv_free_node_contents(&node);
    return v;
}

double MpvWidget::propertyDouble(const QString& name, double fallback) const {
    const QVariant v = property(name);
    bool ok = false;
    const double d = v.toDouble(&ok);
    return ok ? d : fallback;
}

bool MpvWidget::propertyBool(const QString& name, bool fallback) const {
    const QVariant v = property(name);
    return v.isValid() ? v.toBool() : fallback;
}

void MpvWidget::observeProperty(const QString& name) {
    // Several widgets observe the same properties; register each only once so
    // mpv doesn't deliver duplicate change events.
    if (!m_mpv || m_observed.contains(name))
        return;
    m_observed.insert(name);
    mpv_observe_property(m_mpv, 0, name.toUtf8().constData(), MPV_FORMAT_NODE);
}

} // namespace kp

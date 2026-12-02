// SPDX-License-Identifier: GPL-3.0-or-later
//
// kp-render-probe — render one video frame through the same libmpv OpenGL render
// path the player uses, into an OFFSCREEN framebuffer, and save it as PNG.
// Needs no visible window or running compositor frame callbacks, so rendering
// can be verified headlessly (e.g. with the display asleep) and in CI.
//
//   kp-render-probe <media> <seconds> <hwdec> <out.png> [width height]
//   KP_GL=gles  → use an OpenGL ES context instead of desktop GL 3.3 core
//
// Prints the decoder actually used (hwdec-current) and the video format.

#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOffscreenSurface>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QSurfaceFormat>
#include <QElapsedTimer>
#include <QImage>
#include <cstdio>
#include <clocale>
#include <atomic>

#include <mpv/client.h>
#include <mpv/render_gl.h>

static std::atomic<bool> g_update{false};

static void* procAddr(void*, const char* name) {
    QOpenGLContext* c = QOpenGLContext::currentContext();
    return c ? reinterpret_cast<void*>(c->getProcAddress(QByteArray(name))) : nullptr;
}

static QString strProp(mpv_handle* h, const char* name) {
    char* s = mpv_get_property_string(h, name);
    QString out = s ? QString::fromUtf8(s) : QStringLiteral("(none)");
    mpv_free(s);
    return out;
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: %s <media> <seconds> <hwdec> <out.png> [w h]\n", argv[0]);
        return 2;
    }
    const bool gles = qgetenv("KP_GL") == "gles";
    QSurfaceFormat fmt;
    fmt.setRenderableType(gles ? QSurfaceFormat::OpenGLES : QSurfaceFormat::OpenGL);
    if (!gles) { fmt.setVersion(3, 3); fmt.setProfile(QSurfaceFormat::CoreProfile); }
    QSurfaceFormat::setDefaultFormat(fmt);

    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");

    const QByteArray media = argv[1];
    const QByteArray start = argv[2];
    const QByteArray hwdec = argv[3];
    const QString out = QString::fromLocal8Bit(argv[4]);
    const int w = argc > 6 ? std::atoi(argv[5]) : 1920;
    const int h = argc > 6 ? std::atoi(argv[6]) : 1080;

    QOpenGLContext ctx;
    ctx.setFormat(fmt);
    if (!ctx.create()) { std::fprintf(stderr, "GL context creation failed\n"); return 1; }
    QOffscreenSurface surf;
    surf.setFormat(ctx.format());
    surf.create();
    if (!ctx.makeCurrent(&surf)) { std::fprintf(stderr, "makeCurrent failed\n"); return 1; }
    std::printf("GL: %s %d.%d\n", ctx.isOpenGLES() ? "GLES" : "GL",
                ctx.format().majorVersion(), ctx.format().minorVersion());

    QOpenGLFramebufferObject fbo(QSize(w, h));   // GL_RGBA8

    mpv_handle* mpv = mpv_create();
    mpv_set_option_string(mpv, "vo", "libmpv");
    mpv_set_option_string(mpv, "hwdec", hwdec.constData());
    mpv_set_option_string(mpv, "pause", "yes");
    mpv_set_option_string(mpv, "start", start.constData());
    mpv_set_option_string(mpv, "aid", "no");
    // KP_PROBE_SUB=<file.srt> loads and shows that subtitle (checks subtitle drawing).
    const QByteArray probeSub = qgetenv("KP_PROBE_SUB");
    if (probeSub.isEmpty()) {
        mpv_set_option_string(mpv, "sid", "no");
    } else {
        mpv_set_option_string(mpv, "sub-files", probeSub.constData());
        mpv_set_option_string(mpv, "sid", "1");
    }
    mpv_set_option_string(mpv, "sub-auto", "no");
    mpv_set_option_string(mpv, "keep-open", "yes");
    mpv_set_option_string(mpv, "config", "no");
    if (qEnvironmentVariableIsSet("KP_MPV_LOG"))
        mpv_request_log_messages(mpv, qgetenv("KP_MPV_LOG").constData());
    if (mpv_initialize(mpv) < 0) { std::fprintf(stderr, "mpv_initialize failed\n"); return 1; }

    mpv_opengl_init_params gl{&procAddr, nullptr};
    mpv_render_param cp[]{
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpv_render_context* rc = nullptr;
    if (mpv_render_context_create(&rc, mpv, cp) < 0) {
        std::fprintf(stderr, "render context creation failed\n"); return 1;
    }
    mpv_render_context_set_update_callback(rc, [](void*) { g_update = true; }, nullptr);

    const char* cmd[] = {"loadfile", media.constData(), nullptr};
    mpv_command(mpv, cmd);

    bool restarted = false;
    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 20000) {
        mpv_event* ev = mpv_wait_event(mpv, 0.01);
        if (ev->event_id == MPV_EVENT_LOG_MESSAGE) {
            auto* m = static_cast<mpv_event_log_message*>(ev->data);
            std::fprintf(stderr, "[%s] %s", m->prefix, m->text);
        } else if (ev->event_id == MPV_EVENT_PLAYBACK_RESTART) {
            restarted = true;
        } else if (ev->event_id == MPV_EVENT_END_FILE) {
            std::fprintf(stderr, "file ended before a frame was rendered\n"); return 1;
        }
        if (!g_update.exchange(false))
            continue;
        const uint64_t flags = mpv_render_context_update(rc);
        if (!(flags & MPV_RENDER_UPDATE_FRAME) || !restarted)
            continue;

        mpv_opengl_fbo target{static_cast<int>(fbo.handle()), w, h, 0};
        int flip = 0;   // FBO readback is already top-down via toImage()
        mpv_render_param rp[]{
            {MPV_RENDER_PARAM_OPENGL_FBO, &target},
            {MPV_RENDER_PARAM_FLIP_Y, &flip},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        mpv_render_context_render(rc, rp);
        ctx.functions()->glFinish();

        std::printf("hwdec-current: %s\n", qPrintable(strProp(mpv, "hwdec-current")));
        std::printf("video-format: %s  pos=%s\n", qPrintable(strProp(mpv, "video-format")),
                    qPrintable(strProp(mpv, "time-pos")));
        const bool ok = fbo.toImage(false).save(out);
        std::printf("%s %s\n", ok ? "wrote" : "FAILED to write", qPrintable(out));
        mpv_render_context_free(rc);
        mpv_destroy(mpv);
        return ok ? 0 : 1;
    }
    std::fprintf(stderr, "timed out waiting for a frame\n");
    return 1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QImage>
#include <QString>
#include <QThread>
#include <QMutex>

class QOffscreenSurface;

namespace kp {

class ThumbnailWorker;

// Seek-bar preview frames (PotPlayer "Show thumbnail previews on navigation
// bar"). A second, hidden libmpv instance on its own thread decodes the
// nearest keyframe and renders it offscreen through OpenGL. Requests are
// coalesced: while one frame is being made, only the most recent hover
// position is kept. Results are cached per file (by whole second).
class Thumbnailer : public QObject {
    Q_OBJECT
public:
    explicit Thumbnailer(QObject* parent = nullptr);
    ~Thumbnailer() override;

    void setFile(const QString& localPath);   // empty = disable
    void request(double seconds);              // thread-safe, coalesced
    int width() const { return m_width; }

signals:
    void ready(double seconds, const QImage& image);   // delivered on the GUI thread

private:
    QThread m_thread;
    QOffscreenSurface* m_surface = nullptr;    // must be created on the GUI thread
    ThumbnailWorker* m_worker = nullptr;
    int m_width = 240;                         // logical px of the preview
};

} // namespace kp

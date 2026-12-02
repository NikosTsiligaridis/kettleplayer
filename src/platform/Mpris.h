// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QVariantMap>
#include <QStringList>

class QWidget;

namespace kp {

class PlayerController;

// MPRIS2 service: exposes KettlePlayer to the desktop so media keys and
// GNOME/KDE media widgets can control it and show the current title.
//   bus name: org.mpris.MediaPlayer2.kettleplayer
//   object:   /org/mpris/MediaPlayer2
class MprisService : public QObject {
    Q_OBJECT
public:
    MprisService(PlayerController* player, QWidget* window, QObject* parent = nullptr);

    PlayerController* player() const { return m_player; }
    QWidget* window() const { return m_window; }

    // Push a PropertiesChanged signal for the Player interface.
    void emitPlayerPropertiesChanged(const QVariantMap& changed);

private slots:
    void onPlayStateChanged(bool paused);
    void onPositionChanged(double pos, double duration);

private:
    PlayerController* m_player;
    QWidget* m_window;
    double m_duration = 0.0;
};

// --- org.mpris.MediaPlayer2 (root) ------------------------------------------
class MprisRootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes)
public:
    explicit MprisRootAdaptor(MprisService* s);
    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("KettlePlayer"); }
    QString desktopEntry() const { return QStringLiteral("io.github.NikosTsiligaridis.KettlePlayer"); }
    QStringList supportedUriSchemes() const;
    QStringList supportedMimeTypes() const;
public slots:
    void Raise();
    void Quit();
private:
    MprisService* m_s;
};

// --- org.mpris.MediaPlayer2.Player ------------------------------------------
class MprisPlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(double MinimumRate READ minimumRate)
    Q_PROPERTY(double MaximumRate READ maximumRate)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(bool CanGoNext READ canControl)
    Q_PROPERTY(bool CanGoPrevious READ canControl)
    Q_PROPERTY(bool CanPlay READ canControl)
    Q_PROPERTY(bool CanPause READ canControl)
    Q_PROPERTY(bool CanSeek READ canControl)
    Q_PROPERTY(bool CanControl READ canControl)
public:
    explicit MprisPlayerAdaptor(MprisService* s);

    QString playbackStatus() const;
    double rate() const;
    void setRate(double r);
    double minimumRate() const { return 0.1; }
    double maximumRate() const { return 100.0; }
    QVariantMap metadata() const;
    double volume() const;
    void setVolume(double v);
    qlonglong position() const;
    bool canControl() const { return true; }

public slots:
    void Next();
    void Previous();
    void Pause();
    void PlayPause();
    void Stop();
    void Play();
    void Seek(qlonglong offsetUs);
    void SetPosition(const QDBusObjectPath& trackId, qlonglong posUs);
    void OpenUri(const QString& uri);

signals:
    void Seeked(qlonglong positionUs);

private:
    MprisService* m_s;
};

} // namespace kp

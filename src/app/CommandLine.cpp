// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/CommandLine.h"

#include <QStringView>
#include <QFileInfo>
#include <QSet>
#include <QUrl>

namespace kp {

std::optional<double> parseTimeSpec(const QString& s) {
    const QString t = s.trimmed();
    if (t.isEmpty())
        return std::nullopt;

    // Bare seconds (may be fractional): "1800" or "1800.5"
    if (!t.contains(QLatin1Char(':'))) {
        bool ok = false;
        const double v = t.toDouble(&ok);
        return ok ? std::optional<double>(v) : std::nullopt;
    }

    // hh:mm:ss(.ms) or mm:ss(.ms)
    const QStringList parts = t.split(QLatin1Char(':'));
    if (parts.size() < 2 || parts.size() > 3)
        return std::nullopt;

    double total = 0.0;
    for (const QString& p : parts) {
        bool ok = false;
        const double v = p.toDouble(&ok);
        if (!ok || v < 0)
            return std::nullopt;
        total = total * 60.0 + v;
    }
    return total;
}

// Is "/name" or "/name=value" one of our PotPlayer-compatible switches?
static bool isKnownSwitch(const QString& arg) {
    static const QSet<QString> known = {
        QStringLiteral("add"), QStringLiteral("insert"), QStringLiteral("autoplay"),
        QStringLiteral("clipboard"), QStringLiteral("new"), QStringLiteral("current"),
        QStringLiteral("sort"), QStringLiteral("randomize"), QStringLiteral("seek"),
        QStringLiteral("volume"), QStringLiteral("title"), QStringLiteral("sub"),
        QStringLiteral("aud"), QStringLiteral("user_agent"), QStringLiteral("referer"),
        QStringLiteral("headers"), QStringLiteral("same"), QStringLiteral("filedlg"),
        QStringLiteral("urldlg"), QStringLiteral("folderdlg"),
    };
    QString name = arg.mid(1);                 // drop leading '/'
    const int eq = name.indexOf(QLatin1Char('='));
    if (eq >= 0)
        name = name.left(eq);
    return known.contains(name.toLower());
}

// Split "/key=value" or "/key" where value may be quoted.
static QString unquote(QString v) {
    if (v.size() >= 2 && v.startsWith(QLatin1Char('"')) && v.endsWith(QLatin1Char('"')))
        v = v.mid(1, v.size() - 2);
    return v;
}

CliOptions parseCommandLine(const QStringList& args) {
    CliOptions o;

    for (const QString& raw : args) {
        QString arg = raw;

        // PotPlayer uses "/switch", but on Linux every absolute path also starts
        // with '/'. Only treat a token as a switch when its name is a known
        // switch AND it isn't an existing path on disk.
        const bool isSwitch =
            arg.startsWith(QStringLiteral("config=")) ||
            (arg.startsWith(QLatin1Char('/')) && isKnownSwitch(arg) &&
             !QFileInfo::exists(arg));

        if (arg == QStringLiteral("-")) {          // stdin pipe
            o.content << arg;
            continue;
        }

        if (!isSwitch) {
            // Desktop launchers (Exec=… %U) pass local files as file:// URLs;
            // use plain paths so folder queueing, resume and recent work.
            if (arg.startsWith(QStringLiteral("file://"))) {
                const QString local = QUrl(arg).toLocalFile();
                if (!local.isEmpty())
                    arg = local;
            }
            o.content << arg;
            continue;
        }

        // Normalise: strip leading '/', split on first '='.
        QString key = arg;
        QString value;
        const int eq = arg.indexOf(QLatin1Char('='));
        if (eq >= 0) {
            key = arg.left(eq);
            value = unquote(arg.mid(eq + 1));
        }
        if (key.startsWith(QLatin1Char('/')))
            key = key.mid(1);
        key = key.toLower();

        if (key == QStringLiteral("add")) o.append = true;
        else if (key == QStringLiteral("insert")) o.insertNext = true;
        else if (key == QStringLiteral("autoplay")) o.autoplayLast = true;
        else if (key == QStringLiteral("clipboard")) o.fromClipboard = true;
        else if (key == QStringLiteral("new")) o.newInstance = true;
        else if (key == QStringLiteral("current")) o.useExisting = true;
        else if (key == QStringLiteral("sort")) o.sort = true;
        else if (key == QStringLiteral("randomize")) o.randomize = true;
        else if (key == QStringLiteral("seek")) o.seekSeconds = parseTimeSpec(value);
        else if (key == QStringLiteral("volume")) {
            bool ok = false;
            const int v = value.toInt(&ok);
            if (ok) o.volume = v;
        }
        else if (key == QStringLiteral("title")) o.title = value;
        else if (key == QStringLiteral("sub")) o.subtitles << value;
        else if (key == QStringLiteral("aud")) o.externalAudio << value;
        else if (key == QStringLiteral("user_agent")) o.userAgent = value;
        else if (key == QStringLiteral("referer")) o.referer = value;
        else if (key == QStringLiteral("headers")) o.headers = value;
        else if (key == QStringLiteral("config")) o.preset = value;
        // Unknown switches are ignored (forward-compatible).
    }

    return o;
}

} // namespace kp

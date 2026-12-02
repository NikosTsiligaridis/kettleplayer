// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>
#include <optional>

namespace kp {

// Parsed command line (a Linux-faithful subset of PotPlayer's
// CmdLine contract). Switches use the same spellings (/add, /seek=, ...).
struct CliOptions {
    QStringList content;          // files, folders, URLs, or "-" for stdin
    bool append = false;          // /add
    bool insertNext = false;      // /insert
    bool autoplayLast = false;    // /autoplay
    bool fromClipboard = false;   // /clipboard
    bool newInstance = false;     // /new
    bool useExisting = false;     // /current
    bool sort = false;            // /sort
    bool randomize = false;       // /randomize

    std::optional<double> seekSeconds;   // /seek=hh:mm:ss.ms | seconds
    std::optional<int> volume;           // /volume=NN
    QString title;                       // /title=
    QStringList subtitles;               // /sub= (repeatable)
    QStringList externalAudio;           // /aud= (repeatable)
    QString userAgent;                   // /user_agent=
    QString referer;                     // /referer=
    QString headers;                     // /headers=
    QString preset;                      // config=NAME

    bool wantsStdin() const { return content.contains(QStringLiteral("-")); }
};

// Parse argv-style tokens (excluding the program name).
CliOptions parseCommandLine(const QStringList& args);

// Parse "hh:mm:ss.ms", "mm:ss", or bare seconds into seconds. Returns nullopt
// on malformed input.
std::optional<double> parseTimeSpec(const QString& s);

} // namespace kp

// SPDX-License-Identifier: GPL-3.0-or-later
#include "subs/SrtCues.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace kp {

namespace {
constexpr double kEps = 0.05;          // spans closer than this are joined
constexpr double kCutWindow = 1.0;     // a cue ending this close to the chunk end was cut
constexpr double kMinKeep = 5.0;       // never re-do less than this (no endless loop)
} // namespace

QString srtTimestamp(double seconds) {
    const qint64 ms = std::max<qint64>(0, std::llround(seconds * 1000.0));
    return QStringLiteral("%1:%2:%3,%4")
        .arg(ms / 3600000, 2, 10, QLatin1Char('0'))
        .arg(ms / 60000 % 60, 2, 10, QLatin1Char('0'))
        .arg(ms / 1000 % 60, 2, 10, QLatin1Char('0'))
        .arg(ms % 1000, 3, 10, QLatin1Char('0'));
}

QString formatSrt(const QList<Cue>& cues) {
    QString out;
    int n = 0;
    for (const Cue& c : cues)
        out += QStringLiteral("%1\n%2 --> %3\n%4\n\n")
                   .arg(++n).arg(srtTimestamp(c.start), srtTimestamp(c.end), c.text);
    return out;
}

WhisperChunk parseWhisperReply(const QByteArray& json, double chunkStart, double chunkEnd) {
    WhisperChunk r;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        r.error = QStringLiteral("Unexpected reply from whisper-server");
        return r;
    }
    const QJsonObject o = doc.object();
    if (o.contains(QStringLiteral("error"))) {
        r.error = o.value(QStringLiteral("error")).toString();
        return r;
    }
    r.ok = true;
    r.language = o.value(QStringLiteral("language")).toString();
    static const QRegularExpression nonSpeech(QStringLiteral(R"(^[\[\(\*♪].*[\]\)\*♪]$)"));
    for (const QJsonValue& v : o.value(QStringLiteral("segments")).toArray()) {
        const QJsonObject s = v.toObject();
        const QString text = s.value(QStringLiteral("text")).toString().simplified();
        if (text.isEmpty() || nonSpeech.match(text).hasMatch())
            continue;
        Cue c;
        c.start = chunkStart + s.value(QStringLiteral("start")).toDouble();
        c.end = std::min(chunkEnd, chunkStart + s.value(QStringLiteral("end")).toDouble());
        if (c.end <= c.start)
            c.end = std::min(chunkEnd, c.start + 1.0);
        c.text = text;
        r.cues.append(c);
    }
    return r;
}

QList<QPair<double, double>> parseVadSegments(const QByteArray& output, double offset) {
    static const QRegularExpression re(
        QStringLiteral(R"(Speech segment \d+: start = ([0-9.]+), end = ([0-9.]+))"));
    QList<QPair<double, double>> out;
    auto it = re.globalMatch(QString::fromUtf8(output));
    while (it.hasNext()) {
        const auto m = it.next();
        const double a = m.captured(1).toDouble() / 100.0;
        const double b = m.captured(2).toDouble() / 100.0;
        if (b > a)
            out.append({offset + a, offset + b});
    }
    return out;
}

void clipCuesToSpeech(QList<Cue>& cues, const QList<QPair<double, double>>& speech) {
    QList<Cue> out;
    for (Cue c : cues) {
        double first = -1;
        double last = -1;
        for (const auto& [a, b] : speech) {
            if (b <= c.start || a >= c.end)
                continue;                            // no overlap
            if (first < 0) first = a;
            last = b;
        }
        if (first < 0)
            continue;                                // nothing was said here
        c.start = std::max(c.start, first);
        c.end = std::min(c.end, last);
        if (c.end > c.start)
            out.append(c);
    }
    cues = out;
}

void tidyCues(QList<Cue>& cues) {
    static const QRegularExpression wordChar(QStringLiteral(R"([\p{L}\p{N}])"));
    QList<Cue> out;
    for (const Cue& c : cues) {
        if (!c.text.contains(wordChar))
            continue;
        if (!out.isEmpty()) {
            Cue& prev = out.last();
            const bool shortOne = (c.end - c.start) < 1.2 || (prev.end - prev.start) < 1.2;
            if (shortOne && c.start - prev.end < 0.3 && prev.text.size() + c.text.size() < 80) {
                prev.text += QLatin1Char(' ') + c.text;
                prev.end = c.end;
                continue;
            }
        }
        out.append(c);
    }
    for (int i = 0; i < out.size(); ++i) {
        Cue& c = out[i];
        double end = std::min(c.end, c.start + 1.0 + 0.1 * c.text.size());   // ~10 chars/s
        if (i + 1 < out.size())
            end = std::min(end, out[i + 1].start);
        c.end = std::max(end, std::min(c.start + 0.8, i + 1 < out.size() ? out[i + 1].start : c.start + 0.8));
    }
    cues = out;
}

double settleChunk(QList<Cue>& cues, double chunkStart, double chunkEnd, bool mediaEnds) {
    if (mediaEnds || cues.isEmpty())
        return chunkEnd;
    const Cue& last = cues.last();
    if (last.end >= chunkEnd - kCutWindow && last.start >= chunkStart + kMinKeep) {
        const double resume = last.start;
        cues.removeLast();
        return resume;
    }
    return chunkEnd;
}

double firstMissedSpeech(const QList<Cue>& cues, const QList<QPair<double, double>>& speech,
                         double from, double to, double minGap) {
    for (const auto& [a0, b0] : speech) {
        double a = std::max(a0, from);
        const double b = std::min(b0, to);
        // Walk this speech region, skipping the parts cues cover (cues are in time order).
        for (const Cue& c : cues) {
            if (c.end <= a || c.start >= b)
                continue;
            if (c.start - a >= minGap)
                return a;
            a = std::max(a, c.end);
        }
        if (b - a >= minGap)
            return a;
    }
    return to;
}

void dropBoundaryRepeat(const QList<Cue>& existing, QList<Cue>& fresh, double from) {
    if (fresh.isEmpty())
        return;
    const Cue* prev = nullptr;
    for (const Cue& c : existing)
        if (c.start < from && (!prev || c.start > prev->start))
            prev = &c;
    if (!prev || fresh.first().start - prev->end > 2.0)
        return;
    auto norm = [](const QString& w) {
        QString n = w.toLower();
        n.remove(QRegularExpression(QStringLiteral(R"([^\p{L}\p{N}']+)")));
        return n;
    };
    const QStringList before = prev->text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QStringList after = fresh.first().text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (qsizetype k = std::min<qsizetype>({5, before.size(), after.size()}); k >= 2; --k) {
        bool same = true;
        for (qsizetype i = 0; i < k && same; ++i)
            same = norm(before[before.size() - k + i]) == norm(after[i]);
        if (same) {
            after.remove(0, k);
            if (after.isEmpty())
                fresh.removeFirst();
            else
                fresh.first().text = after.join(QLatin1Char(' '));
            return;
        }
    }
}

void mergeCues(QList<Cue>& all, const QList<Cue>& fresh, double from, double to) {
    all.erase(std::remove_if(all.begin(), all.end(),
                             [&](const Cue& c) { return c.start >= from - 1e-6 && c.start < to; }),
              all.end());
    all.append(fresh);
    std::stable_sort(all.begin(), all.end(), [](const Cue& a, const Cue& b) { return a.start < b.start; });
}

void Coverage::add(double from, double to) {
    if (to <= from)
        return;
    m_spans.append({from, to});
    std::sort(m_spans.begin(), m_spans.end());
    QList<QPair<double, double>> merged;
    for (const auto& s : m_spans) {
        if (!merged.isEmpty() && s.first <= merged.last().second + kEps)
            merged.last().second = std::max(merged.last().second, s.second);
        else
            merged.append(s);
    }
    m_spans = merged;
}

double Coverage::nextGap(double t) const {
    for (const auto& s : m_spans)
        if (t >= s.first - kEps && t < s.second)
            t = s.second;   // spans are merged and sorted: one pass is enough
    return t;
}

double Coverage::nextCovered(double t, double limit) const {
    for (const auto& s : m_spans)
        if (s.first > t)
            return std::min(s.first, limit);
    return limit;
}

QString languageCodeForWhisperName(const QString& name) {
    const QString n = name.trimmed().toLower();
    if (n.isEmpty())
        return QStringLiteral("und");
    if (n.size() <= 3 && !QLocale(n).name().startsWith(QLatin1Char('C')))
        return n;                                       // already a code
    for (int l = QLocale::Abkhazian; l <= QLocale::LastLanguage; ++l) {
        const auto lang = QLocale::Language(l);
        if (QLocale::languageToString(lang).toLower() == n) {
            const QString code = QLocale::languageToCode(lang, QLocale::ISO639Part1);
            return code.isEmpty() ? QLocale::languageToCode(lang) : code;
        }
    }
    return QStringLiteral("und");
}

} // namespace kp

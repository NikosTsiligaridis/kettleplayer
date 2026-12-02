// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/NaturalCompare.h"

namespace kp {

NaturalCompare::NaturalCompare() {
    m_text.setCaseSensitivity(Qt::CaseInsensitive);
    m_text.setNumericMode(false);
}

int NaturalCompare::operator()(QStringView a, QStringView b) const {
    qsizetype i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const bool da = a[i].isDigit(), db = b[j].isDigit();
        qsizetype ei = i, ej = j;
        while (ei < a.size() && a[ei].isDigit() == da) ++ei;
        while (ej < b.size() && b[ej].isDigit() == db) ++ej;
        const QStringView ra = a.sliced(i, ei - i), rb = b.sliced(j, ej - j);
        int c = 0;
        if (da && db) {
            // Compare by value: strip leading zeros, longer is bigger, then digit by digit.
            qsizetype za = 0, zb = 0;
            while (za < ra.size() - 1 && ra[za] == u'0') ++za;
            while (zb < rb.size() - 1 && rb[zb] == u'0') ++zb;
            const QStringView na = ra.sliced(za), nb = rb.sliced(zb);
            c = na.size() != nb.size() ? (na.size() < nb.size() ? -1 : 1)
                                       : (na.compare(nb) < 0 ? -1 : na.compare(nb) > 0 ? 1 : 0);
        } else if (da != db) {
            c = da ? -1 : 1;                       // numbers before text, as file managers do
        } else {
            c = m_text.compare(ra, rb);
        }
        if (c != 0)
            return c;
        i = ei;
        j = ej;
    }
    if (i < a.size() || j < b.size())
        return i < a.size() ? 1 : -1;              // prefix first
    return a.compare(b, Qt::CaseSensitive);   // stable tie-break ("a" vs "A", "01" vs "1")
}

} // namespace kp

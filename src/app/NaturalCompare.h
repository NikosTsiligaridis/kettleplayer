// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QCollator>
#include <QString>

namespace kp {

// "ep2" < "ep10": digit runs compare by value, text runs case-insensitively in
// the user's language. Done by hand because QCollator's numeric mode silently
// does nothing without ICU / under the C locale (seen on Ubuntu 24.04).
class NaturalCompare {
public:
    NaturalCompare();
    int operator()(QStringView a, QStringView b) const;   // <0, 0, >0
    bool less(QStringView a, QStringView b) const { return (*this)(a, b) < 0; }

private:
    QCollator m_text;
};

} // namespace kp

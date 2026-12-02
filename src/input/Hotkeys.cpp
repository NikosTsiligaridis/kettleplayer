// SPDX-License-Identifier: GPL-3.0-or-later
#include "input/Hotkeys.h"

#include <QKeyEvent>
#include <QKeySequence>

namespace kp {

void Hotkeys::loadDefaults() {
    m_map.clear();
    int n = 0;
    const KeyBinding* table = defaultKeymap(&n);
    for (int i = 0; i < n; ++i) {
        const Command cmd = commandFromToken(QString::fromLatin1(table[i].token));
        if (cmd != Command::None)
            bind(QString::fromLatin1(table[i].key), cmd);
    }
}

void Hotkeys::bind(const QString& portableKey, Command cmd) {
    // Normalise through QKeySequence so "ctrl+right" == "Ctrl+Right".
    const QKeySequence seq(portableKey, QKeySequence::PortableText);
    const QString norm = seq.toString(QKeySequence::PortableText);
    if (!norm.isEmpty())
        m_map.insert(norm, cmd);
}

void Hotkeys::rebind(Command cmd, const QString& portableKey) {
    // Drop existing keys for this command, then bind the new one.
    for (auto it = m_map.begin(); it != m_map.end(); ) {
        if (it.value() == cmd)
            it = m_map.erase(it);
        else
            ++it;
    }
    if (!portableKey.isEmpty())
        bind(portableKey, cmd);
}

void Hotkeys::applyOverrides(const QHash<QString, QString>& tokenToKey) {
    for (auto it = tokenToKey.constBegin(); it != tokenToKey.constEnd(); ++it) {
        const Command cmd = commandFromToken(it.key());
        if (cmd != Command::None)
            rebind(cmd, it.value());
    }
}

Command Hotkeys::commandForEvent(const QKeyEvent* event) const {
    int key = event->key();
    if (key == Qt::Key_unknown || key == 0)
        return Command::None;

    // Ignore bare modifier presses.
    if (key == Qt::Key_Control || key == Qt::Key_Shift ||
        key == Qt::Key_Alt || key == Qt::Key_Meta)
        return Command::None;

    const QKeySequence seq(event->keyCombination());
    const QString norm = seq.toString(QKeySequence::PortableText);
    const Command exact = m_map.value(norm, Command::None);
    if (exact != Command::None)
        return exact;

    // Qt reports Shift+. as Shift+> (the shifted symbol), so bindings written
    // as "Shift+." (PotPlayer's audio sync) would never match. Map the symbol
    // back to its unshifted key, as on a US keyboard, and try again.
    const Qt::KeyboardModifiers mods = event->modifiers();
    if (mods & Qt::ShiftModifier) {
        const int base = unshiftedKey(key);
        if (base != key) {
            const QKeySequence alt(QKeyCombination(mods, Qt::Key(base)));
            return m_map.value(alt.toString(QKeySequence::PortableText), Command::None);
        }
    }
    return Command::None;
}

int Hotkeys::unshiftedKey(int key) {
    switch (key) {
    case Qt::Key_Greater:      return Qt::Key_Period;
    case Qt::Key_Less:         return Qt::Key_Comma;
    case Qt::Key_Question:     return Qt::Key_Slash;
    case Qt::Key_Colon:        return Qt::Key_Semicolon;
    case Qt::Key_QuoteDbl:     return Qt::Key_Apostrophe;
    case Qt::Key_BraceLeft:    return Qt::Key_BracketLeft;
    case Qt::Key_BraceRight:   return Qt::Key_BracketRight;
    case Qt::Key_Bar:          return Qt::Key_Backslash;
    case Qt::Key_Underscore:   return Qt::Key_Minus;
    case Qt::Key_Plus:         return Qt::Key_Equal;
    case Qt::Key_AsciiTilde:   return Qt::Key_QuoteLeft;
    case Qt::Key_Exclam:       return Qt::Key_1;
    case Qt::Key_At:           return Qt::Key_2;
    case Qt::Key_NumberSign:   return Qt::Key_3;
    case Qt::Key_Dollar:       return Qt::Key_4;
    case Qt::Key_Percent:      return Qt::Key_5;
    case Qt::Key_AsciiCircum:  return Qt::Key_6;
    case Qt::Key_Ampersand:    return Qt::Key_7;
    case Qt::Key_Asterisk:     return Qt::Key_8;
    case Qt::Key_ParenLeft:    return Qt::Key_9;
    case Qt::Key_ParenRight:   return Qt::Key_0;
    default:                   return key;
    }
}

} // namespace kp

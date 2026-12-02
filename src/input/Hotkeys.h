// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/CommandId.h"

#include <QHash>
#include <QString>

class QKeyEvent;

namespace kp {

// Maps key chords to commands. Defaults follow PotPlayer's shortcuts (see
// KeymapDefault.cpp); the user's own bindings merge on top of these.
class Hotkeys {
public:
    Hotkeys() { loadDefaults(); }

    void loadDefaults();
    void bind(const QString& portableKey, Command cmd);

    // Apply user overrides: each {command-token → key} rebinds that
    // command to the new key, removing its previous bindings.
    void applyOverrides(const QHash<QString, QString>& tokenToKey);
    void rebind(Command cmd, const QString& portableKey);

    // Resolve a key event to a command (Command::None if unbound).
    Command commandForEvent(const QKeyEvent* event) const;

    const QHash<QString, Command>& bindings() const { return m_map; }

private:
    static int unshiftedKey(int key);   // '>' → '.', '?' → '/', … (US layout)
    QHash<QString, Command> m_map;   // key: QKeySequence portable text
};

// Default bindings as (portable-key, command-token) rows. Defined in
// KeymapDefault.cpp so the table stays readable and editable.
struct KeyBinding { const char* key; const char* token; };
const KeyBinding* defaultKeymap(int* count);

} // namespace kp

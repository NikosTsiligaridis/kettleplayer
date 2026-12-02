// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

namespace kp {

// Moves a file to the user's trash (restorable from the file manager). Inside
// a Flatpak this goes through the desktop's Trash portal: Qt's own trash would
// land in the sandbox's private data folder, where the user never sees it.
// Never deletes outright; returns false if the file can't be trashed.
bool moveToTrash(const QString& path);

bool runningInFlatpak();

} // namespace kp

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class QApplication;

namespace kp {

// Apply KettlePlayer's cohesive dark theme (Fusion base + dark palette + QSS
// accents) across every window and dialog.
void applyDarkTheme(QApplication& app);

} // namespace kp

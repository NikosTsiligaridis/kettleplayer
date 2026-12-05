// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDialog>

class QCheckBox;
class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QLineEdit;
class QTabWidget;
class QTableWidget;
class QKeySequenceEdit;

namespace kp {

class ConfigStore;
class Hotkeys;

// Preferences window (F5). A left-tree-style tabbed dialog exposing the
// settings that have a home in ConfigStore, plus a read-only keyboard map.
// Applied live and persisted on OK/Apply.
class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    PreferencesDialog(ConfigStore* config, const Hotkeys* hotkeys, QWidget* parent = nullptr);

    enum Tab { PlaybackTab, VideoTab, SubtitlesTab, CaptureTab, KeyboardTab, MouseTab };
    void setCurrentTab(Tab tab);

signals:
    void settingsApplied();   // MainWindow re-applies live mpv/player settings
    void keymapChanged();     // MainWindow reloads Hotkeys

private:
    void load();
    void apply();
    QTabWidget* m_tabs = nullptr;
    QWidget* buildPlayback();
    QWidget* buildVideo();
    QWidget* buildSubtitles();
    QWidget* buildCapture();
    QWidget* buildKeyboard();
    QWidget* buildMouse();
    QList<QComboBox*> m_mouseCombos;   // one per mouseSlots() entry, same order
    void fillKeyTable();
    void assignSelectedKey();

    ConfigStore* m_config;
    const Hotkeys* m_hotkeys;

    QCheckBox* m_remember = nullptr;
    QCheckBox* m_noScreensaver = nullptr;
    QCheckBox* m_thumbs = nullptr;
    QCheckBox* m_tray = nullptr;
    QComboBox* m_folderMode = nullptr;
    QSpinBox* m_seekSmall = nullptr;
    QSpinBox* m_seekMed = nullptr;
    QSpinBox* m_seekLarge = nullptr;
    QSpinBox* m_seekMouse = nullptr;
    QCheckBox* m_seekKeyframes = nullptr;
    QCheckBox* m_dragWindow = nullptr;
    QComboBox* m_hwdec = nullptr;
    QDoubleSpinBox* m_subScale = nullptr;
    QLineEdit* m_subLangs = nullptr;
    QLineEdit* m_osKey = nullptr;
    QComboBox* m_whisperModel = nullptr;
    QComboBox* m_whisperLang = nullptr;
    QLineEdit* m_shotDir = nullptr;
    QTableWidget* m_keyTable = nullptr;
    QKeySequenceEdit* m_keyEdit = nullptr;
};

} // namespace kp

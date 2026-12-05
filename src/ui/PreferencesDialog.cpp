// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/PreferencesDialog.h"
#include "app/ConfigStore.h"
#include "input/Hotkeys.h"

#include <QTabWidget>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QFileDialog>
#include <QKeySequenceEdit>
#include <QMessageBox>
#include <algorithm>
#include <QLocale>
#include "subs/WhisperModels.h"

namespace kp {

PreferencesDialog::PreferencesDialog(ConfigStore* config, const Hotkeys* hotkeys,
                                     QWidget* parent)
    : QDialog(parent), m_config(config), m_hotkeys(hotkeys) {
    setWindowTitle(tr("Preferences"));
    resize(560, 460);

    auto* tabs = new QTabWidget(this);
    m_tabs = tabs;
    tabs->addTab(buildPlayback(), tr("Playback"));
    tabs->addTab(buildVideo(), tr("Video"));
    tabs->addTab(buildSubtitles(), tr("Subtitles"));
    tabs->addTab(buildCapture(), tr("Capture"));
    tabs->addTab(buildKeyboard(), tr("Keyboard"));
    tabs->addTab(buildMouse(), tr("Mouse"));

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply,
        this);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { apply(); accept(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked,
            this, [this] { apply(); });

    auto* lay = new QVBoxLayout(this);
    lay->addWidget(tabs, 1);
    lay->addWidget(buttons);

    load();
}

void PreferencesDialog::setCurrentTab(Tab tab) {
    m_tabs->setCurrentIndex(int(tab));
}

QWidget* PreferencesDialog::buildPlayback() {
    auto* w = new QWidget(this);
    auto* f = new QFormLayout(w);
    m_remember = new QCheckBox(tr("Remember playback position per file"), w);
    f->addRow(m_remember);
    m_noScreensaver = new QCheckBox(tr("Prevent screen saver during video playback"), w);
    f->addRow(m_noScreensaver);
    m_thumbs = new QCheckBox(tr("Show thumbnail previews on the seek bar (local files)"), w);
    f->addRow(m_thumbs);
    m_tray = new QCheckBox(tr("Show a tray icon and minimize to the tray"), w);
    f->addRow(m_tray);
    m_folderMode = new QComboBox(w);
    m_folderMode->addItems({tr("Add only the opened file"),
                            tr("Also add similar files from its folder"),
                            tr("Also add all media files from its folder")});
    f->addRow(tr("When a file is opened:"), m_folderMode);
    m_seekSmall = new QSpinBox(w); m_seekSmall->setRange(1, 3600); m_seekSmall->setSuffix(tr(" s"));
    m_seekMed = new QSpinBox(w);   m_seekMed->setRange(1, 3600);   m_seekMed->setSuffix(tr(" s"));
    m_seekLarge = new QSpinBox(w); m_seekLarge->setRange(1, 7200); m_seekLarge->setSuffix(tr(" s"));
    f->addRow(tr("Seek step (arrows):"), m_seekSmall);
    f->addRow(tr("Seek step (Ctrl+arrows):"), m_seekMed);
    f->addRow(tr("Seek step (Shift+arrows):"), m_seekLarge);
    m_seekMouse = new QSpinBox(w); m_seekMouse->setRange(1, 3600); m_seekMouse->setSuffix(tr(" s"));
    m_seekMouse->setToolTip(tr("Used by mouse actions set to Seek backward / forward (Mouse tab)"));
    f->addRow(tr("Seek step (mouse):"), m_seekMouse);
    m_seekKeyframes = new QCheckBox(tr("Jump to keyframe (faster, but not to the exact time)"), w);
    m_seekKeyframes->setToolTip(tr("Arrow-key and mouse jumps land on the nearest keyframe, which "
                                   "can be several seconds away from the step you set."));
    f->addRow(m_seekKeyframes);
    return w;
}

QWidget* PreferencesDialog::buildVideo() {
    auto* w = new QWidget(this);
    auto* f = new QFormLayout(w);
    m_hwdec = new QComboBox(w);
    m_hwdec->addItems({QStringLiteral("auto-safe"), QStringLiteral("auto"),
                       QStringLiteral("vaapi"), QStringLiteral("nvdec"),
                       QStringLiteral("vulkan"), QStringLiteral("no")});
    f->addRow(tr("Hardware decoding:"), m_hwdec);
    f->addRow(new QLabel(tr("“auto-safe” is recommended; “no” forces software decode."), w));
    return w;
}

QWidget* PreferencesDialog::buildSubtitles() {
    auto* w = new QWidget(this);
    auto* f = new QFormLayout(w);
    m_subScale = new QDoubleSpinBox(w);
    m_subScale->setRange(0.2, 4.0);
    m_subScale->setSingleStep(0.1);
    f->addRow(tr("Default subtitle size:"), m_subScale);

    // Online download
    m_subLangs = new QLineEdit(w);
    m_subLangs->setPlaceholderText(QStringLiteral("en, el"));
    f->addRow(tr("Download languages:"), m_subLangs);
    m_osKey = new QLineEdit(w);
    m_osKey->setEchoMode(QLineEdit::Password);        // not shown on screen / in screenshots
    m_osKey->setPlaceholderText(tr("not set"));
    f->addRow(tr("OpenSubtitles API key:"), m_osKey);
    auto* help = new QLabel(tr("Free: create an account at "
                               "<a href=\"https://www.opensubtitles.com/api\">opensubtitles.com/api</a>, "
                               "add an API consumer in your profile and paste its key here. "
                               "It is stored only in your KettlePlayer settings."), w);
    help->setWordWrap(true);
    help->setOpenExternalLinks(true);
    f->addRow(help);

    // Whisper speech-to-subtitles
    m_whisperModel = new QComboBox(w);
    for (const WhisperModel& m : whisperModels())
        m_whisperModel->addItem(QStringLiteral("%1 (%2)%3").arg(m.label, formatBytes(m.bytes),
                                    whisperModelInstalled(m.id) ? tr(" — downloaded") : QString()),
                                m.id);
    f->addRow(tr("Whisper model:"), m_whisperModel);
    m_whisperLang = new QComboBox(w);
    m_whisperLang->addItem(tr("Detect automatically"), QString());
    QList<QPair<QString, QString>> langs;
    for (const char* code : {"en", "el", "de", "fr", "es", "it", "pt", "nl", "sv", "no", "da", "fi",
                             "pl", "cs", "ro", "hu", "bg", "sr", "hr", "ru", "uk", "tr", "ar",
                             "he", "hi", "ja", "ko", "zh"}) {
        const QString c = QString::fromLatin1(code);
        langs.append({QLocale::languageToString(QLocale(c).language()), c});
    }
    std::sort(langs.begin(), langs.end());
    for (const auto& [name, code] : langs)
        m_whisperLang->addItem(QStringLiteral("%1 (%2)").arg(name, code), code);
    f->addRow(tr("Spoken language:"), m_whisperLang);
    auto* wHelp = new QLabel(tr("Subtitles → Generate with Whisper turns speech into subtitles while "
                                "you watch, on your graphics card when possible. Larger models are "
                                "more accurate but slower and need a one-time download."), w);
    wHelp->setWordWrap(true);
    f->addRow(wHelp);
    return w;
}

// Mouse actions on the video, like PotPlayer's Preferences → Mouse.
QWidget* PreferencesDialog::buildMouse() {
    auto* w = new QWidget(this);
    auto* v = new QVBoxLayout(w);
    v->addWidget(new QLabel(tr("What each mouse button and wheel direction does on the video:"), w));
    auto* f = new QFormLayout;
    for (const MouseSlotInfo& i : mouseSlots()) {
        auto* combo = new QComboBox(w);
        for (const MouseAction& a : mouseActions())
            combo->addItem(a.label, a.token);
        m_mouseCombos << combo;
        f->addRow(i.label + QLatin1Char(':'), combo);
    }
    v->addLayout(f);
    m_dragWindow = new QCheckBox(tr("Drag the window by holding the video"), w);
    m_dragWindow->setToolTip(tr("Hold the left button on the video and move the mouse "
                                "(not in fullscreen or when maximized)"));
    v->addWidget(m_dragWindow);
    auto* reset = new QPushButton(tr("Reset to Defaults"), w);
    connect(reset, &QPushButton::clicked, this, [this] {
        m_dragWindow->setChecked(true);
        const auto& slots_ = mouseSlots();
        for (int i = 0; i < slots_.size(); ++i)
            m_mouseCombos[i]->setCurrentIndex(std::max(0, m_mouseCombos[i]->findData(slots_[i].defaultToken)));
    });
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    row->addWidget(reset);
    v->addLayout(row);
    v->addStretch(1);
    return w;
}

QWidget* PreferencesDialog::buildCapture() {
    auto* w = new QWidget(this);
    auto* f = new QFormLayout(w);
    auto* row = new QWidget(w);
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    m_shotDir = new QLineEdit(row);
    auto* browse = new QPushButton(tr("Browse…"), row);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Screenshot Folder"));
        if (!d.isEmpty()) m_shotDir->setText(d);
    });
    h->addWidget(m_shotDir, 1);
    h->addWidget(browse);
    f->addRow(tr("Screenshot folder:"), row);
    return w;
}

QWidget* PreferencesDialog::buildKeyboard() {
    auto* w = new QWidget(this);
    auto* lay = new QVBoxLayout(w);
    lay->addWidget(new QLabel(tr("Select a command, press a new shortcut below, and Assign:"), w));

    m_keyTable = new QTableWidget(w);
    m_keyTable->setColumnCount(2);
    m_keyTable->setHorizontalHeaderLabels({tr("Key"), tr("Command")});
    m_keyTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_keyTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_keyTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_keyTable->setSelectionMode(QAbstractItemView::SingleSelection);
    lay->addWidget(m_keyTable, 1);

    auto* row = new QHBoxLayout();
    m_keyEdit = new QKeySequenceEdit(w);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    m_keyEdit->setMaximumSequenceLength(1);   // older Qt: only the first chord is used
#endif
    auto* assign = new QPushButton(tr("Assign to selected"), w);
    auto* resetAll = new QPushButton(tr("Reset all keys"), w);
    connect(assign, &QPushButton::clicked, this, &PreferencesDialog::assignSelectedKey);
    connect(resetAll, &QPushButton::clicked, this, [this] {
        m_config->clearUserBindings();
        emit keymapChanged();
        fillKeyTable();
    });
    row->addWidget(m_keyEdit, 1);
    row->addWidget(assign);
    row->addWidget(resetAll);
    lay->addLayout(row);

    fillKeyTable();
    return w;
}

void PreferencesDialog::fillKeyTable() {
    const auto& b = m_hotkeys->bindings();
    m_keyTable->setRowCount(static_cast<int>(b.size()));
    int r = 0;
    for (auto it = b.constBegin(); it != b.constEnd(); ++it, ++r) {
        m_keyTable->setItem(r, 0, new QTableWidgetItem(it.key()));
        QString token;
        for (auto t = commandTokens().constBegin(); t != commandTokens().constEnd(); ++t)
            if (t.value() == it.value()) { token = t.key(); break; }
        auto* cmdItem = new QTableWidgetItem(token);
        cmdItem->setData(Qt::UserRole, token);   // stable handle for remap
        m_keyTable->setItem(r, 1, cmdItem);
    }
    m_keyTable->sortItems(1);
}

void PreferencesDialog::assignSelectedKey() {
    const int r = m_keyTable->currentRow();
    if (r < 0) {
        QMessageBox::information(this, tr("Assign Shortcut"),
                                tr("Select a command row first."));
        return;
    }
    const QString token = m_keyTable->item(r, 1)->data(Qt::UserRole).toString();
    const QKeySequence typed = m_keyEdit->keySequence();
    const QKeySequence seq = typed.isEmpty() ? QKeySequence() : QKeySequence(typed[0]);   // one chord
    if (token.isEmpty() || seq.isEmpty())
        return;
    m_config->setUserBinding(token, seq.toString(QKeySequence::PortableText));
    emit keymapChanged();      // MainWindow reloads m_hotkeys (direct connection)
    fillKeyTable();            // re-read effective bindings
    m_keyEdit->clear();
}

void PreferencesDialog::load() {
    m_remember->setChecked(m_config->rememberPositions());
    m_noScreensaver->setChecked(m_config->preventScreensaver());
    m_thumbs->setChecked(m_config->seekThumbnails());
    m_tray->setChecked(m_config->trayIcon());
    m_folderMode->setCurrentIndex(m_config->folderMode());
    m_seekSmall->setValue(m_config->seekSmall());
    m_seekMed->setValue(m_config->seekMedium());
    m_seekLarge->setValue(m_config->seekLarge());
    m_seekMouse->setValue(m_config->seekMouse());
    m_seekKeyframes->setChecked(m_config->seekKeyframes());
    m_dragWindow->setChecked(m_config->dragWindowByVideo());
    m_hwdec->setCurrentText(m_config->hwdecMode());
    m_subScale->setValue(m_config->defaultSubScale());
    m_subLangs->setText(m_config->subtitleLanguages().join(QStringLiteral(", ")));
    m_osKey->setText(m_config->openSubtitlesApiKey());
    m_whisperModel->setCurrentIndex(std::max(0, m_whisperModel->findData(m_config->whisperModel())));
    m_whisperLang->setCurrentIndex(std::max(0, m_whisperLang->findData(m_config->whisperLanguage())));
    m_shotDir->setText(m_config->screenshotDir());
    const auto& slots_ = mouseSlots();
    for (int i = 0; i < slots_.size(); ++i)
        m_mouseCombos[i]->setCurrentIndex(
            std::max(0, m_mouseCombos[i]->findData(m_config->mouseAction(slots_[i].slot))));
}

void PreferencesDialog::apply() {
    m_config->setRememberPositions(m_remember->isChecked());
    m_config->setPreventScreensaver(m_noScreensaver->isChecked());
    m_config->setSeekThumbnails(m_thumbs->isChecked());
    m_config->setTrayIcon(m_tray->isChecked());
    m_config->setFolderMode(m_folderMode->currentIndex());
    m_config->setSeekSteps(m_seekSmall->value(), m_seekMed->value(), m_seekLarge->value());
    m_config->setSeekMouse(m_seekMouse->value());
    m_config->setSeekKeyframes(m_seekKeyframes->isChecked());
    m_config->setDragWindowByVideo(m_dragWindow->isChecked());
    m_config->setHwdecMode(m_hwdec->currentText());
    m_config->setDefaultSubScale(m_subScale->value());
    m_config->setSubtitleLanguages(m_subLangs->text().split(QLatin1Char(','), Qt::SkipEmptyParts));
    m_config->setOpenSubtitlesApiKey(m_osKey->text());
    m_config->setWhisperModel(m_whisperModel->currentData().toString());
    m_config->setWhisperLanguage(m_whisperLang->currentData().toString());
    m_config->setScreenshotDir(m_shotDir->text());
    const auto& slots_ = mouseSlots();
    for (int i = 0; i < slots_.size(); ++i)
        m_config->setMouseAction(slots_[i].slot, m_mouseCombos[i]->currentData().toString());
    emit settingsApplied();
}

} // namespace kp

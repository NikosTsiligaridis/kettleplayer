// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/SubtitleDownloadDialog.h"

#include "app/ConfigStore.h"
#include "subs/OpenSubtitlesClient.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace kp {

namespace {
enum Column { ColMatch, ColLanguage, ColRelease, ColDownloads };

bool isLocalMedia(const QString& path) {
    const QUrl u(path);
    return u.scheme().isEmpty() || u.isLocalFile();
}
} // namespace

SubtitleDownloadDialog::SubtitleDownloadDialog(ConfigStore* config, const QString& mediaPath,
                                               const QString& mediaTitle, QWidget* parent)
    : QDialog(parent), m_config(config), m_mediaPath(mediaPath),
      m_client(new OpenSubtitlesClient(this)) {
    setWindowTitle(tr("Download Subtitles"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(720, 440);

    // Shown instead of searching when there's no API key (no network call).
    m_noKey = new QWidget(this);
    auto* nk = new QHBoxLayout(m_noKey);
    nk->setContentsMargins(0, 0, 0, 0);
    auto* nkText = new QLabel(tr("Searching OpenSubtitles needs your own free API key: create an "
                                 "account at <a href=\"https://www.opensubtitles.com/api\">"
                                 "opensubtitles.com/api</a>, add an API consumer in your profile, "
                                 "and paste its key in Preferences → Subtitles."), m_noKey);
    nkText->setWordWrap(true);
    nkText->setOpenExternalLinks(true);
    auto* nkBtn = new QPushButton(tr("Open Preferences…"), m_noKey);
    connect(nkBtn, &QPushButton::clicked, this, &SubtitleDownloadDialog::openPreferences);
    nk->addWidget(nkText, 1);
    nk->addWidget(nkBtn);

    m_query = new QLineEdit(this);
    m_query->setPlaceholderText(tr("Title, e.g. “Big Buck Bunny” or “Show Name S01E02”"));
    const QString source = isLocalMedia(mediaPath) ? mediaPath
                                                   : (mediaTitle.isEmpty() ? QUrl(mediaPath).path() : mediaTitle);
    m_query->setText(searchQueryFromFileName(source));
    m_langs = new QLineEdit(m_config->subtitleLanguages().join(QStringLiteral(", ")), this);
    m_langs->setToolTip(tr("Language codes, comma-separated (en, el, de, pt-br…). Empty: all languages."));
    m_langs->setPlaceholderText(tr("all"));
    m_langs->setMaximumWidth(140);
    m_searchBtn = new QPushButton(tr("Search"), this);
    m_searchBtn->setDefault(true);
    connect(m_searchBtn, &QPushButton::clicked, this, &SubtitleDownloadDialog::startSearch);
    // Enter in the text fields reaches Search as the default button (one search, not two).
    auto* searchRow = new QHBoxLayout;
    searchRow->addWidget(m_query, 1);
    searchRow->addWidget(new QLabel(tr("Languages:"), this));
    searchRow->addWidget(m_langs);
    searchRow->addWidget(m_searchBtn);

    m_list = new QTreeWidget(this);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setHeaderLabels({tr("Match"), tr("Language"), tr("Release"), tr("Downloads")});
    m_list->header()->setSectionResizeMode(ColRelease, QHeaderView::Stretch);
    m_list->header()->setStretchLastSection(false);
    m_list->setColumnWidth(ColMatch, 70);
    m_list->setColumnWidth(ColLanguage, 130);
    m_list->setColumnWidth(ColDownloads, 90);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, &SubtitleDownloadDialog::startDownload);
    m_list->installEventFilter(this);   // Enter on a result downloads it (not the default button)
    connect(m_list, &QTreeWidget::currentItemChanged, this,
            [this] { m_downloadBtn->setEnabled(m_list->currentItem() && m_searchBtn->isEnabled()); });

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_downloadBtn = new QPushButton(tr("Download && Load"), this);
    m_downloadBtn->setEnabled(false);
    connect(m_downloadBtn, &QPushButton::clicked, this, &SubtitleDownloadDialog::startDownload);
    auto* closeBtn = new QPushButton(tr("Close"), this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::close);
    auto* bottom = new QHBoxLayout;
    bottom->addWidget(m_status, 1);
    bottom->addWidget(m_downloadBtn);
    bottom->addWidget(closeBtn);

    auto* lay = new QVBoxLayout(this);
    lay->addWidget(m_noKey);
    lay->addLayout(searchRow);
    lay->addWidget(m_list, 1);
    lay->addLayout(bottom);

    connect(m_client, &OpenSubtitlesClient::searchFinished, this, &SubtitleDownloadDialog::onSearchFinished);
    connect(m_client, &OpenSubtitlesClient::downloadFinished, this, &SubtitleDownloadDialog::onDownloadFinished);

    if (isLocalMedia(mediaPath))
        m_hash = openSubtitlesHash(QUrl(mediaPath).isLocalFile() ? QUrl(mediaPath).toLocalFile() : mediaPath);

    refreshKeyState();
    if (m_client->hasKey())
        startSearch();          // usually the hash finds the exact release straight away
}

void SubtitleDownloadDialog::refreshKeyState() {
    m_client->setApiKey(m_config->openSubtitlesApiKey());
    const bool key = m_client->hasKey();
    m_noKey->setVisible(!key);
    m_searchBtn->setEnabled(key);
    m_downloadBtn->setEnabled(key && m_list->currentItem());
}

bool SubtitleDownloadDialog::eventFilter(QObject* obj, QEvent* event) {
    if (obj == m_list && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            startDownload();
            return true;
        }
    }
    return QDialog::eventFilter(obj, event);
}

void SubtitleDownloadDialog::settingsChanged() {
    const bool had = m_client->hasKey();
    refreshKeyState();
    m_langs->setText(m_config->subtitleLanguages().join(QStringLiteral(", ")));
    if (!had && m_client->hasKey())
        startSearch();
}

void SubtitleDownloadDialog::setBusy(bool busy, const QString& status) {
    m_searchBtn->setEnabled(!busy && m_client->hasKey());
    m_downloadBtn->setEnabled(!busy && m_client->hasKey() && m_list->currentItem());
    m_status->setText(status);
}

void SubtitleDownloadDialog::startSearch() {
    refreshKeyState();
    if (!m_client->hasKey())
        return;                 // AC3: the no-key panel explains; nothing is sent
    const QStringList langs = m_langs->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
    m_config->setSubtitleLanguages(langs);
    m_list->clear();
    m_results.clear();
    setBusy(true, tr("Searching OpenSubtitles…"));
    m_client->search(m_query->text(), m_hash, m_config->subtitleLanguages());
}

void SubtitleDownloadDialog::onSearchFinished(const QList<SubtitleResult>& results, const QString& error) {
    m_results = results;
    m_list->clear();
    for (int i = 0; i < results.size(); ++i) {
        const SubtitleResult& r = results[i];
        auto* item = new QTreeWidgetItem(m_list);
        item->setText(ColMatch, r.hashMatch ? tr("✓ exact") : QString());
        item->setText(ColLanguage, languageLabel(r.language));
        item->setText(ColRelease, r.release.isEmpty() ? r.fileName : r.release);
        item->setText(ColDownloads, QLocale().toString(r.downloads));
        item->setTextAlignment(ColDownloads, Qt::AlignRight | Qt::AlignVCenter);
        item->setToolTip(ColRelease, QStringLiteral("%1\n%2").arg(r.title, r.fileName).trimmed());
        if (r.hashMatch)
            item->setToolTip(ColMatch, tr("Made for this exact file"));
        item->setData(0, Qt::UserRole, i);
    }
    if (!results.isEmpty()) {
        m_list->setCurrentItem(m_list->topLevelItem(0));
        m_list->setFocus();             // arrows + Enter pick straight away
    }
    QString status;
    if (!error.isEmpty())
        status = error;
    else if (results.isEmpty())
        status = tr("No subtitles found. Try a shorter title or other languages.");
    else
        status = (results.size() == 1 ? tr("1 result.") : tr("%1 results.").arg(results.size()))
                 + QLatin1Char(' ') + tr("Double-click one (or press Enter) to download and load it.");
    setBusy(false, status);
}

void SubtitleDownloadDialog::startDownload() {
    QTreeWidgetItem* item = m_list->currentItem();
    if (!item || !m_client->hasKey() || !m_searchBtn->isEnabled())
        return;
    const int i = item->data(0, Qt::UserRole).toInt();
    if (i < 0 || i >= m_results.size())
        return;
    m_downloading = m_results[i];
    setBusy(true, tr("Downloading…"));
    m_client->download(m_downloading);
}

void SubtitleDownloadDialog::onDownloadFinished(const QByteArray& data, const QString& fileName,
                                                const QString& error, int remaining,
                                                const QString& resetTime) {
    if (!error.isEmpty()) {
        QString msg = error;
        if (remaining == 0 && !resetTime.isEmpty())
            msg += QLatin1Char(' ') + tr("Resets in %1.").arg(resetTime);
        setBusy(false, msg);
        return;
    }
    const QString cacheDir = QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                                 .filePath(QStringLiteral("subtitles"));
    QString saveError;
    const QString path = saveSubtitleFile(m_mediaPath, m_downloading.language,
                                          fileName.isEmpty() ? m_downloading.fileName : fileName,
                                          data, cacheDir, &saveError);
    if (path.isEmpty()) {
        setBusy(false, saveError);
        return;
    }
    emit subtitleSaved(path);
    QString msg = tr("Loaded %1").arg(QFileInfo(path).fileName());
    if (remaining >= 0)
        msg += QStringLiteral(" — ") + (remaining == 1 ? tr("1 download left today.")
                                                      : tr("%1 downloads left today.").arg(remaining));
    setBusy(false, msg);
}

QString SubtitleDownloadDialog::languageLabel(const QString& code) {
    if (code.isEmpty())
        return tr("Unknown");
    const QLocale loc(code);
    if (loc.language() == QLocale::C || loc.language() == QLocale::AnyLanguage)
        return code;
    return QStringLiteral("%1 (%2)").arg(QLocale::languageToString(loc.language()), code);
}

} // namespace kp

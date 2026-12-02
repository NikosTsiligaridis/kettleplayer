// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "subs/SubtitleSearch.h"

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace kp {

class ConfigStore;
class OpenSubtitlesClient;

// Subtitles → Download Subtitles…: searches OpenSubtitles by the
// file's movie hash and a name cleaned from the file name, lists the
// results, and saves + loads the chosen one. Non-modal; stays open so another
// result can be tried if the first one is out of sync.
class SubtitleDownloadDialog : public QDialog {
    Q_OBJECT
public:
    SubtitleDownloadDialog(ConfigStore* config, const QString& mediaPath, const QString& mediaTitle,
                           QWidget* parent = nullptr);

    // Preferences may have changed (e.g. a key was just added): re-check, and
    // search right away if that made searching possible.
    void settingsChanged();

signals:
    void subtitleSaved(const QString& path);   // ready to load
    void openPreferences();                    // "Set up a key…"

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    void refreshKeyState();
    void startSearch();
    void startDownload();
    void onSearchFinished(const QList<SubtitleResult>& results, const QString& error);
    void onDownloadFinished(const QByteArray& data, const QString& fileName, const QString& error,
                            int remaining, const QString& resetTime);
    void setBusy(bool busy, const QString& status);
    static QString languageLabel(const QString& code);

    ConfigStore* m_config;
    QString m_mediaPath;
    QString m_hash;
    OpenSubtitlesClient* m_client;
    QList<SubtitleResult> m_results;
    SubtitleResult m_downloading;

    QWidget* m_noKey = nullptr;
    QLineEdit* m_query = nullptr;
    QLineEdit* m_langs = nullptr;
    QPushButton* m_searchBtn = nullptr;
    QTreeWidget* m_list = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_downloadBtn = nullptr;
};

} // namespace kp

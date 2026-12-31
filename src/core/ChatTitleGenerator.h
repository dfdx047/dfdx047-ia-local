// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <cstdint>
#include <functional>

class QNetworkReply;

namespace dfdx {

class ChatTitleGenerator : public QObject {
    Q_OBJECT
public:
    explicit ChatTitleGenerator(AppSettings* settings, QObject* parent = nullptr);

    // Pure helpers (easily unit-tested without network)
    static QString buildFallbackTitle(const QString& userText,
                                      const QString& firstAttachmentName = QString(),
                                      int maxLen = 42);
    static QString sanitizeGeneratedTitle(const QString& raw, int maxLen = 46);
    static QString truncateAtWordBoundary(const QString& text, int maxLen);

    using Callback = std::function<void(int64_t chatId, bool ok, const QString& title, const QString& error)>;

    void generateTitle(int64_t chatId,
                       const QString& userSnippet,
                       const QString& assistantSnippet,
                       Callback callback,
                       int timeoutMs = 0,
                       const QString& activeEngine = QString());

    bool isInFlight(int64_t chatId) const { return m_inFlight.contains(chatId); }
    void setDefaultTimeoutMs(int ms) { m_defaultTimeoutMs = qBound(250, ms, 60000); }
    int defaultTimeoutMs() const { return m_defaultTimeoutMs; }

private:
    AppSettings* m_settings = nullptr;
    QNetworkAccessManager m_nam;
    QSet<int64_t> m_inFlight;
    int m_defaultTimeoutMs = 12000;
};

} // namespace dfdx

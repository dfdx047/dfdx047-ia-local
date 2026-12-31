// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/ChatTitleGenerator.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <memory>

namespace dfdx {

namespace {

QString capitalizeFirst(QString s)
{
    s = s.trimmed();
    if (s.isEmpty()) return s;
    for (int i = 0; i < s.size(); ++i) {
        if (s.at(i).isLetter()) {
            s[i] = s.at(i).toUpper();
            break;
        }
        if (s.at(i).isDigit()) {
            break;
        }
    }
    return s;
}

QString stripTrailingPunctuation(QString s)
{
    s = s.trimmed();
    while (!s.isEmpty()) {
        const QChar last = s.at(s.size() - 1);
        if (last == QLatin1Char('.') || last == QLatin1Char(':') || last == QLatin1Char(';')
            || last == QLatin1Char(',') || last == QLatin1Char('!') || last == QLatin1Char('?')
            || last == QLatin1Char('-') || last == QChar(0x2014) || last == QChar(0x2013)) {
            s.chop(1);
            s = s.trimmed();
        } else {
            break;
        }
    }
    return s;
}

QString stripMarkdownNoise(QString s)
{
    // Strip markdown links [label](url) -> label
    static const QRegularExpression mdLinkRe(QStringLiteral(R"(\[([^\]]+)\]\([^)]+\))"));
    s.replace(mdLinkRe, QStringLiteral("\\1"));
    // Remove leading heading/blockquote/bullet markers
    static const QRegularExpression leadMdRe(QStringLiteral(R"(^\s*(?:[#>*_`-]+\s*)+)"));
    s.remove(leadMdRe);
    s.remove(QLatin1Char('*'));
    s.remove(QLatin1Char('`'));
    s.remove(QLatin1Char('#'));
    return s;
}

QString stripWrappingQuotes(QString s)
{
    s = s.trimmed();
    const auto isQuote = [](QChar c) {
        return c == QLatin1Char('"') || c == QLatin1Char('\'') || c == QLatin1Char('`')
            || c == QChar(0x201C) || c == QChar(0x201D)
            || c == QChar(0x2018) || c == QChar(0x2019)
            || c == QChar(0x00AB) || c == QChar(0x00BB);
    };
    while (s.size() >= 2 && isQuote(s.front()) && isQuote(s.back())) {
        s = s.mid(1, s.size() - 2).trimmed();
    }
    while (!s.isEmpty() && isQuote(s.front())) {
        s.remove(0, 1);
        s = s.trimmed();
    }
    while (!s.isEmpty() && isQuote(s.back())) {
        s.chop(1);
        s = s.trimmed();
    }
    return s;
}

QString stripConversationalFillers(QString s)
{
    static const QVector<QRegularExpression> fillers = {
        QRegularExpression(QStringLiteral(R"(^(?:olá|ola|oi|e\s+aí|e\s+ai|bom\s+dia|boa\s+tarde|boa\s+noite)[\s,!.:;-]+)"), QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral(R"(^(?:por\s+favor|pfv|pls)[\s,:;-]+)"), QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral(R"(^(?:eu\s+)?(?:preciso|quero|gostaria)\s+que\s+(?:você|voce|vc)\s+)"), QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral(R"(^(?:eu\s+)?(?:preciso|quero|gostaria)\s+(?:de\s+)?(?:que\s+)?)"), QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral(R"(^(?:você|voce|vc)?\s*(?:poderia|pode|consegue)\s+(?:me\s+)?(?:ajudar\s+a\s+)?)"), QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral(R"(^(?:me\s+)?(?:ajuda|ajude)\s+a\s+)"), QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral(R"(^(?:por\s+favor|pfv)[\s,:;-]+)"), QRegularExpression::CaseInsensitiveOption)
    };

    for (int pass = 0; pass < 3; ++pass) {
        bool changed = false;
        for (const auto& re : fillers) {
            const auto m = re.match(s);
            if (m.hasMatch()) {
                const QString rest = s.mid(m.capturedLength()).trimmed();
                if (rest.size() >= 4) {
                    s = rest;
                    changed = true;
                }
            }
        }
        if (!changed) break;
    }
    return s;
}

QString extractUrlLabel(const QString& urlStr, bool* isGenericOut = nullptr)
{
    QString normalized = urlStr.trimmed();
    if (normalized.startsWith(QStringLiteral("www."), Qt::CaseInsensitive)) {
        normalized.prepend(QStringLiteral("https://"));
    }
    const QUrl url(normalized);
    QString host = url.host().toLower();
    if (host.startsWith(QStringLiteral("www."))) {
        host = host.mid(4);
    }
    if (host.startsWith(QStringLiteral("m."))) {
        host = host.mid(2);
    }

    if (host.contains(QStringLiteral("youtube.com")) || host == QStringLiteral("youtu.be")) {
        if (isGenericOut) *isGenericOut = true;
        return QStringLiteral("YouTube");
    }
    if (host == QStringLiteral("github.com") || host == QStringLiteral("gitlab.com")) {
        const QStringList segs = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (segs.size() >= 2) {
            if (isGenericOut) *isGenericOut = false;
            QString repo = segs.at(1);
            if (repo.endsWith(QStringLiteral(".git"), Qt::CaseInsensitive)) {
                repo.chop(4);
            }
            return repo;
        }
        if (segs.size() == 1) {
            if (isGenericOut) *isGenericOut = false;
            return segs.at(0);
        }
        if (isGenericOut) *isGenericOut = true;
        return QStringLiteral("GitHub");
    }
    if (isGenericOut) *isGenericOut = true;
    return host.isEmpty() ? QStringLiteral("link") : host;
}

QString extractPathLabel(QString rawPath, bool* isFileOut = nullptr)
{
    rawPath = rawPath.trimmed();
    while (rawPath.size() > 1 && (rawPath.endsWith(QLatin1Char('/')) || rawPath.endsWith(QLatin1Char('\\')))) {
        rawPath.chop(1);
    }
    // Strip trailing punctuation often attached in prose
    while (!rawPath.isEmpty()) {
        const QChar c = rawPath.back();
        if (c == QLatin1Char(',') || c == QLatin1Char(';') || c == QLatin1Char(':')
            || c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            rawPath.chop(1);
        } else {
            break;
        }
    }
    rawPath.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QStringList segs = rawPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (segs.isEmpty()) return {};
    const QString leaf = segs.last();
    const bool hasExt = leaf.contains(QLatin1Char('.')) && !leaf.startsWith(QLatin1Char('.'))
                        && QFileInfo(leaf).suffix().size() <= 8;
    if (isFileOut) *isFileOut = hasExt;
    return leaf;
}

} // namespace

ChatTitleGenerator::ChatTitleGenerator(AppSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
}

QString ChatTitleGenerator::truncateAtWordBoundary(const QString& text, int maxLen)
{
    QString s = text.simplified();
    if (maxLen <= 3 || s.size() <= maxLen) return s;

    int cut = s.lastIndexOf(QLatin1Char(' '), maxLen);
    if (cut < maxLen / 2) {
        // Fallback: no good word boundary in the second half; hard cut cleanly
        cut = maxLen;
    }
    QString out = s.left(cut).trimmed();
    // Avoid dangling trailing prepositions/articles/connectors when truncated
    static const QSet<QString> dangling = {
        QStringLiteral("de"), QStringLiteral("da"), QStringLiteral("do"), QStringLiteral("dos"), QStringLiteral("das"),
        QStringLiteral("e"), QStringLiteral("ou"), QStringLiteral("em"), QStringLiteral("no"), QStringLiteral("na"),
        QStringLiteral("para"), QStringLiteral("por"), QStringLiteral("com"), QStringLiteral("a"), QStringLiteral("o"),
        QStringLiteral("um"), QStringLiteral("uma"), QStringLiteral("que"), QStringLiteral("ao"), QStringLiteral("à")
    };
    while (true) {
        const int sp = out.lastIndexOf(QLatin1Char(' '));
        if (sp <= 0) break;
        const QString lastWord = out.mid(sp + 1).toLower();
        if (dangling.contains(lastWord) && sp >= 6) {
            out = out.left(sp).trimmed();
        } else {
            break;
        }
    }
    return stripTrailingPunctuation(out);
}

QString ChatTitleGenerator::buildFallbackTitle(const QString& userText,
                                               const QString& firstAttachmentName,
                                               int maxLen)
{
    QString raw = userText;
    raw.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    QString s = stripMarkdownNoise(raw).simplified();

    if (s.isEmpty()) {
        if (!firstAttachmentName.trimmed().isEmpty()) {
            const QString cleanAtt = truncateAtWordBoundary(firstAttachmentName.trimmed(), maxLen);
            return cleanAtt.isEmpty() ? QStringLiteral("Anexo enviado") : cleanAtt;
        }
        return QStringLiteral("Novo Chat");
    }

    // 1. Detect and replace URLs with clean human context
    static const QRegularExpression urlRe(QStringLiteral(R"((?:https?://|www\.)[^\s<>()\[\]"']+)"),
                                          QRegularExpression::CaseInsensitiveOption);
    QString firstUrlLabel;
    bool firstUrlGeneric = true;
    {
        auto it = urlRe.globalMatch(s);
        if (it.hasNext()) {
            const auto m = it.next();
            firstUrlLabel = extractUrlLabel(m.captured(0), &firstUrlGeneric);
        }
    }
    if (!firstUrlLabel.isEmpty()) {
        QString prose = s;
        prose.replace(urlRe, QStringLiteral(" "));
        prose = stripConversationalFillers(prose.simplified());
        prose = stripTrailingPunctuation(prose);

        if (prose.size() < 4) {
            if (firstUrlLabel == QStringLiteral("YouTube")) {
                return truncateAtWordBoundary(QStringLiteral("Link do YouTube"), maxLen);
            }
            if (!firstUrlGeneric) {
                return truncateAtWordBoundary(QStringLiteral("Repositório %1").arg(firstUrlLabel), maxLen);
            }
            return truncateAtWordBoundary(QStringLiteral("Link de %1").arg(firstUrlLabel), maxLen);
        }

        const bool alreadyMentions = prose.contains(firstUrlLabel, Qt::CaseInsensitive);
        QString combined;
        if (alreadyMentions) {
            combined = prose;
        } else if (firstUrlLabel == QStringLiteral("YouTube")) {
            combined = QStringLiteral("%1 (%2)").arg(prose, firstUrlLabel);
            if (combined.size() > maxLen) {
                combined = QStringLiteral("YouTube: %1").arg(prose);
            }
        } else {
            combined = QStringLiteral("%1 (%2)").arg(prose, firstUrlLabel);
            if (combined.size() > maxLen) {
                combined = QStringLiteral("%1: %2").arg(firstUrlLabel, prose);
            }
        }
        return capitalizeFirst(truncateAtWordBoundary(combined, maxLen));
    }

    // 2. Detect and replace filesystem paths (/home/..., /mnt/..., ~/..., C:\...)
    static const QRegularExpression unixPathRe(
        QStringLiteral(R"((?:(?:~|(?:/[A-Za-z0-9._-]+))(?:/[A-Za-z0-9._@+-]+)+|[A-Za-z]:\\(?:[^\s"'<>|]+)))"));
    QString firstPathLabel;
    bool firstPathIsFile = false;
    {
        auto it = unixPathRe.globalMatch(s);
        if (it.hasNext()) {
            const auto m = it.next();
            firstPathLabel = extractPathLabel(m.captured(0), &firstPathIsFile);
        }
    }
    if (!firstPathLabel.isEmpty()) {
        QString prose = s;
        prose.replace(unixPathRe, QStringLiteral(" "));
        prose = stripConversationalFillers(prose.simplified());
        prose = stripTrailingPunctuation(prose);

        if (prose.size() < 4) {
            const QString prefix = firstPathIsFile ? QStringLiteral("Arquivo") : QStringLiteral("Projeto");
            return truncateAtWordBoundary(QStringLiteral("%1 %2").arg(prefix, firstPathLabel), maxLen);
        }

        QString combined;
        if (prose.contains(firstPathLabel, Qt::CaseInsensitive)) {
            combined = prose;
        } else {
            combined = QStringLiteral("%1: %2").arg(firstPathLabel, prose);
        }
        return capitalizeFirst(truncateAtWordBoundary(combined, maxLen));
    }

    // 3. Regular text: strip conversational fillers, capitalize and trim cleanly on word boundary
    s = stripConversationalFillers(s);
    s = stripWrappingQuotes(s);
    s = stripTrailingPunctuation(s);
    if (s.isEmpty()) {
        return QStringLiteral("Novo Chat");
    }
    return capitalizeFirst(truncateAtWordBoundary(s, maxLen));
}

QString ChatTitleGenerator::sanitizeGeneratedTitle(const QString& raw, int maxLen)
{
    QString s = raw;

    // Remove closed <think>...</think> blocks (case-insensitive, multiline)
    static const QRegularExpression thinkClosedRe(
        QStringLiteral(R"(<think>[\s\S]*?</think>)"),
        QRegularExpression::CaseInsensitiveOption);
    s.remove(thinkClosedRe);

    // Remove unclosed trailing <think>... block if output was truncated mid-thought
    static const QRegularExpression thinkOpenRe(
        QStringLiteral(R"(<think>[\s\S]*$)"),
        QRegularExpression::CaseInsensitiveOption);
    s.remove(thinkOpenRe);

    // Take the first non-empty line
    s.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const QStringList lines = s.split(QLatin1Char('\n'));
    QString picked;
    for (const QString& line : lines) {
        const QString t = line.trimmed();
        if (!t.isEmpty()) {
            picked = t;
            break;
        }
    }
    if (picked.isEmpty()) return {};

    picked = stripMarkdownNoise(picked);
    picked = stripWrappingQuotes(picked);

    // Strip common LLM prefixes like "Título:", "Assunto:", "Title:", "Resumo:"
    static const QRegularExpression prefixRe(
        QStringLiteral(R"(^(?:t[ií]tulo|title|assunto|resumo|tema|conversa)\s*[:\-–—]\s*)"),
        QRegularExpression::CaseInsensitiveOption);
    for (int i = 0; i < 2; ++i) {
        const auto m = prefixRe.match(picked);
        if (m.hasMatch()) {
            picked = picked.mid(m.capturedLength()).trimmed();
            picked = stripWrappingQuotes(picked);
        } else {
            break;
        }
    }

    picked = picked.simplified();
    picked = stripWrappingQuotes(picked);
    picked = stripTrailingPunctuation(picked);
    picked = truncateAtWordBoundary(picked, maxLen);
    picked = stripWrappingQuotes(picked);
    picked = stripTrailingPunctuation(picked);

    if (picked.size() < 3) {
        return {};
    }
    return capitalizeFirst(picked);
}

void ChatTitleGenerator::generateTitle(int64_t chatId,
                                       const QString& userSnippet,
                                       const QString& assistantSnippet,
                                       Callback callback,
                                       int timeoutMs,
                                       const QString& activeEngine)
{
    if (!m_settings || chatId <= 0) {
        if (callback) callback(chatId, false, QString(), QStringLiteral("Configuração inválida"));
        return;
    }
    if (m_inFlight.contains(chatId)) {
        return;
    }

    const QString userCut = userSnippet.trimmed().left(500);
    const QString asstCut = assistantSnippet.trimmed().left(300);
    if (userCut.isEmpty() && asstCut.isEmpty()) {
        if (callback) callback(chatId, false, QString(), QStringLiteral("Conversa vazia"));
        return;
    }

    m_inFlight.insert(chatId);

    QString userPrompt = QStringLiteral("Usuário:\n%1").arg(userCut);
    if (!asstCut.isEmpty()) {
        userPrompt += QStringLiteral("\n\nAssistente:\n%1").arg(asstCut);
    }

    const QJsonArray messages{
        QJsonObject{
            {QStringLiteral("role"), QStringLiteral("system")},
            {QStringLiteral("content"),
             QStringLiteral("Gere apenas um título curto e direto (3 a 6 palavras) em português resumindo o assunto principal desta conversa. Sem aspas, sem pontuação final, sem markdown, sem prefixos como 'Título:'.")}
        },
        QJsonObject{
            {QStringLiteral("role"), QStringLiteral("user")},
            {QStringLiteral("content"), userPrompt}
        }
    };

    const bool isGlimmer = (activeEngine.trimmed().toLower() == QStringLiteral("glimmer"));

    QJsonObject body;
    body.insert(QStringLiteral("model"), m_settings->modelAlias());
    body.insert(QStringLiteral("messages"), messages);
    body.insert(QStringLiteral("stream"), false);
    body.insert(QStringLiteral("temperature"), 0.25);
    if (isGlimmer) {
        // Muse Glimmer 1.5 ignores off/none and spends ~200-350 tokens reasoning before content
        body.insert(QStringLiteral("reasoning_effort"), QStringLiteral("low"));
        body.insert(QStringLiteral("max_tokens"), 448);
        QJsonObject kw;
        kw.insert(QStringLiteral("enable_thinking"), true);
        kw.insert(QStringLiteral("preserve_reasoning"), false);
        body.insert(QStringLiteral("chat_template_kwargs"), kw);
    } else {
        body.insert(QStringLiteral("reasoning_effort"), QStringLiteral("off"));
        body.insert(QStringLiteral("max_tokens"), 28);
        QJsonObject kw;
        kw.insert(QStringLiteral("enable_thinking"), false);
        kw.insert(QStringLiteral("preserve_reasoning"), false);
        body.insert(QStringLiteral("chat_template_kwargs"), kw);
    }
    // Explicitly NO tools

    const int effTimeout = qBound(250, timeoutMs > 0 ? timeoutMs : m_defaultTimeoutMs, 60000);
    QNetworkRequest req(QUrl(m_settings->serverBaseUrl() + QStringLiteral("/v1/chat/completions")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    const QString key = m_settings->apiKey().trimmed();
    if (!key.isEmpty()) {
        req.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(key).toUtf8());
    }
    req.setTransferTimeout(effTimeout);

    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QNetworkReply* reply = m_nam.post(req, payload);

    auto timedOut = std::make_shared<bool>(false);
    auto done = std::make_shared<bool>(false);
    auto* timer = new QTimer(reply);
    timer->setSingleShot(true);
    timer->setInterval(effTimeout);
    connect(timer, &QTimer::timeout, reply, [reply, timedOut]() {
        *timedOut = true;
        if (reply) reply->abort();
    });
    timer->start();

    QPointer<ChatTitleGenerator> guard(this);
    connect(reply, &QNetworkReply::finished, this, [guard, reply, timer, timedOut, done, chatId, cb = std::move(callback)]() {
        if (*done) return;
        *done = true;
        timer->stop();
        if (guard) {
            guard->m_inFlight.remove(chatId);
        }

        const auto netErr = reply->error();
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errStr = reply->errorString();
        const QByteArray rawBytes = (!*timedOut && reply->isOpen()) ? reply->readAll() : QByteArray();
        reply->deleteLater();

        if (*timedOut) {
            if (cb) cb(chatId, false, QString(), QStringLiteral("Timeout ao gerar título"));
            return;
        }
        if (httpCode >= 400 || netErr != QNetworkReply::NoError) {
            const QString msg = httpCode > 0 ? QStringLiteral("HTTP %1: %2").arg(httpCode).arg(errStr) : errStr;
            if (cb) cb(chatId, false, QString(), msg);
            return;
        }

        QString rawContent;
        const QJsonDocument doc = QJsonDocument::fromJson(rawBytes);
        if (doc.isObject()) {
            const QJsonArray choices = doc.object().value(QStringLiteral("choices")).toArray();
            if (!choices.isEmpty()) {
                const QJsonObject c0 = choices.at(0).toObject();
                rawContent = c0.value(QStringLiteral("message")).toObject().value(QStringLiteral("content")).toString();
                if (rawContent.trimmed().isEmpty()) {
                    rawContent = c0.value(QStringLiteral("text")).toString();
                }
            }
        }

        const QString clean = sanitizeGeneratedTitle(rawContent);
        if (clean.isEmpty()) {
            if (cb) cb(chatId, false, QString(), QStringLiteral("Título gerado vazio ou inválido"));
            return;
        }
        if (cb) cb(chatId, true, clean, QString());
    });
}

} // namespace dfdx

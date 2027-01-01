// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/AppController.h"
#include "agent/ToolRegistry.h"
#include "core/FileExporter.h"
#include "platform/NativeFileDialog.h"
#include "server/ServerManager.h"

#include <QClipboard>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QMimeData>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <QTextDocument>
#include <QThreadPool>
#include <QUrl>
#include <QVariantMap>

namespace dfdx {

namespace {
constexpr int StreamFlushIntervalMs = 45;     // ~22 Hz UI coalescing
constexpr int DbCheckpointIntervalMs = 2000;  // 2s WAL checkpoint during streaming

QString humanSizeStr(qint64 bytes)
{
    if (bytes >= 1024 * 1024) {
        return QStringLiteral("%1 MiB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 1).replace(QLatin1Char('.'), QLatin1Char(','));
    }
    if (bytes >= 1024) {
        return QStringLiteral("%1 KiB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1).replace(QLatin1Char('.'), QLatin1Char(','));
    }
    return QStringLiteral("%1 B").arg(bytes);
}

int approxTokensForChars(qint64 chars)
{
    if (chars <= 0) return 0;
    // Conservative ~3.8 chars/token for mixed PT-BR / code
    return static_cast<int>((chars * 10 + 37) / 38);
}

QString decodeLocalPath(const QString& filePathOrUrl)
{
    QString raw = filePathOrUrl.trimmed();
    if (raw.isEmpty()) return {};

    QString path = raw;
    const QUrl url(raw);
    if (url.isLocalFile()) {
        path = url.toLocalFile();
    } else if (raw.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        path = QUrl::fromPercentEncoding(raw.mid(7).toUtf8());
    }

    // Fallback if unencoded characters like '#' or '?' in a raw file:// path caused partial URL parsing
    if (!QFileInfo::exists(path) && raw.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        const QString alt = QUrl::fromPercentEncoding(raw.mid(7).toUtf8());
        if (QFileInfo::exists(alt)) {
            path = alt;
        }
    }

    while (path.size() > 1 && path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    return path;
}

bool isImageExt(const QString& ext)
{
    return ext == QStringLiteral("png")
        || ext == QStringLiteral("jpg")
        || ext == QStringLiteral("jpeg")
        || ext == QStringLiteral("webp")
        || ext == QStringLiteral("gif");
}

bool isVideoExt(const QString& ext)
{
    return ext == QStringLiteral("mp4")
        || ext == QStringLiteral("mkv")
        || ext == QStringLiteral("webm")
        || ext == QStringLiteral("mov");
}

bool isKnownTextExt(const QString& ext)
{
    static const QSet<QString> kTextExts = {
        QStringLiteral("txt"), QStringLiteral("md"), QStringLiteral("markdown"),
        QStringLiteral("json"), QStringLiteral("jsonc"), QStringLiteral("jsonl"),
        QStringLiteral("yaml"), QStringLiteral("yml"), QStringLiteral("toml"),
        QStringLiteral("xml"), QStringLiteral("svg"), QStringLiteral("csv"),
        QStringLiteral("tsv"), QStringLiteral("log"), QStringLiteral("ini"),
        QStringLiteral("cfg"), QStringLiteral("conf"), QStringLiteral("env"),
        QStringLiteral("properties"), QStringLiteral("sql"), QStringLiteral("graphql"),
        QStringLiteral("cpp"), QStringLiteral("cc"), QStringLiteral("cxx"),
        QStringLiteral("h"), QStringLiteral("hpp"), QStringLiteral("hh"), QStringLiteral("hxx"),
        QStringLiteral("c"), QStringLiteral("qml"), QStringLiteral("qrc"),
        QStringLiteral("kt"), QStringLiteral("kts"), QStringLiteral("java"),
        QStringLiteral("py"), QStringLiteral("pyi"), QStringLiteral("sh"),
        QStringLiteral("bash"), QStringLiteral("zsh"), QStringLiteral("fish"),
        QStringLiteral("js"), QStringLiteral("mjs"), QStringLiteral("cjs"), QStringLiteral("jsx"),
        QStringLiteral("ts"), QStringLiteral("tsx"), QStringLiteral("html"), QStringLiteral("htm"),
        QStringLiteral("css"), QStringLiteral("scss"), QStringLiteral("less"),
        QStringLiteral("diff"), QStringLiteral("patch"), QStringLiteral("cmake"),
        QStringLiteral("rs"), QStringLiteral("go"), QStringLiteral("rb"), QStringLiteral("php"),
        QStringLiteral("lua"), QStringLiteral("swift"), QStringLiteral("cs"),
        QStringLiteral("r"), QStringLiteral("pl"), QStringLiteral("awk"), QStringLiteral("sed"),
        QStringLiteral("vim"), QStringLiteral("nix"), QStringLiteral("zig"),
        QStringLiteral("tex"), QStringLiteral("rst"), QStringLiteral("adoc"),
        QStringLiteral("desktop"), QStringLiteral("service"), QStringLiteral("gradle"),
        QStringLiteral("pro"), QStringLiteral("pri")
    };
    return kTextExts.contains(ext);
}

bool isKnownBinaryExt(const QString& ext)
{
    static const QSet<QString> kBinExts = {
        QStringLiteral("pdf"), QStringLiteral("apk"), QStringLiteral("aab"),
        QStringLiteral("zip"), QStringLiteral("tar"), QStringLiteral("gz"),
        QStringLiteral("tgz"), QStringLiteral("bz2"), QStringLiteral("xz"),
        QStringLiteral("zst"), QStringLiteral("7z"), QStringLiteral("rar"),
        QStringLiteral("so"), QStringLiteral("a"), QStringLiteral("o"), QStringLiteral("obj"),
        QStringLiteral("dll"), QStringLiteral("exe"), QStringLiteral("dylib"),
        QStringLiteral("basalt"), QStringLiteral("gguf"), QStringLiteral("safetensors"),
        QStringLiteral("dex"), QStringLiteral("bin"), QStringLiteral("class"),
        QStringLiteral("jar"), QStringLiteral("wasm"), QStringLiteral("elf"),
        QStringLiteral("db"), QStringLiteral("sqlite"), QStringLiteral("sqlite3"),
        QStringLiteral("doc"), QStringLiteral("docx"), QStringLiteral("xls"),
        QStringLiteral("xlsx"), QStringLiteral("ppt"), QStringLiteral("pptx"),
        QStringLiteral("odt"), QStringLiteral("ods"), QStringLiteral("odp"),
        QStringLiteral("mp3"), QStringLiteral("wav"), QStringLiteral("flac"),
        QStringLiteral("ogg"), QStringLiteral("opus"), QStringLiteral("m4a"),
        QStringLiteral("ttf"), QStringLiteral("otf"), QStringLiteral("woff"), QStringLiteral("woff2"),
        QStringLiteral("ico"), QStringLiteral("bmp"), QStringLiteral("tiff"),
        QStringLiteral("psd"), QStringLiteral("iso"), QStringLiteral("img"),
        QStringLiteral("pkg"), QStringLiteral("deb"), QStringLiteral("rpm")
    };
    return kBinExts.contains(ext);
}

bool isKnownTextFileName(const QString& fileName)
{
    static const QSet<QString> kTextNames = {
        QStringLiteral("PKGBUILD"), QStringLiteral("Makefile"), QStringLiteral("GNUmakefile"),
        QStringLiteral("Dockerfile"), QStringLiteral("Containerfile"), QStringLiteral("CMakeLists.txt"),
        QStringLiteral("LICENSE"), QStringLiteral("README"), QStringLiteral("CHANGELOG"),
        QStringLiteral("AUTHORS"), QStringLiteral("NOTICE"), QStringLiteral("INSTALL"),
        QStringLiteral(".gitignore"), QStringLiteral(".gitattributes"), QStringLiteral(".editorconfig"),
        QStringLiteral(".bashrc"), QStringLiteral(".zshrc"), QStringLiteral(".profile")
    };
    return kTextNames.contains(fileName);
}

bool isValidUtf8TextSample(const QByteArray& rawSample, bool reachedEof)
{
    if (rawSample.isEmpty()) return true;
    if (rawSample.contains('\0')) return false;

    // Trim an incomplete trailing multi-byte UTF-8 sequence when reading a fixed-size prefix
    QByteArray sample = rawSample;
    if (!reachedEof && sample.size() >= 4) {
        int trim = 0;
        while (trim < 3 && !sample.isEmpty()) {
            const unsigned char last = static_cast<unsigned char>(sample.at(sample.size() - 1));
            if ((last & 0x80) == 0) break; // ASCII
            sample.chop(1);
            ++trim;
            if ((last & 0xC0) == 0xC0) break; // reached start byte of cut sequence
        }
    }

    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString decoded = decoder.decode(sample);
    if (decoder.hasError()) return false;

    int suspiciousControl = 0;
    for (int i = 0; i < sample.size(); ++i) {
        const unsigned char b = static_cast<unsigned char>(sample.at(i));
        if (b < 0x20 && b != '\t' && b != '\n' && b != '\r' && b != '\f' && b != '\v') {
            ++suspiciousControl;
        }
    }
    if (suspiciousControl > 0 && (suspiciousControl * 100 > sample.size())) {
        return false;
    }
    Q_UNUSED(decoded);
    return true;
}

bool probeFileIsUtf8Text(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    constexpr qint64 ProbeBytes = 4096;
    const QByteArray sample = f.read(ProbeBytes);
    const bool eof = f.atEnd();
    return isValidUtf8TextSample(sample, eof);
}

QVariantMap classifyAttachmentFromPath(const QString& filePathOrUrl, int inlineFileMaxKb)
{
    const QString path = decodeLocalPath(filePathOrUrl);
    if (path.isEmpty()) return {};

    const QFileInfo fi(path);
    if (!fi.exists()) return {};

    const QString absPath = fi.absoluteFilePath();
    const QString displayName = fi.fileName().isEmpty() ? absPath : fi.fileName();

    if (fi.isDir()) {
        return QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("folder")},
            {QStringLiteral("attachMode"), QStringLiteral("path")},
            {QStringLiteral("path"), absPath},
            {QStringLiteral("name"), displayName},
            {QStringLiteral("sizeBytes"), qint64(0)},
            {QStringLiteral("sizeText"), QStringLiteral("Pasta")},
            {QStringLiteral("isTextFile"), false},
            {QStringLiteral("canToggleMode"), false},
            {QStringLiteral("autoPathHint"), QString()},
            {QStringLiteral("content"), QString()},
            {QStringLiteral("estimatedTokens"), approxTokensForChars(absPath.size() + 120)}
        };
    }

    if (!fi.isFile()) return {};

    const QString ext = fi.suffix().toLower();
    const qint64 sizeBytes = fi.size();
    const QString sizeText = humanSizeStr(sizeBytes);

    if (isImageExt(ext)) {
        return QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("image")},
            {QStringLiteral("attachMode"), QStringLiteral("multimodal")},
            {QStringLiteral("path"), absPath},
            {QStringLiteral("name"), displayName},
            {QStringLiteral("sizeBytes"), sizeBytes},
            {QStringLiteral("sizeText"), sizeText},
            {QStringLiteral("isTextFile"), false},
            {QStringLiteral("canToggleMode"), false},
            {QStringLiteral("autoPathHint"), QString()},
            {QStringLiteral("content"), QString()},
            {QStringLiteral("estimatedTokens"), 512}
        };
    }

    if (isVideoExt(ext)) {
        return QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("video")},
            {QStringLiteral("attachMode"), QStringLiteral("multimodal")},
            {QStringLiteral("path"), absPath},
            {QStringLiteral("name"), displayName},
            {QStringLiteral("sizeBytes"), sizeBytes},
            {QStringLiteral("sizeText"), sizeText},
            {QStringLiteral("isTextFile"), false},
            {QStringLiteral("canToggleMode"), false},
            {QStringLiteral("autoPathHint"), QString()},
            {QStringLiteral("content"), QString()},
            {QStringLiteral("estimatedTokens"), 1536}
        };
    }

    bool isText = false;
    if (isKnownBinaryExt(ext)) {
        isText = false;
    } else if (isKnownTextExt(ext) || isKnownTextFileName(displayName)) {
        isText = true;
    } else {
        // Extensionless or unrecognized extension: lightweight <= 4 KiB UTF-8 probe
        isText = probeFileIsUtf8Text(absPath);
    }

    const qint64 maxInlineBytes = static_cast<qint64>(qMax(1, inlineFileMaxKb)) * 1024;
    if (isText) {
        if (sizeBytes <= maxInlineBytes) {
            QFile f(absPath);
            if (f.open(QIODevice::ReadOnly)) {
                const QByteArray raw = f.read(maxInlineBytes + 1);
                if (isValidUtf8TextSample(raw, true)) {
                    const QString content = QString::fromUtf8(raw);
                    return QVariantMap{
                        {QStringLiteral("kind"), QStringLiteral("file")},
                        {QStringLiteral("attachMode"), QStringLiteral("content")},
                        {QStringLiteral("path"), absPath},
                        {QStringLiteral("name"), displayName},
                        {QStringLiteral("sizeBytes"), sizeBytes},
                        {QStringLiteral("sizeText"), sizeText},
                        {QStringLiteral("isTextFile"), true},
                        {QStringLiteral("canToggleMode"), true},
                        {QStringLiteral("autoPathHint"), QString()},
                        {QStringLiteral("content"), content},
                        {QStringLiteral("estimatedTokens"), approxTokensForChars(content.size() + absPath.size() + 80)}
                    };
                }
                // File with text-like extension actually contained binary bytes -> treat safely as binary path ref
                isText = false;
            }
        } else {
            // Large text file (> inlineFileMaxKb): auto-convert to path reference without reading whole file
            return QVariantMap{
                {QStringLiteral("kind"), QStringLiteral("file")},
                {QStringLiteral("attachMode"), QStringLiteral("path")},
                {QStringLiteral("path"), absPath},
                {QStringLiteral("name"), displayName},
                {QStringLiteral("sizeBytes"), sizeBytes},
                {QStringLiteral("sizeText"), sizeText},
                {QStringLiteral("isTextFile"), true},
                {QStringLiteral("canToggleMode"), true},
                {QStringLiteral("autoPathHint"), QStringLiteral("Arquivo grande — enviado só o caminho para leitura sob demanda")},
                {QStringLiteral("content"), QString()},
                {QStringLiteral("estimatedTokens"), approxTokensForChars(absPath.size() + 120)}
            };
        }
    }

    // Binary or unreadable file: path reference only
    return QVariantMap{
        {QStringLiteral("kind"), QStringLiteral("file")},
        {QStringLiteral("attachMode"), QStringLiteral("path")},
        {QStringLiteral("path"), absPath},
        {QStringLiteral("name"), displayName},
        {QStringLiteral("sizeBytes"), sizeBytes},
        {QStringLiteral("sizeText"), sizeText},
        {QStringLiteral("isTextFile"), false},
        {QStringLiteral("canToggleMode"), false},
        {QStringLiteral("autoPathHint"), QString()},
        {QStringLiteral("content"), QString()},
        {QStringLiteral("estimatedTokens"), approxTokensForChars(absPath.size() + 120)}
    };
}

QString makeToolErrorSignature(const ToolCallState& st)
{
    const QString argsNorm = st.argumentsJson.simplified().left(256);
    const QString errNorm = st.output.simplified().left(160);
    return st.name + QLatin1Char('|') + argsNorm + QLatin1Char('|') + errNorm;
}

QString makeToolCallSignature(const ToolCallState& st)
{
    const QString argsNorm = st.argumentsJson.simplified().left(256);
    return st.name + QLatin1Char('|') + argsNorm;
}

bool isMutatingToolName(const QString& name)
{
    return name == QStringLiteral("edit_file")
        || name == QStringLiteral("write_file")
        || name == QStringLiteral("artifact")
        || name == QStringLiteral("export_file")
        || name == QStringLiteral("save_memory")
        || name == QStringLiteral("delete_memory");
}

QString normalizeLoopText(const QString& raw)
{
    QString s = raw.simplified().toLower();
    s.remove(QLatin1Char('*'));
    s.remove(QLatin1Char('`'));
    return s.trimmed();
}

QSet<QString> extractLoopWords(const QString& norm)
{
    QSet<QString> out;
    QString cur;
    for (int i = 0; i < norm.size() && out.size() < 64; ++i) {
        const QChar c = norm.at(i);
        if (c.isLetterOrNumber()) {
            cur.append(c);
        } else if (!cur.isEmpty()) {
            if (cur.size() >= 3) out.insert(cur);
            cur.clear();
        }
    }
    if (cur.size() >= 3 && out.size() < 64) {
        out.insert(cur);
    }
    return out;
}

bool isRepetitiveStepOutput(const QString& prevContent,
                            const QString& curContent,
                            const QString& prevReasoning,
                            const QString& curReasoning)
{
    const QString pReas = normalizeLoopText(prevReasoning);
    const QString cReas = normalizeLoopText(curReasoning);
    if (pReas.size() >= 36 && cReas.size() >= 36 && pReas.left(36) == cReas.left(36)) {
        return true;
    }

    const QString pTxt = normalizeLoopText(prevContent);
    const QString cTxt = normalizeLoopText(curContent);
    if (pTxt.size() >= 32 && cTxt.size() >= 32) {
        if (pTxt.left(32) == cTxt.left(32)) {
            return true;
        }
        const QSet<QString> a = extractLoopWords(pTxt);
        const QSet<QString> b = extractLoopWords(cTxt);
        if (a.size() >= 6 && b.size() >= 6) {
            int inter = 0;
            for (const QString& w : a) {
                if (b.contains(w)) ++inter;
            }
            const int uni = a.size() + b.size() - inter;
            if (uni > 0 && (static_cast<double>(inter) / static_cast<double>(uni)) >= 0.65) {
                return true;
            }
        }
    }
    return false;
}

QString stripLeadingNewlines(const QString& s)
{
    int i = 0;
    while (i < s.size() && (s.at(i) == QLatin1Char('\n') || s.at(i) == QLatin1Char('\r'))) {
        ++i;
    }
    return i > 0 ? s.mid(i) : s;
}

QString formatDeltaWithParagraphBreak(const QString& existing, const QString& delta)
{
    if (existing.trimmed().isEmpty() || delta.isEmpty()) return delta;

    int trailingNl = 0;
    for (int i = existing.size() - 1; i >= 0; --i) {
        if (existing.at(i) == QLatin1Char('\n')) {
            ++trailingNl;
        } else if (existing.at(i) == QLatin1Char('\r')) {
            continue;
        } else {
            break;
        }
    }

    int leadingNl = 0;
    for (int i = 0; i < delta.size(); ++i) {
        if (delta.at(i) == QLatin1Char('\n')) {
            ++leadingNl;
        } else if (delta.at(i) == QLatin1Char('\r')) {
            continue;
        } else {
            break;
        }
    }

    const int needed = qMax(0, 2 - (trailingNl + leadingNl));
    if (needed == 0) return delta;
    return QString(needed, QLatin1Char('\n')) + delta;
}

bool detectStreamingRepetitionTail(const QString& text, int* cleanCutPosOut = nullptr, QString* sampleOut = nullptr)
{
    if (text.size() < 420) return false;

    const int windowLen = qMin(text.size(), 2048);
    const int windowStart = text.size() - windowLen;
    const QStringView tail = QStringView(text).mid(windowStart, windowLen);

    for (int p = 2; p <= 180; ++p) {
        if (p * 6 > tail.size()) break;
        const QStringView unit = tail.right(p);

        // Require meaningful letters (ignores horizontal rules, table borders, spaces, hex zeros)
        int letters = 0;
        for (int i = 0; i < p; ++i) {
            if (unit.at(i).isLetter()) ++letters;
        }
        if (letters < 2) continue;

        int repeats = 1;
        int pos = tail.size() - p;
        while (pos >= p && tail.mid(pos - p, p) == unit) {
            ++repeats;
            pos -= p;
        }

        const int totalChars = repeats * p;
        const bool isLoop = (p <= 24)
            ? (repeats >= 16 && totalChars >= 320)
            : (repeats >= 8 && totalChars >= 500);
        if (!isLoop) continue;

        // Walk further back in full text if the loop started before our 2048-char window
        int fullStart = windowStart + pos;
        while (fullStart >= p && QStringView(text).mid(fullStart - p, p) == unit) {
            fullStart -= p;
        }

        if (cleanCutPosOut) {
            *cleanCutPosOut = fullStart;
        }
        if (sampleOut) {
            *sampleOut = unit.toString().simplified().left(48);
        }
        return true;
    }
    return false;
}

QString formatHistoricalAssistantContent(const MessageRecord& m)
{
    QString body = m.content;
    QString toolSummaryLine;

    if (!m.toolCallsJson.isEmpty() && m.toolCallsJson != QStringLiteral("[]")) {
        const QJsonArray tcs = QJsonDocument::fromJson(m.toolCallsJson.toUtf8()).array();
        if (!tcs.isEmpty()) {
            QStringList items;
            const int maxShown = 10;
            for (int i = 0; i < tcs.size() && items.size() < maxShown; ++i) {
                const QJsonObject tc = tcs.at(i).toObject();
                const QString name = tc.value(QStringLiteral("name")).toString();
                if (name.isEmpty()) continue;
                const QJsonObject argObj = QJsonDocument::fromJson(tc.value(QStringLiteral("arguments")).toString().toUtf8()).object();
                QString target = argObj.value(QStringLiteral("path")).toString();
                if (target.isEmpty()) target = argObj.value(QStringLiteral("command")).toString().simplified().left(48);
                if (target.isEmpty()) target = argObj.value(QStringLiteral("pattern")).toString().simplified().left(32);
                const QString status = tc.value(QStringLiteral("status")).toString();
                QString label = target.isEmpty() ? name : QStringLiteral("%1(%2)").arg(name, target);
                if (status == QStringLiteral("error")) label += QStringLiteral(" [erro]");
                else if (status == QStringLiteral("interrupted")) label += QStringLiteral(" [interrompido]");
                items.append(label);
            }
            if (!items.isEmpty()) {
                const QString extra = (tcs.size() > maxShown)
                    ? QStringLiteral(" ... (+%1)").arg(tcs.size() - maxShown)
                    : QString();
                toolSummaryLine = QStringLiteral("[Ferramentas reais executadas neste turno (%1): %2%3]")
                                      .arg(tcs.size())
                                      .arg(items.join(QStringLiteral(", ")), extra);
            }

            // Prefer final text segment(s) after the last tool call so we don't replay dozens of
            // intermediate "Vou fazer X:\n\nAgora vou fazer Y:" narrations without tool calls
            if (!m.segmentsJson.isEmpty() && m.segmentsJson != QStringLiteral("[]")) {
                const QJsonArray segs = QJsonDocument::fromJson(m.segmentsJson.toUtf8()).array();
                int lastToolIdx = -1;
                for (int i = 0; i < segs.size(); ++i) {
                    if (segs.at(i).toObject().value(QStringLiteral("type")).toString() == QStringLiteral("tool")) {
                        lastToolIdx = i;
                    }
                }
                if (lastToolIdx >= 0) {
                    QStringList finalTexts;
                    for (int i = lastToolIdx + 1; i < segs.size(); ++i) {
                        const QJsonObject seg = segs.at(i).toObject();
                        if (seg.value(QStringLiteral("type")).toString() == QStringLiteral("text")) {
                            const QString t = seg.value(QStringLiteral("text")).toString().trimmed();
                            if (!t.isEmpty()) finalTexts.append(t);
                        }
                    }
                    const QString finalJoined = finalTexts.join(QStringLiteral("\n\n"));
                    if (finalJoined.size() >= 20) {
                        body = finalJoined;
                    }
                }
            }
        }
    }

    // Sanitize any previously persisted runaway repetition tail (e.g. corrupted interrupted bubble)
    int cutPos = -1;
    if (detectStreamingRepetitionTail(body, &cutPos) && cutPos >= 0 && cutPos < body.size()) {
        body = body.left(cutPos).trimmed();
        if (!body.isEmpty()) body += QStringLiteral("\n\n");
        body += QStringLiteral("[... trecho repetitivo removido automaticamente do histórico ...]");
    }

    if (!toolSummaryLine.isEmpty()) {
        if (body.trimmed().isEmpty()) {
            return toolSummaryLine;
        }
        return toolSummaryLine + QStringLiteral("\n\n") + body;
    }
    return body;
}
} // namespace

AppController::AppController(AppSettings* settings,
                             Database* db,
                             PlatformBridge* platform,
                             LlmClient* llm,
                             MessageModel* messageModel,
                             MemoryManager* memory,
                             AgentRunner* agent,
                             ArtifactManager* artifacts,
                             ActivityTracker* activity,
                             QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_db(db)
    , m_platform(platform)
    , m_llm(llm)
    , m_messageModel(messageModel)
    , m_memory(memory)
    , m_agent(agent)
    , m_artifacts(artifacts)
    , m_activity(activity)
{
    m_currentEffort = m_settings->defaultEffort();
    m_currentContextLimit = m_settings->defaultContextLimit();
    m_currentExecutionMode = m_settings->defaultExecutionMode();
    m_currentWebSearch = m_settings->defaultWebSearch();
    m_currentArtifactsEnabled = m_settings->artifactsEnabled();
    m_currentMarkdownSummaryEnabled = m_settings->defaultMarkdownSummary();
    m_currentAgentMode = (m_currentExecutionMode == QStringLiteral("agent") || m_currentExecutionMode == QStringLiteral("plan"));

    connect(m_settings, &AppSettings::settingsChanged, this, [this]() {
        bool chatPrefChanged = false;
        if (m_currentArtifactsOverride < 0 && m_currentArtifactsEnabled != m_settings->artifactsEnabled()) {
            m_currentArtifactsEnabled = m_settings->artifactsEnabled();
            chatPrefChanged = true;
        }
        if (m_currentMdSummaryOverride < 0 && m_currentMarkdownSummaryEnabled != m_settings->defaultMarkdownSummary()) {
            m_currentMarkdownSummaryEnabled = m_settings->defaultMarkdownSummary();
            chatPrefChanged = true;
        }
        if (chatPrefChanged) {
            emit chatSettingsChanged();
        }
        emit contextUsageChanged();
    });

    m_streamFlushTimer.setInterval(StreamFlushIntervalMs);
    m_streamFlushTimer.setSingleShot(false);
    connect(&m_streamFlushTimer, &QTimer::timeout, this, [this]() {
        flushStreamingBuffers(true);
    });

    m_dbCheckpointTimer.setInterval(DbCheckpointIntervalMs);
    m_dbCheckpointTimer.setSingleShot(false);
    connect(&m_dbCheckpointTimer, &QTimer::timeout, this, [this]() {
        checkpointStreamingMessage();
    });

    // Coalesce SSE deltas in C++ buffers — NEVER push per-token updates to QML!
    connect(m_llm, &LlmClient::reasoningDelta, this, [this](const QString& text) {
        if (m_streamingRow < 0 || m_stopRequested.load(std::memory_order_acquire) || text.isEmpty()) return;
        m_pendingReasoningDelta += text;
        m_streamedTurnChars += text.size();
        m_checkpointDirty = true;
        if (!m_streamFlushTimer.isActive()) {
            m_streamFlushTimer.start();
        }
    });

    connect(m_llm, &LlmClient::contentDelta, this, [this](const QString& text) {
        if (m_streamingRow < 0 || m_stopRequested.load(std::memory_order_acquire) || text.isEmpty()) return;
        m_pendingContentDelta += text;
        m_streamedTurnChars += text.size();
        m_checkpointDirty = true;
        if (!m_streamFlushTimer.isActive()) {
            m_streamFlushTimer.start();
        }
    });

    connect(m_llm, &LlmClient::usageReceived, this, [this](int promptTokens, int completionTokens, int, int) {
        if (promptTokens > 0 || completionTokens > 0) {
            calibrateFromServerUsage(promptTokens, completionTokens);
        }
    });

    connect(m_llm, &LlmClient::streamMetrics, this, [this](double tps, qint64 elapsedMs, int) {
        if (m_streamingRow < 0 || m_stopRequested.load(std::memory_order_acquire)) return;
        m_pendingLiveTps = tps;
        m_pendingLiveElapsedMs = elapsedMs;
        m_metricsDirty = true;
        if (!m_streamFlushTimer.isActive()) {
            m_streamFlushTimer.start();
        }
    });

    connect(m_llm, &LlmClient::streamFinished, this, [this](const SseResult& res, double tps, qint64 elapsedMs) {
        if (m_turnPhase == TurnPhase::Compacting || m_streamingRow < 0 || m_stopRequested.load(std::memory_order_acquire)) return;

        // Flush any remaining buffered deltas before processing completion or tool calls
        flushStreamingBuffers(false);

        if (res.promptTokens > 0 || res.completionTokens > 0) {
            calibrateFromServerUsage(res.promptTokens, res.completionTokens);
        }

        if (!res.toolCalls.isEmpty() && res.finishReason != QStringLiteral("aborted")) {
            ++m_agentStepCount;
            emit agentPauseChanged();

            // Close the text/reasoning segments of this step before appending tool calls
            closeOpenTextAndReasoningSegments();

            // Normalize tool call IDs so every tool call across multi-step turns has a unique ID
            QJsonArray tcJson;
            QVector<ToolCallAcc> normalizedCalls = res.toolCalls;
            QSet<QString> usedIds;
            for (const auto& existing : m_accumulatedToolStates) {
                usedIds.insert(existing.id);
            }
            for (auto& tc : normalizedCalls) {
                if (tc.id.isEmpty() || usedIds.contains(tc.id)) {
                    tc.id = QStringLiteral("call_%1_%2").arg(m_agentStepCount).arg(tc.index);
                    while (usedIds.contains(tc.id)) {
                        tc.id += QLatin1Char('_');
                    }
                }
                usedIds.insert(tc.id);
                QJsonObject fn{{QStringLiteral("name"), tc.name},
                               {QStringLiteral("arguments"), tc.arguments}};
                tcJson.append(QJsonObject{{QStringLiteral("id"), tc.id},
                                          {QStringLiteral("type"), QStringLiteral("function")},
                                          {QStringLiteral("function"), fn}});
                m_activeSegments.append({QStringLiteral("tool"), QString(), tc.id});
            }

            m_messageModel->setSegmentsJson(m_streamingRow, serializeActiveSegments());
            m_checkpointDirty = true;
            // Persist current streamed text/reasoning + new tool segments immediately before starting tools
            checkpointStreamingMessage();

            // Track repetitive monologue/reasoning loops across non-mutating tool steps
            bool stepHasMutatingTool = false;
            for (const auto& tc : normalizedCalls) {
                if (isMutatingToolName(tc.name)) {
                    stepHasMutatingTool = true;
                    break;
                }
            }
            if (stepHasMutatingTool) {
                m_consecutiveRepetitiveSteps = 0;
            } else if ((!m_lastStepContent.isEmpty() || !m_lastStepReasoning.isEmpty())
                       && isRepetitiveStepOutput(m_lastStepContent, res.content, m_lastStepReasoning, res.reasoning)) {
                ++m_consecutiveRepetitiveSteps;
            } else {
                m_consecutiveRepetitiveSteps = 0;
            }
            m_lastStepContent = res.content;
            m_lastStepReasoning = res.reasoning;

            // Append assistant tool_calls message to ephemeral turn conversation
            QJsonObject asstMsg;
            asstMsg.insert(QStringLiteral("role"), QStringLiteral("assistant"));
            asstMsg.insert(QStringLiteral("content"), res.content);
            if (!res.reasoning.isEmpty()) asstMsg.insert(QStringLiteral("reasoning_content"), res.reasoning);
            asstMsg.insert(QStringLiteral("tool_calls"), tcJson);
            m_activeTurnConversation.append(asstMsg);

            AgentRunner::Context ctx;
            ctx.chatId = m_currentChatId;
            ctx.projectId = m_currentProjectId;
            ctx.memoryMode = memoryModeFromString(m_currentMemoryMode);
            ctx.executionMode = m_currentExecutionMode;
            ctx.mdSummaryEnabled = m_currentMarkdownSummaryEnabled;
            ctx.syncMarkdownArtifacts = m_currentArtifactsEnabled || m_currentMarkdownSummaryEnabled;
            ctx.defaultShellTimeoutSec = m_settings->agentShellTimeoutSec();
            ctx.maxOutputBytes = 12 * 1024;
            if (m_currentProjectId.has_value()) {
                const auto pOpt = m_db->getProject(*m_currentProjectId);
                if (pOpt.has_value()) {
                    ctx.workingDir = pOpt->workingDir;
                    ctx.permissionMode = pOpt->permissionMode;
                }
            }

            const int baseOffset = m_accumulatedToolStates.size();
            setTurnPhase(TurnPhase::ExecutingTools);
            m_agent->startBatch(
                normalizedCalls,
                ctx,
                [this, baseOffset](const QVector<ToolCallState>& batchStates, const QVector<QPair<QString, QString>>& batchSources) {
                    if (m_streamingRow < 0 || m_stopRequested.load(std::memory_order_acquire)) return;
                    QVector<ToolCallState> combined = m_accumulatedToolStates.mid(0, baseOffset);
                    combined.append(batchStates);
                    m_accumulatedToolStates = combined;

                    QJsonArray srcArr;
                    for (const auto& sp : m_accumulatedSources) {
                        srcArr.append(QJsonObject{{QStringLiteral("title"), sp.first}, {QStringLiteral("url"), sp.second}});
                    }
                    for (const auto& sp : batchSources) {
                        srcArr.append(QJsonObject{{QStringLiteral("title"), sp.first}, {QStringLiteral("url"), sp.second}});
                    }

                    m_messageModel->setToolCallsJson(m_streamingRow, QString::fromUtf8(QJsonDocument(ToolRegistry::toJsonArray(m_accumulatedToolStates)).toJson(QJsonDocument::Compact)));
                    m_messageModel->setSourcesJson(m_streamingRow, QString::fromUtf8(QJsonDocument(srcArr).toJson(QJsonDocument::Compact)));
                    m_checkpointDirty = true;
                    // Checkpoint immediately on every tool state transition so zero progress is ever lost
                    checkpointStreamingMessage();
                    emit scrollToBottomRequested();
                },
                [this, baseOffset](const QJsonArray& toolResultMessages) {
                    if (m_streamingRow < 0 || m_stopRequested.load(std::memory_order_acquire)) return;

                    int toolDeltaTok = 0;
                    for (const auto& tm : toolResultMessages) {
                        m_activeTurnConversation.append(tm);
                        toolDeltaTok += LlmClient::estimateMessageTokens(tm.toObject());
                    }

                    // Capture sources permanently into m_accumulatedSources
                    const auto curSrcArr = QJsonDocument::fromJson(m_messageModel->recordAt(m_streamingRow).sourcesJson.toUtf8()).array();
                    m_accumulatedSources.clear();
                    for (const auto& item : curSrcArr) {
                        const auto o = item.toObject();
                        m_accumulatedSources.append({o.value(QStringLiteral("title")).toString(), o.value(QStringLiteral("url")).toString()});
                    }

                    // Track if any completed tool in this batch already updated a Markdown session summary
                    for (int idx = baseOffset; idx < m_accumulatedToolStates.size(); ++idx) {
                        const auto& st = m_accumulatedToolStates.at(idx);
                        if (st.status != QStringLiteral("done")) continue;
                        if (st.name == QStringLiteral("artifact")
                            && st.meta.value(QStringLiteral("kind")).toString() == QStringLiteral("markdown")
                            && st.meta.value(QStringLiteral("isSessionSummary")).toBool()) {
                            m_turnMdSummaryUpdated = true;
                        } else if ((st.name == QStringLiteral("write_file") || st.name == QStringLiteral("edit_file"))
                                   && st.argumentsJson.contains(QStringLiteral("RESUMO_SESSAO.md"), Qt::CaseInsensitive)) {
                            m_turnMdSummaryUpdated = true;
                        }
                    }

                    // Immediately persist completed tool batch to SQLite
                    m_checkpointDirty = true;
                    checkpointStreamingMessage();

                    // Update live context estimate with ONLY the delta of new tool results
                    if (toolDeltaTok > 0) {
                        m_unmeasuredDeltaTokens += toolDeltaTok;
                        const int fullEst = estimateFullPayloadTokens();
                        m_usedContextTokens = (m_serverBaseContextTokens > 0)
                            ? qMax(m_serverBaseContextTokens + m_unmeasuredDeltaTokens, fullEst)
                            : fullEst;
                        m_turnBaseTokens = m_usedContextTokens;
                        m_streamedTurnChars = 0;
                        m_contextUsageIsExact = false;
                        if (m_currentChatId > 0) {
                            m_db->updateChatContextUsage(m_currentChatId, m_lastPromptTokens, m_lastCompletionTokens, m_usedContextTokens);
                        }
                        emit contextUsageChanged();
                    }

                    // Circuit breaker #1: stuck-loop detector (3 identical consecutive tool errors OR 3 identical consecutive tool calls)
                    QString stuckToolName;
                    QString repeatedCallToolName;
                    for (int idx = baseOffset; idx < m_accumulatedToolStates.size(); ++idx) {
                        const auto& st = m_accumulatedToolStates.at(idx);
                        const QString callSig = makeToolCallSignature(st);
                        if (callSig == m_lastToolCallSignature) {
                            ++m_consecutiveIdenticalCalls;
                        } else {
                            m_lastToolCallSignature = callSig;
                            m_consecutiveIdenticalCalls = 1;
                        }
                        if (m_consecutiveIdenticalCalls >= 6 && repeatedCallToolName.isEmpty()) {
                            repeatedCallToolName = st.name;
                        }

                        if (st.status == QStringLiteral("error")) {
                            const QString sig = makeToolErrorSignature(st);
                            if (sig == m_lastErrorToolSignature) {
                                ++m_consecutiveIdenticalErrors;
                            } else {
                                m_lastErrorToolSignature = sig;
                                m_consecutiveIdenticalErrors = 1;
                            }
                            if (m_consecutiveIdenticalErrors >= 3) {
                                stuckToolName = st.name;
                                break;
                            }
                        } else if (st.status == QStringLiteral("done")) {
                            m_lastErrorToolSignature.clear();
                            m_consecutiveIdenticalErrors = 0;
                        }
                    }

                    if (!stuckToolName.isEmpty()) {
                        m_pausedFromLoop = true;
                        pauseAgentTurn(
                            QStringLiteral("Loop travado detectado: a ferramenta '%1' falhou 3× seguidas com o mesmo erro (%2 passo(s) executados). Revise os detalhes ou clique para continuar.")
                                .arg(stuckToolName)
                                .arg(m_agentStepCount),
                            true);
                        return;
                    }

                    if (!repeatedCallToolName.isEmpty()) {
                        m_pausedFromLoop = true;
                        pauseAgentTurn(
                            QStringLiteral("Loop repetitivo detectado: a ferramenta '%1' foi chamada %2× seguidas com os mesmos argumentos (%3 passo(s) executados). Clique em Continuar para redirecionar o agente.")
                                .arg(repeatedCallToolName)
                                .arg(m_consecutiveIdenticalCalls)
                                .arg(m_agentStepCount),
                            true);
                        return;
                    }

                    if (m_consecutiveRepetitiveSteps >= 3) {
                        m_pausedFromLoop = true;
                        pauseAgentTurn(
                            QStringLiteral("Loop repetitivo detectado no raciocínio/resposta por 3 passos seguidos sem alterações em arquivos (%1 passo(s) executados). Clique em Continuar para focar o agente na próxima ação.")
                                .arg(m_agentStepCount),
                            true);
                        return;
                    }

                    // Circuit breaker #2: configurable max steps per turn (only active when toggle enabled)
                    const bool stepLimitEnabled = m_settings && m_settings->agentStepLimitEnabled();
                    const int effectiveStepLimit = stepLimitEnabled
                        ? (m_currentTurnStepLimit > 0 ? m_currentTurnStepLimit : m_settings->agentMaxSteps())
                        : 0;
                    if (stepLimitEnabled && effectiveStepLimit > 0 && m_agentStepCount >= effectiveStepLimit) {
                        const QString lastToolName = !m_accumulatedToolStates.isEmpty()
                            ? m_accumulatedToolStates.last().name
                            : QStringLiteral("ferramenta");
                        pauseAgentTurn(
                            QStringLiteral("Limite de %1 passo(s) atingido (%2 chamada(s) de ferramenta executadas; última: %3).")
                                .arg(effectiveStepLimit)
                                .arg(m_accumulatedToolStates.size())
                                .arg(lastToolName),
                            true);
                        return;
                    }

                    sendAgentFollowUp();
                });
            return;
        }

        // Handle finish_reason == "length" explicitly — NEVER silently stop pretending the turn succeeded!
        if (res.finishReason == QStringLiteral("length")) {
            closeOpenTextAndReasoningSegments();
            const QString segsJson = serializeActiveSegments();
            m_messageModel->setSegmentsJson(m_streamingRow, segsJson);
            MessageRecord rec = m_messageModel->recordAt(m_streamingRow);
            rec.segmentsJson = segsJson;
            rec.promptTokens = res.promptTokens;
            rec.completionTokens = res.completionTokens;
            rec.tokPerSec = tps;
            rec.elapsedMs = elapsedMs;
            m_db->updateMessage(rec);
            m_messageModel->updateMessageRecord(m_streamingRow, rec);

            m_liveTokPerSec = tps;
            m_liveElapsedMs = elapsedMs;
            emit liveMetricsChanged();

            if (res.promptTokens > 0 || res.completionTokens > 0) {
                calibrateFromServerUsage(res.promptTokens, res.completionTokens);
            } else {
                recomputeContextEstimate(true);
            }

            m_pausedFromLength = true;
            m_pausedPartialContent = res.content;
            const int maxTok = m_settings ? m_settings->maxTokens() : 0;
            QString reason;
            if (res.content.trimmed().isEmpty()) {
                reason = (maxTok > 0)
                    ? QStringLiteral("Limite de saída (Max Tok = %1) atingido durante o pensamento antes de gerar resposta ou editar arquivos. Defina Max Tok = 0 (Ilimitado) em Contexto & Amostragem e clique em Continuar.").arg(maxTok)
                    : QStringLiteral("Geração interrompida por limite de tokens (finish_reason=length) durante o pensamento sem resposta. Clique em Continuar para retomar.");
            } else {
                reason = (maxTok > 0)
                    ? QStringLiteral("Resposta interrompida ao atingir o limite Max Tok (%1). Aumente Max Tok (ou defina 0 = Ilimitado) e clique em Continuar.").arg(maxTok)
                    : QStringLiteral("Resposta interrompida ao atingir o limite de tokens da janela de contexto. Clique em Continuar para retomar.");
            }
            pauseAgentTurn(reason, true);
            return;
        }

        // Finalize assistant message in DB & model
        m_streamFlushTimer.stop();
        m_dbCheckpointTimer.stop();
        closeOpenTextAndReasoningSegments();

        const bool wasAborted = (res.finishReason == QStringLiteral("aborted"));
        const QString finalStatus = wasAborted ? QStringLiteral("interrupted") : QStringLiteral("done");

        const QString finalSegmentsJson = serializeActiveSegments();
        m_messageModel->setSegmentsJson(m_streamingRow, finalSegmentsJson);

        MessageRecord rec = m_messageModel->recordAt(m_streamingRow);
        const int64_t finishedChatId = m_currentChatId;
        rec.segmentsJson = finalSegmentsJson;
        rec.promptTokens = res.promptTokens;
        rec.completionTokens = res.completionTokens;
        rec.tokPerSec = tps;
        rec.elapsedMs = elapsedMs;
        rec.status = finalStatus;
        m_db->updateMessage(rec);
        m_messageModel->finishStreaming(m_streamingRow, res.promptTokens, res.completionTokens, tps, elapsedMs, finalStatus);

        // If the user switched "Resumo .md" ON mid-stream (after the final request was already dispatched)
        // and the model hadn't already updated RESUMO_SESSAO.md in this turn, sync the final clean markdown response
        // into the single canonical session file so the live toggle ALWAYS takes effect before answering finishes!
        if (!wasAborted
            && m_currentMarkdownSummaryEnabled
            && !m_turnMdSummaryUpdated
            && m_mdSummaryToggledDuringTurn
            && !m_turnMdSummaryAtDispatch
            && m_artifacts) {
            QString finalSummaryBody = rec.content.trimmed();
            if (!m_activeSegments.isEmpty()) {
                int lastToolIdx = -1;
                for (int i = 0; i < m_activeSegments.size(); ++i) {
                    if (m_activeSegments.at(i).type == QStringLiteral("tool")) {
                        lastToolIdx = i;
                    }
                }
                if (lastToolIdx >= 0) {
                    QStringList tailTexts;
                    for (int i = lastToolIdx + 1; i < m_activeSegments.size(); ++i) {
                        if (m_activeSegments.at(i).type == QStringLiteral("text")) {
                            const QString t = m_activeSegments.at(i).text.trimmed();
                            if (!t.isEmpty()) tailTexts.append(t);
                        }
                    }
                    if (!tailTexts.isEmpty()) {
                        finalSummaryBody = tailTexts.join(QStringLiteral("\n\n"));
                    }
                }
            }
            if (finalSummaryBody.size() >= 80) {
                const QString summaryTitle = m_currentChatTitle.trimmed().isEmpty()
                    ? QStringLiteral("Resumo da Sessão")
                    : m_currentChatTitle.trimmed();
                m_artifacts->upsertSessionSummaryMarkdown(
                    m_currentChatId,
                    m_currentProjectId,
                    summaryTitle,
                    finalSummaryBody,
                    QStringLiteral("Resumo da sessão atualizado ao ativar .md"));
            }
        }

        m_streamingRow = -1;
        m_activeTurnConversation = QJsonArray();
        m_turnMdSummaryUpdated = false;
        m_mdSummaryToggledDuringTurn = false;
        m_turnMdSummaryAtDispatch = false;
        m_midTurnCompactedSinceLastStep = false;
        m_pendingContinuation.clear();
        if (m_activity) m_activity->setAgentIdle();
        m_liveTokPerSec = tps;
        m_liveElapsedMs = elapsedMs;
        emit liveMetricsChanged();
        setTurnPhase(TurnPhase::Idle);

        if (res.promptTokens > 0 || res.completionTokens > 0) {
            calibrateFromServerUsage(res.promptTokens, res.completionTokens);
        } else {
            recomputeContextEstimate(true);
        }

        // Auto-generate smart short chat title once right after 1st completed turn
        if (!wasAborted && !m_agentPaused && finishedChatId > 0) {
            maybeScheduleAutoTitleAfterFirstTurn(finishedChatId, rec.content);
        }

        // Auto-drain next queued message if turn finished normally
        if (!wasAborted && !m_agentPaused) {
            scheduleDrainQueuedMessage();
        }
    });

    connect(m_llm, &LlmClient::streamError, this, [this](const QString& msg) {
        if (m_turnPhase == TurnPhase::Compacting || m_stopRequested.load(std::memory_order_acquire)) return;
        m_streamFlushTimer.stop();
        m_dbCheckpointTimer.stop();
        flushStreamingBuffers(false);

        m_lastError = msg;
        emit errorChanged();
        if (m_streamingRow >= 0) {
            closeOpenTextAndReasoningSegments();
            MessageRecord rec = m_messageModel->recordAt(m_streamingRow);
            if (rec.content.isEmpty()) {
                rec.content = QStringLiteral("[Erro: %1]").arg(msg);
                if (!m_activeSegments.isEmpty()) {
                    m_activeSegments.append({QStringLiteral("text"), rec.content, QString()});
                }
            }
            rec.segmentsJson = serializeActiveSegments();
            rec.status = QStringLiteral("error");
            rec.elapsedMs = m_liveElapsedMs;
            m_db->updateMessage(rec);
            m_messageModel->updateMessageRecord(m_streamingRow, rec);
            m_messageModel->finishStreaming(m_streamingRow, rec.promptTokens, rec.completionTokens, m_liveTokPerSec, m_liveElapsedMs, QStringLiteral("error"));
        }
        m_streamingRow = -1;
        m_activeTurnConversation = QJsonArray();
        m_midTurnCompactedSinceLastStep = false;
        m_pendingContinuation.clear();
        if (m_activity) m_activity->setAgentIdle();
        setTurnPhase(TurnPhase::Idle);
        recomputeContextEstimate(true);
    });

    m_qwenSwitchTimer.setInterval(1200);
    connect(&m_qwenSwitchTimer, &QTimer::timeout, this, &AppController::pollQwenSwitchReady);

    connect(m_llm, &LlmClient::modelsInfoReceived, this,
            [this](bool ok, const QStringList& models, int contextLength, const QString& architecture, const QString& statusValue) {
        if (!ok) {
            if (m_switchingToQwen) {
                m_switchModelsProbed = false;
            }
            return;
        }
        if (contextLength > 0 && m_currentContextLimit > contextLength) {
            setCurrentContextLimit(contextLength);
        }
        QString detected;
        const QString arch = architecture.toLower();
        if (arch.contains(QStringLiteral("glimmer"))) {
            detected = QStringLiteral("glimmer");
        } else if (arch.contains(QStringLiteral("qwen"))) {
            detected = QStringLiteral("qwen4");
        }
        if (!detected.isEmpty() && m_activeLlmEngine != detected) {
            m_activeLlmEngine = detected;
            const QString normEff = normalizeEffortForEngine(m_currentEffort, m_activeLlmEngine);
            if (normEff != m_currentEffort) {
                m_currentEffort = normEff;
                persistActiveChatSettings();
                emit chatSettingsChanged();
            }
            if (m_settings) m_settings->setLastActiveLlmEngine(m_activeLlmEngine);
            emit activeLlmEngineChanged();
        }
        if (m_switchingToQwen) {
            const bool loadedOk = !models.isEmpty()
                && (statusValue.isEmpty() || statusValue == QStringLiteral("loaded"));
            if (loadedOk) {
                m_switchModelsReady = true;
                const QString activeEng = (m_hub && m_hub->reachable()) ? m_hub->activeEngine() : detected;
                const bool targetMatched = m_switchingTargetEngine.isEmpty()
                    || activeEng == m_switchingTargetEngine
                    || detected == m_switchingTargetEngine
                    || activeEng == QStringLiteral("qwen4")
                    || activeEng == QStringLiteral("glimmer");
                if (targetMatched) {
                    const int64_t msgId = m_pendingSwitchUserMsgId;
                    const QString finalEng = !detected.isEmpty()
                        ? detected
                        : (!m_switchingTargetEngine.isEmpty() ? m_switchingTargetEngine : activeEng);
                    if ((finalEng == QStringLiteral("qwen4") || finalEng == QStringLiteral("glimmer")) && m_settings) {
                        m_settings->setLastActiveLlmEngine(finalEng);
                    }
                    syncActiveLlmEngine();
                    cancelQwenAutoSwitch();
                    if (msgId > 0) {
                        startLlmTurn(msgId);
                    }
                }
            } else {
                m_switchModelsProbed = false;
            }
        }
    });

    m_titleGenerator = new ChatTitleGenerator(m_settings, this);
    m_statusNoticeTimer.setSingleShot(true);
    connect(&m_statusNoticeTimer, &QTimer::timeout, this, &AppController::clearStatusNotice);

    reloadAll();
}

void AppController::setHubClient(HubClient* hub)
{
    if (m_hub == hub) return;
    if (m_hub) {
        disconnect(m_hub, nullptr, this, nullptr);
    }
    m_hub = hub;
    if (m_hub) {
        connect(m_hub, &HubClient::statusChanged, this, &AppController::syncActiveLlmEngine);
        syncActiveLlmEngine();
    }
}

void AppController::setServerManager(ServerManager* serverManager)
{
    if (m_serverManager == serverManager) return;
    if (m_serverManager) {
        disconnect(m_serverManager, nullptr, this, nullptr);
    }
    m_serverManager = serverManager;
    if (m_serverManager) {
        connect(m_serverManager, &ServerManager::telemetryChanged, this, &AppController::syncActiveLlmEngine);
        syncActiveLlmEngine();
    }
}

void AppController::setSpeechController(QObject* speech)
{
    m_speech = speech;
}

void AppController::setNativeFileDialog(QObject* dialog)
{
    m_nativeDialog = dialog;
}

QString AppController::normalizeEffortForEngine(const QString& effort, const QString& engine)
{
    const QString eff = effort.trimmed().toLower();
    const QString eng = engine.trimmed().toLower();
    if (eng == QStringLiteral("glimmer")) {
        if (eff == QStringLiteral("off") || eff == QStringLiteral("none") || eff == QStringLiteral("minimal")) {
            return QStringLiteral("low");
        }
        if (eff == QStringLiteral("low") || eff == QStringLiteral("medium")
            || eff == QStringLiteral("high") || eff == QStringLiteral("xhigh")) {
            return eff;
        }
        return QStringLiteral("high");
    }
    // Default / Qwen4
    if (eff == QStringLiteral("none") || eff == QStringLiteral("off")) {
        return QStringLiteral("off");
    }
    if (eff == QStringLiteral("medium")) {
        return QStringLiteral("high");
    }
    if (eff == QStringLiteral("low") || eff == QStringLiteral("high") || eff == QStringLiteral("xhigh")) {
        return eff;
    }
    return QStringLiteral("high");
}

QStringList AppController::reasoningEffortsForEngine(const QString& engine)
{
    if (engine.trimmed().toLower() == QStringLiteral("glimmer")) {
        return {QStringLiteral("low"), QStringLiteral("medium"), QStringLiteral("high"), QStringLiteral("xhigh")};
    }
    return {QStringLiteral("off"), QStringLiteral("low"), QStringLiteral("high"), QStringLiteral("xhigh")};
}

QStringList AppController::availableReasoningEfforts() const
{
    return reasoningEffortsForEngine(m_activeLlmEngine);
}

void AppController::syncActiveLlmEngine()
{
    QString detected;
    bool healthy = false;
    if (m_hub && m_hub->reachable()) {
        const QString hubEng = m_hub->activeEngine().trimmed().toLower();
        if (hubEng == QStringLiteral("qwen4") || hubEng == QStringLiteral("glimmer")) {
            detected = hubEng;
            healthy = m_hub->activeHealthy();
        }
    }
    if (detected.isEmpty() && m_serverManager && m_serverManager->serverOnline()) {
        const QString srvEng = m_serverManager->detectedLlmEngine();
        if (srvEng == QStringLiteral("qwen4") || srvEng == QStringLiteral("glimmer")) {
            detected = srvEng;
            healthy = m_serverManager->serverLoaded();
        }
    }

    if (healthy && (detected == QStringLiteral("qwen4") || detected == QStringLiteral("glimmer")) && m_settings) {
        m_settings->setLastActiveLlmEngine(detected);
    }

    if (m_activeLlmEngine != detected) {
        m_activeLlmEngine = detected;
        if (m_activeLlmEngine == QStringLiteral("glimmer") || m_activeLlmEngine == QStringLiteral("qwen4")) {
            const QString normEff = normalizeEffortForEngine(m_currentEffort, m_activeLlmEngine);
            if (normEff != m_currentEffort) {
                m_currentEffort = normEff;
                persistActiveChatSettings();
                emit chatSettingsChanged();
            }
        }
        emit activeLlmEngineChanged();
    }
}

bool AppController::needsChatEngineStart() const
{
    if (!m_hub || !m_hub->reachable()) return false;
    if (!m_settings || m_settings->serverPort() != m_hubManagedPort) return false;
    const QString hubEng = m_hub->activeEngine().trimmed().toLower();
    const bool hubChatEngineActive = (hubEng == QStringLiteral("qwen4") || hubEng == QStringLiteral("glimmer"));
    if (!hubChatEngineActive) return true;
    return !m_hub->activeHealthy() && !m_hub->activeLoading();
}

QString AppController::resolveConfiguredChatEngine() const
{
    const QString pref = m_settings ? m_settings->defaultChatEngine().trimmed().toLower() : QStringLiteral("ask");
    if (pref == QStringLiteral("qwen4") || pref == QStringLiteral("glimmer")) {
        return pref;
    }
    if (pref == QStringLiteral("last")) {
        const QString last = m_settings ? m_settings->lastActiveLlmEngine().trimmed().toLower() : QStringLiteral("qwen4");
        return (last == QStringLiteral("glimmer")) ? QStringLiteral("glimmer") : QStringLiteral("qwen4");
    }
    return QStringLiteral("ask");
}

void AppController::beginLlmEngineSwitch(const QString& targetEngine, int64_t pendingUserMessageId)
{
    const QString normEng = (targetEngine.trimmed().toLower() == QStringLiteral("glimmer"))
        ? QStringLiteral("glimmer")
        : QStringLiteral("qwen4");
    const QString profile = (normEng == QStringLiteral("glimmer"))
        ? QStringLiteral("glimmer-256k")
        : QStringLiteral("qwen4-256k");

    m_switchingToQwen = true;
    m_switchingTargetEngine = normEng;
    m_pendingSwitchUserMsgId = pendingUserMessageId;
    m_qwenSwitchTicks = 0;
    m_switchModelsProbed = false;
    m_switchModelsReady = false;
    m_engineSwitchStatus = (normEng == QStringLiteral("glimmer"))
        ? QStringLiteral("Iniciando Muse Glimmer 1.5...")
        : QStringLiteral("Iniciando Qwen4...");
    emit engineSwitchChanged();

    if (m_hub) {
        m_hub->switchEngine(normEng, profile);
    }
    m_qwenSwitchTimer.start();
}

void AppController::beginQwenAutoSwitch(int64_t pendingUserMessageId)
{
    beginLlmEngineSwitch(QStringLiteral("qwen4"), pendingUserMessageId);
}

void AppController::startChatEngine(const QString& engine)
{
    if (!m_hub || !m_hub->reachable()) return;
    beginLlmEngineSwitch(engine, 0);
}

void AppController::cancelQwenAutoSwitch()
{
    m_qwenSwitchTimer.stop();
    if (m_switchingToQwen || !m_engineSwitchStatus.isEmpty() || !m_switchingTargetEngine.isEmpty()) {
        m_switchingToQwen = false;
        m_switchingTargetEngine.clear();
        m_pendingSwitchUserMsgId = 0;
        m_switchModelsProbed = false;
        m_switchModelsReady = false;
        m_engineSwitchStatus.clear();
        emit engineSwitchChanged();
    }
}

void AppController::pollQwenSwitchReady()
{
    if (!m_switchingToQwen) {
        m_qwenSwitchTimer.stop();
        return;
    }
    ++m_qwenSwitchTicks;
    if (!m_hub || !m_hub->reachable()) {
        cancelQwenAutoSwitch();
        m_lastError = QStringLiteral("Hub inacessível ao tentar iniciar o motor LLM.");
        emit errorChanged();
        return;
    }
    const QString target = m_switchingTargetEngine;
    const QString activeEng = m_hub->activeEngine().trimmed().toLower();
    const bool isChatLlm = (activeEng == QStringLiteral("qwen4") || activeEng == QStringLiteral("glimmer"));
    const bool engineMatches = target.isEmpty() ? isChatLlm : (activeEng == target);
    const QString targetLabel = (target == QStringLiteral("glimmer"))
        ? QStringLiteral("Muse Glimmer 1.5")
        : QStringLiteral("Qwen4");

    const QString hubErr = m_hub->lastError().trimmed();
    if (m_qwenSwitchTicks >= 2 && !hubErr.isEmpty() && !m_hub->switching()
        && (activeEng.isEmpty() || activeEng == QStringLiteral("offline"))) {
        cancelQwenAutoSwitch();
        m_lastError = QStringLiteral("Falha ao iniciar %1: %2").arg(targetLabel, hubErr);
        emit errorChanged();
        return;
    }

    if (engineMatches && m_hub->activeHealthy()) {
        if (m_switchModelsReady) {
            const int64_t msgId = m_pendingSwitchUserMsgId;
            if (m_settings && (activeEng == QStringLiteral("qwen4") || activeEng == QStringLiteral("glimmer"))) {
                m_settings->setLastActiveLlmEngine(activeEng);
            }
            syncActiveLlmEngine();
            cancelQwenAutoSwitch();
            if (msgId > 0) {
                startLlmTurn(msgId);
            }
            return;
        }
        if (!m_switchModelsProbed && m_llm) {
            m_switchModelsProbed = true;
            m_engineSwitchStatus = QStringLiteral("Aguardando %1 responder em /v1/models...").arg(targetLabel);
            emit engineSwitchChanged();
            m_llm->fetchModels();
        }
    }
    if (m_qwenSwitchTicks > 100) {
        cancelQwenAutoSwitch();
        m_lastError = QStringLiteral("Tempo limite aguardando %1 (Basalt-Ada) ficar pronto.").arg(targetLabel);
        emit errorChanged();
        return;
    }
    m_hub->refreshStatus();
}

double AppController::contextFillRatio() const
{
    if (m_usedContextTokens <= 0) return 0.0;
    return qBound(0.0, static_cast<double>(m_usedContextTokens) / static_cast<double>(qMax(1, m_currentContextLimit)), 1.0);
}

int AppController::effectiveOutputReserve() const
{
    if (m_currentContextLimit >= 65536) {
        return 16384;
    }
    return qMax(2048, m_currentContextLimit / 4);
}

int AppController::hardContextLimit() const
{
    return qMax(4096, m_currentContextLimit - effectiveOutputReserve());
}

int AppController::compactTriggerTokens() const
{
    const int hard = hardContextLimit();
    if (!m_settings) {
        return qBound(4096, static_cast<int>((static_cast<qint64>(m_currentContextLimit) * 88) / 100), hard);
    }
    const int fixed = m_settings->autoCompactFixedTokens();
    if (fixed > 0) {
        return qBound(4096, fixed, hard);
    }
    const int pct = qBound(50, m_settings->autoCompactThresholdPercent(), 95);
    const int byPct = static_cast<int>((static_cast<qint64>(m_currentContextLimit) * pct) / 100);
    return qBound(4096, byPct, hard);
}

void AppController::setCompactionSummaryTimeoutMs(int ms)
{
    m_compactionSummaryTimeoutMs = qBound(250, ms, 120000);
}

QString AppController::turnPhaseName() const
{
    switch (m_turnPhase) {
        case TurnPhase::Idle: return QStringLiteral("idle");
        case TurnPhase::Compacting: return QStringLiteral("compacting");
        case TurnPhase::Streaming: return QStringLiteral("streaming");
        case TurnPhase::ExecutingTools: return QStringLiteral("executing_tools");
    }
    return QStringLiteral("idle");
}

void AppController::setTurnPhase(TurnPhase phase)
{
    const bool phaseChanged = (m_turnPhase != phase);
    m_turnPhase = phase;
    const bool nextGenerating = (phase != TurnPhase::Idle);
    const bool genChanged = (m_isGenerating != nextGenerating);
    m_isGenerating = nextGenerating;
    if (phaseChanged) {
        emit turnPhaseChanged();
    }
    if (genChanged) {
        emit generatingChanged();
    }
}

QString AppController::formatCompactTokenCount(int tokens)
{
    const int v = qMax(0, tokens);
    if (v < 1000) return QString::number(v);
    if (v < 100000) return QString::number(static_cast<double>(v) / 1000.0, 'f', 1) + QStringLiteral("k");
    return QString::number(qRound(static_cast<double>(v) / 1000.0)) + QStringLiteral("k");
}

QJsonArray AppController::sanitizeToolSequence(const QJsonArray& seq)
{
    QJsonArray clean;
    int i = 0;
    const int n = seq.size();
    while (i < n) {
        const QJsonObject obj = seq.at(i).toObject();
        const QString role = obj.value(QStringLiteral("role")).toString();
        if (role == QStringLiteral("tool")) {
            // Never allow an orphan tool result without a preceding assistant(tool_calls)
            ++i;
            continue;
        }
        if (role == QStringLiteral("assistant")) {
            const QJsonArray tcs = obj.value(QStringLiteral("tool_calls")).toArray();
            if (!tcs.isEmpty()) {
                QSet<QString> expectedIds;
                for (const auto& tc : tcs) {
                    const QString id = tc.toObject().value(QStringLiteral("id")).toString();
                    if (!id.isEmpty()) expectedIds.insert(id);
                }
                QVector<QJsonObject> matchedTools;
                QSet<QString> foundIds;
                int j = i + 1;
                while (j < n && seq.at(j).toObject().value(QStringLiteral("role")).toString() == QStringLiteral("tool")) {
                    const QJsonObject toolObj = seq.at(j).toObject();
                    const QString tid = toolObj.value(QStringLiteral("tool_call_id")).toString();
                    if (expectedIds.contains(tid) && !foundIds.contains(tid)) {
                        foundIds.insert(tid);
                        matchedTools.append(toolObj);
                    }
                    ++j;
                }
                // Only keep complete atomic assistant(tool_calls) -> tool(results) pairs
                if (!expectedIds.isEmpty() && foundIds.size() == expectedIds.size()) {
                    clean.append(obj);
                    for (const auto& tm : matchedTools) {
                        clean.append(tm);
                    }
                }
                i = j;
                continue;
            }
        }
        clean.append(obj);
        ++i;
    }
    return clean;
}

void AppController::flushStreamingNow()
{
    flushStreamingBuffers(true);
}

QString AppController::serializeActiveSegments() const
{
    if (m_activeSegments.isEmpty()) {
        return QStringLiteral("[]");
    }
    QJsonArray arr;
    for (const auto& seg : m_activeSegments) {
        QJsonObject obj;
        obj.insert(QStringLiteral("type"), seg.type);
        if (seg.type == QStringLiteral("tool")) {
            obj.insert(QStringLiteral("toolCallId"), seg.toolCallId);
        } else {
            obj.insert(QStringLiteral("text"), seg.text);
        }
        arr.append(obj);
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void AppController::hydrateActiveSegmentsFromJson(const QString& json)
{
    m_activeSegments.clear();
    m_openReasoningSegmentIdx = -1;
    m_openTextSegmentIdx = -1;
    const QJsonArray arr = QJsonDocument::fromJson(json.toUtf8()).array();
    for (const auto& item : arr) {
        const QJsonObject obj = item.toObject();
        const QString type = obj.value(QStringLiteral("type")).toString();
        if (type == QStringLiteral("tool")) {
            m_activeSegments.append({type, QString(), obj.value(QStringLiteral("toolCallId")).toString()});
        } else if (type == QStringLiteral("text") || type == QStringLiteral("reasoning")) {
            m_activeSegments.append({type, obj.value(QStringLiteral("text")).toString(), QString()});
        }
    }
}

void AppController::closeOpenTextAndReasoningSegments()
{
    if (m_openTextSegmentIdx >= 0 && m_openTextSegmentIdx < m_activeSegments.size()) {
        if (m_activeSegments.at(m_openTextSegmentIdx).text.trimmed().isEmpty()) {
            m_activeSegments.removeAt(m_openTextSegmentIdx);
            if (m_openReasoningSegmentIdx > m_openTextSegmentIdx) {
                --m_openReasoningSegmentIdx;
            }
        }
    }
    if (m_openReasoningSegmentIdx >= 0 && m_openReasoningSegmentIdx < m_activeSegments.size()) {
        if (m_activeSegments.at(m_openReasoningSegmentIdx).text.trimmed().isEmpty()) {
            m_activeSegments.removeAt(m_openReasoningSegmentIdx);
        }
    }
    m_openTextSegmentIdx = -1;
    m_openReasoningSegmentIdx = -1;
    m_needContentStepBreak = true;
    m_needReasoningStepBreak = true;
}

void AppController::flushStreamingBuffers(bool emitScroll)
{
    const bool hasDeltas = (!m_pendingReasoningDelta.isEmpty() || !m_pendingContentDelta.isEmpty());
    if (m_streamingRow >= 0 && hasDeltas) {
        const MessageRecord currentRec = m_messageModel->recordAt(m_streamingRow);
        QString reasoningToAppend;
        QString contentToAppend;
        bool segmentsTouched = false;

        if (!m_pendingReasoningDelta.isEmpty()) {
            QString rDelta = m_pendingReasoningDelta;
            m_pendingReasoningDelta.clear();
            if (m_openReasoningSegmentIdx < 0) {
                const QString cleaned = stripLeadingNewlines(rDelta);
                if (!cleaned.isEmpty()) {
                    m_openTextSegmentIdx = -1;
                    m_activeSegments.append({QStringLiteral("reasoning"), cleaned, QString()});
                    m_openReasoningSegmentIdx = m_activeSegments.size() - 1;
                    segmentsTouched = true;
                    if (m_needReasoningStepBreak) {
                        reasoningToAppend = formatDeltaWithParagraphBreak(currentRec.reasoningContent, cleaned);
                        m_needReasoningStepBreak = false;
                    } else {
                        reasoningToAppend = cleaned;
                    }
                }
            } else {
                m_activeSegments[m_openReasoningSegmentIdx].text += rDelta;
                segmentsTouched = true;
                reasoningToAppend = rDelta;
            }
        }

        if (!m_pendingContentDelta.isEmpty()) {
            QString cDelta = m_pendingContentDelta;
            m_pendingContentDelta.clear();
            if (m_openTextSegmentIdx < 0) {
                const QString cleaned = stripLeadingNewlines(cDelta);
                if (!cleaned.isEmpty()) {
                    if (m_openReasoningSegmentIdx >= 0
                        && m_openReasoningSegmentIdx < m_activeSegments.size()
                        && m_activeSegments.at(m_openReasoningSegmentIdx).text.trimmed().isEmpty()) {
                        m_activeSegments.removeAt(m_openReasoningSegmentIdx);
                    }
                    m_openReasoningSegmentIdx = -1;
                    m_activeSegments.append({QStringLiteral("text"), cleaned, QString()});
                    m_openTextSegmentIdx = m_activeSegments.size() - 1;
                    segmentsTouched = true;
                    if (m_needContentStepBreak) {
                        contentToAppend = formatDeltaWithParagraphBreak(currentRec.content, cleaned);
                        m_needContentStepBreak = false;
                    } else {
                        contentToAppend = cleaned;
                    }
                }
            } else {
                m_activeSegments[m_openTextSegmentIdx].text += cDelta;
                segmentsTouched = true;
                contentToAppend = cDelta;
            }
        }

        if (!reasoningToAppend.isEmpty() || !contentToAppend.isEmpty() || segmentsTouched) {
            m_messageModel->appendStreamDeltas(
                m_streamingRow,
                reasoningToAppend,
                contentToAppend,
                segmentsTouched ? serializeActiveSegments() : QString());

            // Update live streaming context usage smoothly every flush (~45ms)
            const int liveEst = m_turnBaseTokens + approxTokensForChars(m_streamedTurnChars);
            if (liveEst != m_usedContextTokens) {
                m_usedContextTokens = liveEst;
                m_contextUsageIsExact = false;
                emit contextUsageChanged();
            }
            if (emitScroll) {
                emit scrollToBottomRequested();
            }

            // Live degeneration/repetition guard (catches infinite ", Adie, Adie..." loops during streaming)
            if (m_isGenerating && !m_stopRequested.load(std::memory_order_acquire)
                && (m_streamedTurnChars - m_lastRepetitionCheckChars >= 256)) {
                m_lastRepetitionCheckChars = static_cast<int>(m_streamedTurnChars);
                if (checkStreamingRepetitionLoop()) {
                    return;
                }
            }
        }
    }

    if (m_metricsDirty) {
        m_metricsDirty = false;
        m_liveTokPerSec = m_pendingLiveTps;
        m_liveElapsedMs = m_pendingLiveElapsedMs;
        emit liveMetricsChanged();
    }

    if (!m_isGenerating && m_pendingReasoningDelta.isEmpty() && m_pendingContentDelta.isEmpty() && !m_metricsDirty) {
        m_streamFlushTimer.stop();
    }
}

void AppController::checkpointStreamingMessage()
{
    if (m_streamingRow < 0 || !m_checkpointDirty) return;
    flushStreamingBuffers(false);
    if (m_streamingRow < 0) return;

    MessageRecord rec = m_messageModel->recordAt(m_streamingRow);
    if (rec.id <= 0) return;
    rec.elapsedMs = m_liveElapsedMs;
    rec.tokPerSec = m_liveTokPerSec;
    rec.status = QStringLiteral("streaming");
    m_db->updateMessage(rec);
    if (m_currentChatId > 0 && m_usedContextTokens > 0) {
        m_db->updateChatContextUsage(m_currentChatId, m_lastPromptTokens, m_lastCompletionTokens, m_usedContextTokens);
    }
    m_checkpointDirty = false;
}

void AppController::pauseAgentTurn(const QString& reason, bool canContinue)
{
    m_streamFlushTimer.stop();
    m_dbCheckpointTimer.stop();
    flushStreamingBuffers(false);

    if (m_streamingRow >= 0) {
        MessageRecord rec = m_messageModel->recordAt(m_streamingRow);
        rec.elapsedMs = m_liveElapsedMs;
        rec.tokPerSec = m_liveTokPerSec;
        rec.status = QStringLiteral("done");
        m_db->updateMessage(rec);
        m_messageModel->finishStreaming(m_streamingRow, rec.promptTokens, rec.completionTokens, m_liveTokPerSec, m_liveElapsedMs, QStringLiteral("done"));
        m_pausedStreamingRow = m_streamingRow;
        m_pausedChatId = m_currentChatId;
    }

    m_streamingRow = -1;
    m_pendingContinuation.clear();
    m_agentPaused = true;
    m_agentPauseReason = reason;
    m_agentPauseCanContinue = canContinue;
    if (m_activity) m_activity->setAgentIdle();

    setTurnPhase(TurnPhase::Idle);
    emit agentPauseChanged();
    emit scrollToBottomRequested();
}

bool AppController::checkStreamingRepetitionLoop()
{
    if (m_streamingRow < 0 || m_streamingRow >= m_messageModel->rowCount()) return false;

    int targetSegIdx = -1;
    bool isReasoningLoop = false;
    if (m_openTextSegmentIdx >= 0 && m_openTextSegmentIdx < m_activeSegments.size()) {
        targetSegIdx = m_openTextSegmentIdx;
    } else if (m_openReasoningSegmentIdx >= 0 && m_openReasoningSegmentIdx < m_activeSegments.size()) {
        targetSegIdx = m_openReasoningSegmentIdx;
        isReasoningLoop = true;
    }
    if (targetSegIdx < 0) return false;

    const QString& segText = m_activeSegments.at(targetSegIdx).text;
    int cutPos = -1;
    QString unitSample;
    if (!detectStreamingRepetitionTail(segText, &cutPos, &unitSample)) {
        return false;
    }

    qWarning().noquote() << QStringLiteral("[LoopGuard] Live repetition loop detected (%1, unit='%2', len=%3, cut=%4)")
                                .arg(isReasoningLoop ? QStringLiteral("reasoning") : QStringLiteral("content"))
                                .arg(unitSample)
                                .arg(segText.size())
                                .arg(cutPos);

    // Block further SSE deltas/finished callbacks from the aborted stream before aborting
    m_stopRequested.store(true, std::memory_order_release);
    m_streamFlushTimer.stop();
    m_dbCheckpointTimer.stop();
    m_pendingReasoningDelta.clear();
    m_pendingContentDelta.clear();
    m_llm->abort();

    // Trim runaway repeated tail so the chat bubble & DB stay clean and fast
    const int removedChars = qMax(0, segText.size() - qMax(0, cutPos));
    const QString cleanedSeg = segText.left(qMax(0, cutPos)).trimmed();
    m_activeSegments[targetSegIdx].text = cleanedSeg;
    closeOpenTextAndReasoningSegments();

    MessageRecord rec = m_messageModel->recordAt(m_streamingRow);
    if (isReasoningLoop) {
        if (removedChars > 0 && removedChars < rec.reasoningContent.size()) {
            rec.reasoningContent.chop(removedChars);
            rec.reasoningContent = rec.reasoningContent.trimmed();
        }
    } else {
        if (removedChars > 0 && removedChars < rec.content.size()) {
            rec.content.chop(removedChars);
            rec.content = rec.content.trimmed();
        }
    }
    rec.segmentsJson = serializeActiveSegments();
    m_db->updateMessage(rec);
    m_messageModel->updateMessageRecord(m_streamingRow, rec);

    m_pausedFromLoop = true;
    const QString reason = QStringLiteral(
        "Loop de repetição detectado durante a geração (trecho \"%1\" repetido em ciclo; %2 caracteres repetitivos descartados). "
        "Clique em Continuar para redirecionar ou envie uma nova instrução.")
        .arg(unitSample.isEmpty() ? QStringLiteral("...") : unitSample)
        .arg(removedChars);
    pauseAgentTurn(reason, true);
    return true;
}

void AppController::clearAgentPauseState()
{
    const bool wasPaused = m_agentPaused || !m_agentPauseReason.isEmpty() || m_agentPauseCanContinue;
    m_agentPaused = false;
    m_agentPauseCanContinue = false;
    m_agentPauseReason.clear();
    m_pausedStreamingRow = -1;
    m_pausedChatId = 0;
    m_pausedFromLength = false;
    m_pausedFromLoop = false;
    m_pausedPartialContent.clear();
    if (wasPaused) {
        emit agentPauseChanged();
    }
}

void AppController::continueAgentSteps(int extraSteps)
{
    if (!m_agentPaused || m_isGenerating) return;
    if (m_pausedChatId != m_currentChatId || m_pausedStreamingRow < 0 || m_pausedStreamingRow >= m_messageModel->rowCount()) {
        clearAgentPauseState();
        return;
    }

    const bool resumeFromLength = m_pausedFromLength;
    const bool resumeFromLoop = m_pausedFromLoop;
    const QString partialContent = m_pausedPartialContent;

    m_streamingRow = m_pausedStreamingRow;
    m_pausedStreamingRow = -1;
    m_pausedChatId = 0;
    m_pausedFromLength = false;
    m_pausedFromLoop = false;
    m_pausedPartialContent.clear();

    if (m_settings && m_settings->agentStepLimitEnabled()) {
        const int bonus = extraSteps > 0 ? extraSteps : 15;
        m_currentTurnStepLimit = m_agentStepCount + bonus;
    } else {
        m_currentTurnStepLimit = 0;
    }
    m_lastErrorToolSignature.clear();
    m_consecutiveIdenticalErrors = 0;
    m_lastToolCallSignature.clear();
    m_consecutiveIdenticalCalls = 0;
    m_lastStepContent.clear();
    m_lastStepReasoning.clear();
    m_consecutiveRepetitiveSteps = 0;
    m_lastRepetitionCheckChars = 0;

    if (resumeFromLength && !partialContent.trimmed().isEmpty()) {
        m_activeTurnConversation.append(QJsonObject{
            {QStringLiteral("role"), QStringLiteral("assistant")},
            {QStringLiteral("content"), partialContent}
        });
        m_activeTurnConversation.append(QJsonObject{
            {QStringLiteral("role"), QStringLiteral("user")},
            {QStringLiteral("content"), QStringLiteral("Continue exatamente de onde parou, sem repetir o que já foi escrito.")}
        });
    } else if (resumeFromLoop) {
        m_activeTurnConversation.append(QJsonObject{
            {QStringLiteral("role"), QStringLiteral("user")},
            {QStringLiteral("content"), QStringLiteral("[RETOMADA]: Pare de repetir a mesma resposta ou chamada de ferramenta. Execute diretamente a próxima ação concreta (ex.: editar arquivo) ou apresente sua conclusão final objetiva.")}
        });
    }

    m_agentPaused = false;
    m_agentPauseCanContinue = false;
    m_agentPauseReason.clear();

    m_stopRequested.store(false, std::memory_order_release);
    if (m_activeSegments.isEmpty()) {
        hydrateActiveSegmentsFromJson(m_messageModel->recordAt(m_streamingRow).segmentsJson);
    }
    m_openReasoningSegmentIdx = -1;
    m_openTextSegmentIdx = -1;
    m_needContentStepBreak = true;
    m_needReasoningStepBreak = true;
    setTurnPhase(TurnPhase::Streaming);
    m_streamedTurnChars = 0;
    m_turnBaseTokens = m_usedContextTokens;
    m_messageModel->setStreamingState(m_streamingRow, true, QStringLiteral("streaming"));
    m_checkpointDirty = true;
    checkpointStreamingMessage();

    m_streamFlushTimer.start();
    m_dbCheckpointTimer.start();

    emit agentPauseChanged();
    sendAgentFollowUp();
}

void AppController::dismissAgentPause()
{
    clearAgentPauseState();
}

void AppController::reloadAll()
{
    m_projects.clear();
    const auto projList = m_db->listProjects();
    for (const auto& p : projList) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), static_cast<qint64>(p.id));
        map.insert(QStringLiteral("name"), p.name);
        map.insert(QStringLiteral("description"), p.description);
        map.insert(QStringLiteral("workingDir"), p.workingDir);
        map.insert(QStringLiteral("rulesFile"), p.rulesFile);
        map.insert(QStringLiteral("instructions"), p.instructions);
        map.insert(QStringLiteral("contextFiles"), QJsonDocument::fromJson(p.contextFilesJson.toUtf8()).array().toVariantList());
        map.insert(QStringLiteral("defaultExecutionMode"), p.defaultExecutionMode);
        map.insert(QStringLiteral("memoryMode"), memoryModeToString(p.memoryMode));
        map.insert(QStringLiteral("permissionMode"), permissionModeToString(p.permissionMode));
        map.insert(QStringLiteral("chatCount"), m_db->listChats(p.id, false).size());
        m_projects.append(map);
    }
    emit projectsChanged();

    loadChatsForContext();

    if (m_currentChatId == 0) {
        if (!m_standaloneChats.isEmpty()) {
            selectChat(m_standaloneChats.first().toMap().value(QStringLiteral("id")).toLongLong());
        } else {
            newChat(0);
        }
    }
}

void AppController::loadChatsForContext()
{
    m_standaloneChats.clear();
    for (const auto& c : m_db->listChats(std::nullopt, true)) {
        m_standaloneChats.append(QVariantMap{
            {QStringLiteral("id"), static_cast<qint64>(c.id)},
            {QStringLiteral("projectId"), qint64(0)},
            {QStringLiteral("title"), c.title},
            {QStringLiteral("pinned"), c.pinned},
            {QStringLiteral("titleManual"), c.titleManual},
            {QStringLiteral("titleGenerated"), c.titleGenerated},
            {QStringLiteral("updatedAt"), c.updatedAt}
        });
    }

    m_projectChats.clear();
    if (m_currentProjectId.has_value()) {
        for (const auto& c : m_db->listChats(m_currentProjectId, false)) {
            m_projectChats.append(QVariantMap{
                {QStringLiteral("id"), static_cast<qint64>(c.id)},
                {QStringLiteral("projectId"), static_cast<qint64>(c.projectId.value_or(0))},
                {QStringLiteral("title"), c.title},
                {QStringLiteral("pinned"), c.pinned},
                {QStringLiteral("titleManual"), c.titleManual},
                {QStringLiteral("titleGenerated"), c.titleGenerated},
                {QStringLiteral("updatedAt"), c.updatedAt}
            });
        }
    }
    emit chatsChanged();
}

void AppController::selectProject(qint64 projectId)
{
    if (projectId <= 0) {
        m_currentProjectId.reset();
        m_currentProjectName.clear();
        loadChatsForContext();
        emit currentContextChanged();
        if (!m_standaloneChats.isEmpty()) {
            selectChat(m_standaloneChats.first().toMap().value(QStringLiteral("id")).toLongLong());
        } else {
            newChat(0);
        }
        return;
    }

    const auto projOpt = m_db->getProject(projectId);
    if (!projOpt.has_value()) return;
    m_currentProjectId = projOpt->id;
    m_currentProjectName = projOpt->name;
    loadChatsForContext();
    emit currentContextChanged();

    if (!m_projectChats.isEmpty()) {
        selectChat(m_projectChats.first().toMap().value(QStringLiteral("id")).toLongLong());
    } else {
        newChat(projOpt->id);
    }
}

void AppController::selectChat(qint64 chatId)
{
    if (m_speech) QMetaObject::invokeMethod(m_speech, "stop");
    if (m_isGenerating || m_isCompacting) stopGeneration();
    clearAgentPauseState();
    const auto chatOpt = m_db->getChat(chatId);
    if (!chatOpt.has_value()) return;

    m_currentChatId = chatOpt->id;
    m_currentChatTitle = chatOpt->title;
    m_currentEffort = m_activeLlmEngine.isEmpty()
        ? chatOpt->reasoningEffort
        : normalizeEffortForEngine(chatOpt->reasoningEffort, m_activeLlmEngine);
    m_currentWebSearch = chatOpt->webSearchEnabled;
    if (!chatOpt->executionMode.isEmpty()) {
        m_currentExecutionMode = chatOpt->executionMode;
    } else {
        m_currentExecutionMode = chatOpt->agentModeEnabled ? QStringLiteral("agent") : QStringLiteral("chat");
    }
    m_currentAgentMode = (m_currentExecutionMode == QStringLiteral("agent") || m_currentExecutionMode == QStringLiteral("plan"));
    m_currentArtifactsOverride = chatOpt->artifactsEnabledOverride;
    m_currentMdSummaryOverride = chatOpt->mdSummaryEnabledOverride;
    m_currentArtifactsEnabled = (m_currentArtifactsOverride >= 0)
        ? (m_currentArtifactsOverride != 0)
        : m_settings->artifactsEnabled();
    m_currentMarkdownSummaryEnabled = (m_currentMdSummaryOverride >= 0)
        ? (m_currentMdSummaryOverride != 0)
        : m_settings->defaultMarkdownSummary();
    m_currentContextLimit = chatOpt->contextLimit;

    // Restore persisted token usage & compaction state for this chat
    m_lastPromptTokens = chatOpt->lastPromptTokens;
    m_lastCompletionTokens = chatOpt->lastCompletionTokens;
    m_serverBaseContextTokens = chatOpt->contextTokensUsed;
    m_compactedBeforeMessageId = chatOpt->compactedBeforeMessageId;
    m_compactionSummary = chatOpt->compactionSummary;
    m_compactionCount = chatOpt->compactionCount;
    ++m_compactionGeneration;
    m_pendingContinuation.clear();
    m_isCompacting = false;
    m_compactionStatusText.clear();
    setTurnPhase(TurnPhase::Idle);
    m_unmeasuredDeltaTokens = 0;
    m_midTurnCompactedSinceLastStep = false;
    m_hardCapPayloadTokens = 0;
    m_pendingAttachmentTokens = 0;
    m_streamedTurnChars = 0;
    m_activeTurnConversation = QJsonArray();

    QString projWorkingDir;
    if (chatOpt->projectId.has_value()) {
        const auto pOpt = m_db->getProject(*chatOpt->projectId);
        m_currentProjectId = chatOpt->projectId;
        m_currentProjectName = pOpt ? pOpt->name : QString();
        projWorkingDir = pOpt ? pOpt->workingDir : QString();
        m_currentMemoryMode = !chatOpt->memoryModeOverride.isEmpty()
            ? chatOpt->memoryModeOverride
            : (pOpt ? memoryModeToString(pOpt->memoryMode) : QStringLiteral("project_only"));
    } else {
        m_currentProjectId.reset();
        m_currentProjectName.clear();
        m_currentMemoryMode = !chatOpt->memoryModeOverride.isEmpty()
            ? chatOpt->memoryModeOverride
            : QStringLiteral("global_only");
    }

    m_currentWorkingDir = projWorkingDir;
    if (m_artifacts) m_artifacts->setActiveChat(m_currentChatId, m_currentProjectId, projWorkingDir);
    if (m_activity) m_activity->setActiveChat(m_currentChatId, projWorkingDir);

    loadChatsForContext();
    loadMessagesForCurrentChat();
    emit currentContextChanged();
    emit chatSettingsChanged();
    emit compactionStateChanged();
    emit queuedMessagesChanged();
}

void AppController::newChat(qint64 projectId)
{
    if (m_speech) QMetaObject::invokeMethod(m_speech, "stop");
    if (m_isGenerating || m_isCompacting) stopGeneration();
    clearAgentPauseState();

    ChatRecord c;
    QString projExecMode;
    if (projectId > 0) {
        c.projectId = projectId;
        const auto pOpt = m_db->getProject(projectId);
        c.title = pOpt ? QStringLiteral("Chat em %1").arg(pOpt->name) : QStringLiteral("Novo Chat");
        if (pOpt && !pOpt->defaultExecutionMode.isEmpty()) {
            projExecMode = pOpt->defaultExecutionMode;
        }
    } else {
        c.title = QStringLiteral("Novo Chat");
    }
    c.reasoningEffort = m_activeLlmEngine.isEmpty()
        ? m_settings->defaultEffort()
        : normalizeEffortForEngine(m_settings->defaultEffort(), m_activeLlmEngine);
    c.webSearchEnabled = m_settings->defaultWebSearch();
    c.executionMode = projExecMode.isEmpty() ? m_settings->defaultExecutionMode() : projExecMode;
    c.agentModeEnabled = (c.executionMode == QStringLiteral("agent") || c.executionMode == QStringLiteral("plan"));
    c.contextLimit = m_settings->defaultContextLimit();
    c.lastPromptTokens = 0;
    c.lastCompletionTokens = 0;
    c.contextTokensUsed = 0;
    const int64_t newId = m_db->createChat(c);
    if (newId > 0) {
        loadChatsForContext();
        selectChat(newId);
    }
}

void AppController::deleteChat(qint64 chatId)
{
    if (chatId <= 0) return;
    const bool deletingCurrent = (chatId == m_currentChatId);
    if (deletingCurrent) {
        if (m_isGenerating || m_isCompacting) stopGeneration();
        clearAgentPauseState();
    }
    m_db->deleteChat(chatId);
    const bool removedQueue = (m_queuedByChat.remove(chatId) > 0);
    loadChatsForContext();
    if (deletingCurrent) {
        if (removedQueue) emit queuedMessagesChanged();
        m_currentChatId = 0;
        const auto& list = m_currentProjectId.has_value() ? m_projectChats : m_standaloneChats;
        if (!list.isEmpty()) {
            selectChat(list.first().toMap().value(QStringLiteral("id")).toLongLong());
        } else {
            newChat(m_currentProjectId.value_or(0));
        }
    }
}

void AppController::renameChat(qint64 chatId, const QString& title)
{
    const auto chatOpt = m_db->getChat(chatId);
    if (!chatOpt.has_value()) return;
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) return;
    m_db->updateChatTitle(chatId, trimmed, /*titleManual=*/true, chatOpt->titleGenerated);
    if (chatId == m_currentChatId) {
        m_currentChatTitle = trimmed;
        emit currentContextChanged();
    }
    loadChatsForContext();
}

void AppController::toggleChatPin(qint64 chatId)
{
    const auto chatOpt = m_db->getChat(chatId);
    if (!chatOpt.has_value()) return;
    ChatRecord updated = *chatOpt;
    updated.pinned = !updated.pinned;
    m_db->updateChat(updated);
    loadChatsForContext();
}

void AppController::setStatusNotice(const QString& text, int autoClearMs)
{
    if (m_statusNotice == text) {
        if (!text.isEmpty() && autoClearMs > 0) m_statusNoticeTimer.start(autoClearMs);
        return;
    }
    m_statusNotice = text;
    emit statusNoticeChanged();
    if (!text.isEmpty() && autoClearMs > 0) {
        m_statusNoticeTimer.start(autoClearMs);
    } else {
        m_statusNoticeTimer.stop();
    }
}

void AppController::clearStatusNotice()
{
    m_statusNoticeTimer.stop();
    if (m_statusNotice.isEmpty()) return;
    m_statusNotice.clear();
    emit statusNoticeChanged();
}

void AppController::setTitleGenerationTimeoutMs(int ms)
{
    if (m_titleGenerator) {
        m_titleGenerator->setDefaultTimeoutMs(ms);
    }
}

bool AppController::moveChatToProject(const QString& chatId, const QString& targetProjectId)
{
    bool chatOk = false;
    const int64_t cid = chatId.trimmed().toLongLong(&chatOk);
    if (!chatOk || cid <= 0) {
        return false;
    }

    const QString targetTrim = targetProjectId.trimmed();
    std::optional<int64_t> targetOpt;
    if (!targetTrim.isEmpty() && targetTrim != QStringLiteral("0")) {
        bool projOk = false;
        const int64_t pid = targetTrim.toLongLong(&projOk);
        if (!projOk || pid < 0) {
            return false;
        }
        if (pid > 0) targetOpt = pid;
    }

    const auto chatOpt = m_db->getChat(cid);
    if (!chatOpt.has_value()) {
        return false;
    }

    std::optional<ProjectRecord> destProj;
    if (targetOpt.has_value()) {
        destProj = m_db->getProject(*targetOpt);
        if (!destProj.has_value()) {
            return false;
        }
    }

    // Safe no-op when chat is already at destination
    if (chatOpt->projectId == targetOpt) {
        return true;
    }

    if (!m_db->moveChatToProject(cid, targetOpt)) {
        m_lastError = m_db->lastError().isEmpty()
            ? QStringLiteral("Falha ao mover chat para o projeto.")
            : m_db->lastError();
        emit errorChanged();
        return false;
    }

    const QString destLabel = destProj.has_value()
        ? destProj->name
        : QStringLiteral("Chats Avulsos");

    // Synchronize active chat & sidebar context immediately when moving the open chat
    if (cid == m_currentChatId) {
        if (destProj.has_value()) {
            m_currentProjectId = destProj->id;
            m_currentProjectName = destProj->name;
            m_currentWorkingDir = destProj->workingDir;
            m_currentMemoryMode = !chatOpt->memoryModeOverride.isEmpty()
                ? chatOpt->memoryModeOverride
                : memoryModeToString(destProj->memoryMode);
        } else {
            m_currentProjectId.reset();
            m_currentProjectName.clear();
            m_currentWorkingDir.clear();
            m_currentMemoryMode = !chatOpt->memoryModeOverride.isEmpty()
                ? chatOpt->memoryModeOverride
                : QStringLiteral("global_only");
        }

        if (m_artifacts) {
            m_artifacts->setActiveChat(m_currentChatId, m_currentProjectId, m_currentWorkingDir);
        }
        if (m_activity) {
            m_activity->setActiveChat(m_currentChatId, m_currentWorkingDir);
        }

        reloadAll();
        recomputeContextEstimate(false);
        emit currentContextChanged();
        emit chatSettingsChanged();
    } else {
        reloadAll();
    }

    setStatusNotice(destProj.has_value()
        ? QStringLiteral("Chat movido para %1").arg(destProj->name)
        : QStringLiteral("Chat movido para Chats Avulsos"));
    emit chatMoved(cid, targetOpt.value_or(0), destLabel);
    return true;
}

void AppController::applyAutoChatTitle(int64_t chatId, const QString& title, bool markGenerated)
{
    const auto chatOpt = m_db->getChat(chatId);
    if (!chatOpt.has_value() || chatOpt->titleManual) return;
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) return;
    m_db->updateChatTitle(chatId, trimmed, /*titleManual=*/false, markGenerated || chatOpt->titleGenerated);
    if (chatId == m_currentChatId) {
        m_currentChatTitle = trimmed;
        emit currentContextChanged();
    }
    loadChatsForContext();
}

void AppController::maybeScheduleAutoTitleAfterFirstTurn(int64_t chatId, const QString& assistantText)
{
    if (!m_titleGenerator || chatId <= 0) return;
    if (m_autoTitleAttemptedChats.contains(chatId)) return;

    const auto chatOpt = m_db->getChat(chatId);
    if (!chatOpt.has_value() || chatOpt->titleManual || chatOpt->titleGenerated) return;

    const auto msgs = m_db->listMessages(chatId);
    int userCount = 0;
    int assistantCount = 0;
    QString firstUserText;
    for (const auto& m : msgs) {
        if (m.role == QStringLiteral("user")) {
            ++userCount;
            if (firstUserText.isEmpty()) firstUserText = m.content;
        } else if (m.role == QStringLiteral("assistant") && m.status == QStringLiteral("done")) {
            ++assistantCount;
        }
    }
    if (userCount != 1 || assistantCount != 1) return;
    if (firstUserText.trimmed().isEmpty() && assistantText.trimmed().isEmpty()) return;

    m_autoTitleAttemptedChats.insert(chatId);
    requestAiTitleForChat(chatId, firstUserText, assistantText, /*userRequested=*/false);
}

void AppController::regenerateChatTitleWithAi(qint64 chatId)
{
    if (!m_titleGenerator || chatId <= 0) return;
    const auto chatOpt = m_db->getChat(chatId);
    if (!chatOpt.has_value()) return;

    const auto msgs = m_db->listMessages(chatId);
    QString firstUser;
    QString firstAssistant;
    for (const auto& m : msgs) {
        if (m.role == QStringLiteral("user") && firstUser.isEmpty() && !m.content.trimmed().isEmpty()) {
            firstUser = m.content;
        } else if (m.role == QStringLiteral("assistant") && firstAssistant.isEmpty() && !m.content.trimmed().isEmpty()) {
            firstAssistant = m.content;
        }
        if (!firstUser.isEmpty() && !firstAssistant.isEmpty()) break;
    }

    if (firstUser.isEmpty() && firstAssistant.isEmpty()) {
        setStatusNotice(QStringLiteral("Este chat ainda não tem mensagens para gerar título."));
        return;
    }

    requestAiTitleForChat(chatId, firstUser, firstAssistant, /*userRequested=*/true);
}

void AppController::requestAiTitleForChat(int64_t chatId,
                                          const QString& userSnippet,
                                          const QString& assistantSnippet,
                                          bool userRequested)
{
    if (!m_titleGenerator || chatId <= 0) return;
    if (m_titleGenerator->isInFlight(chatId)) return;

    m_titleGeneratingChatId = chatId;
    emit titleGeneratingChanged();

    QPointer<AppController> guard(this);
    m_titleGenerator->generateTitle(
        chatId,
        userSnippet,
        assistantSnippet,
        [guard, userRequested](int64_t targetChatId, bool ok, const QString& cleanTitle, const QString& error) {
            if (!guard) return;
            if (guard->m_titleGeneratingChatId == targetChatId) {
                guard->m_titleGeneratingChatId = 0;
                emit guard->titleGeneratingChanged();
            }

            const auto chatOpt = guard->m_db->getChat(targetChatId);
            if (!chatOpt.has_value()) return;

            if (!ok || cleanTitle.size() < 3) {
                if (userRequested) {
                    const QString reason = error.isEmpty() ? QStringLiteral("Motor LLM offline ou indisponível") : error;
                    guard->setStatusNotice(QStringLiteral("Não foi possível gerar título com IA (%1)").arg(reason));
                }
                return;
            }

            // Never overwrite a manually renamed title on automatic generation
            if (!userRequested && chatOpt->titleManual) {
                return;
            }

            guard->m_db->updateChatTitle(targetChatId, cleanTitle, /*titleManual=*/false, /*titleGenerated=*/true);
            if (targetChatId == guard->m_currentChatId) {
                guard->m_currentChatTitle = cleanTitle;
                emit guard->currentContextChanged();
            }
            guard->loadChatsForContext();

            if (userRequested) {
                guard->setStatusNotice(QStringLiteral("Título atualizado: %1").arg(cleanTitle));
            }
        },
        0,
        m_activeLlmEngine);
}

qint64 AppController::createProject(const QString& name,
                                    const QString& description,
                                    const QString& workingDir,
                                    const QString& rulesFile,
                                    const QString& memoryMode,
                                    const QString& permissionMode,
                                    const QString& instructions,
                                    const QString& defaultExecutionMode)
{
    ProjectRecord p;
    p.name = name.trimmed().isEmpty() ? QStringLiteral("Projeto") : name.trimmed();
    p.description = description;
    p.workingDir = workingDir.trimmed();
    p.rulesFile = rulesFile.trimmed();
    p.instructions = instructions;
    p.contextFilesJson = QStringLiteral("[]");
    const QString normExec = defaultExecutionMode.trimmed().toLower();
    if (normExec == QStringLiteral("chat") || normExec == QStringLiteral("plan") || normExec == QStringLiteral("agent")) {
        p.defaultExecutionMode = normExec;
    }
    p.memoryMode = memoryModeFromString(memoryMode, MemoryMode::ProjectOnly);
    p.permissionMode = permissionModeFromString(permissionMode);
    const int64_t id = m_db->createProject(p);
    reloadAll();
    if (id > 0) selectProject(id);
    return id;
}

void AppController::updateProject(qint64 id,
                                  const QString& name,
                                  const QString& description,
                                  const QString& workingDir,
                                  const QString& rulesFile,
                                  const QString& memoryMode,
                                  const QString& permissionMode,
                                  const QString& instructions,
                                  const QString& defaultExecutionMode)
{
    const auto existingOpt = m_db->getProject(id);
    ProjectRecord p = existingOpt.value_or(ProjectRecord{});
    p.id = id;
    p.name = name.trimmed().isEmpty() ? p.name : name.trimmed();
    p.description = description;
    p.workingDir = workingDir.trimmed();
    p.rulesFile = rulesFile.trimmed();
    if (instructions != QStringLiteral("__KEEP__")) {
        p.instructions = instructions;
    }
    if (defaultExecutionMode != QStringLiteral("__KEEP__")) {
        const QString normExec = defaultExecutionMode.trimmed().toLower();
        if (normExec == QStringLiteral("chat") || normExec == QStringLiteral("plan") || normExec == QStringLiteral("agent")) {
            p.defaultExecutionMode = normExec;
        } else {
            p.defaultExecutionMode.clear();
        }
    }
    p.memoryMode = memoryModeFromString(memoryMode, MemoryMode::ProjectOnly);
    p.permissionMode = permissionModeFromString(permissionMode);
    m_db->updateProject(p);
    reloadAll();
    if (m_currentProjectId == id) {
        m_currentProjectName = p.name;
        emit currentContextChanged();
        recomputeContextEstimate(false);
    }
}

void AppController::updateProjectInstructions(qint64 id, const QString& instructions)
{
    auto pOpt = m_db->getProject(id);
    if (!pOpt.has_value()) return;
    pOpt->instructions = instructions;
    m_db->updateProject(*pOpt);
    reloadAll();
    if (m_currentProjectId == id) recomputeContextEstimate(false);
}

bool AppController::addProjectContextFile(qint64 id, const QString& filePathOrUrl)
{
    auto pOpt = m_db->getProject(id);
    if (!pOpt.has_value()) return false;

    QString path = filePathOrUrl.trimmed();
    const QUrl url(path);
    if (url.isLocalFile()) {
        path = url.toLocalFile();
    }
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) return false;

    QJsonArray arr = QJsonDocument::fromJson(pOpt->contextFilesJson.toUtf8()).array();
    const QString absPath = fi.absoluteFilePath();
    for (const auto& item : arr) {
        if (item.toObject().value(QStringLiteral("path")).toString() == absPath) {
            return true; // already attached
        }
    }
    arr.append(QJsonObject{
        {QStringLiteral("path"), absPath},
        {QStringLiteral("name"), fi.fileName()},
        {QStringLiteral("sizeBytes"), fi.size()},
        {QStringLiteral("sizeText"), humanSizeStr(fi.size())}
    });
    pOpt->contextFilesJson = QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    if (!m_db->updateProject(*pOpt)) return false;
    reloadAll();
    if (m_currentProjectId == id) recomputeContextEstimate(false);
    return true;
}

bool AppController::removeProjectContextFile(qint64 id, const QString& filePath)
{
    auto pOpt = m_db->getProject(id);
    if (!pOpt.has_value()) return false;

    const QJsonArray arr = QJsonDocument::fromJson(pOpt->contextFilesJson.toUtf8()).array();
    QJsonArray next;
    bool removed = false;
    for (const auto& item : arr) {
        if (item.toObject().value(QStringLiteral("path")).toString() == filePath) {
            removed = true;
            continue;
        }
        next.append(item);
    }
    if (!removed) return false;
    pOpt->contextFilesJson = QString::fromUtf8(QJsonDocument(next).toJson(QJsonDocument::Compact));
    if (!m_db->updateProject(*pOpt)) return false;
    reloadAll();
    if (m_currentProjectId == id) recomputeContextEstimate(false);
    return true;
}

void AppController::deleteProject(qint64 projectId)
{
    if (projectId <= 0) return;
    const bool wasCurrent = (m_currentProjectId == projectId);
    m_db->deleteProject(projectId);
    if (wasCurrent) {
        m_currentProjectId.reset();
        m_currentProjectName.clear();
        m_currentChatId = 0;
    }
    reloadAll();
}

QVariantMap AppController::prepareAttachmentFromPath(const QString& filePathOrUrl)
{
    const int maxKb = m_settings ? m_settings->inlineFileMaxKb() : 64;
    return classifyAttachmentFromPath(filePathOrUrl, maxKb);
}

void AppController::prepareAttachmentsAsync(const QStringList& pathsOrUrls)
{
    if (pathsOrUrls.isEmpty()) return;
    const int maxKb = m_settings ? m_settings->inlineFileMaxKb() : 64;
    QPointer<AppController> guard(this);
    QThreadPool::globalInstance()->start([guard, pathsOrUrls, maxKb]() {
        QVariantList results;
        results.reserve(pathsOrUrls.size());
        for (const QString& item : pathsOrUrls) {
            const QVariantMap meta = classifyAttachmentFromPath(item, maxKb);
            if (!meta.isEmpty() && !meta.value(QStringLiteral("path")).toString().isEmpty()) {
                results.append(meta);
            }
        }
        if (!guard || results.isEmpty()) return;
        QMetaObject::invokeMethod(guard.data(), [guard, results]() {
            if (!guard) return;
            emit guard->attachmentsPrepared(results);
        }, Qt::QueuedConnection);
    });
}

QVariantMap AppController::toggleAttachmentMode(const QVariantMap& attachment)
{
    QVariantMap next = attachment;
    const QString kind = next.value(QStringLiteral("kind")).toString();
    const bool isTextFile = next.value(QStringLiteral("isTextFile")).toBool();
    if (kind != QStringLiteral("file") || !isTextFile) {
        return next;
    }

    const QString absPath = next.value(QStringLiteral("path")).toString();
    const QString currentMode = next.value(QStringLiteral("attachMode")).toString();
    if (currentMode == QStringLiteral("content")) {
        next.insert(QStringLiteral("attachMode"), QStringLiteral("path"));
        next.insert(QStringLiteral("content"), QString());
        next.insert(QStringLiteral("estimatedTokens"), approxTokensForChars(absPath.size() + 120));
        return next;
    }

    // Switch path -> content (safety cap 2 MiB to protect RAM budget even if user forces a huge log)
    constexpr qint64 ManualInlineCap = 2 * 1024 * 1024;
    QFile f(absPath);
    if (!f.open(QIODevice::ReadOnly)) {
        return next;
    }
    const QByteArray raw = f.read(ManualInlineCap);
    const bool truncated = !f.atEnd();
    QString content = QString::fromUtf8(raw);
    if (truncated) {
        content += QStringLiteral("\n\n[... conteúdo truncado em 2 MiB por segurança de memória; use read_file para o restante ...]");
    }
    next.insert(QStringLiteral("attachMode"), QStringLiteral("content"));
    next.insert(QStringLiteral("content"), content);
    next.insert(QStringLiteral("estimatedTokens"), approxTokensForChars(content.size() + absPath.size() + 80));
    return next;
}

QVariantMap AppController::captureClipboardImage()
{
    const auto* cb = QGuiApplication::clipboard();
    if (!cb) return {};
    const QImage img = cb->image();
    if (img.isNull()) return {};

    QDir().mkpath(m_settings->attachmentsCacheDir());
    const QString outPath = m_settings->attachmentsCacheDir()
                            + QStringLiteral("/clip_%1.png").arg(QDateTime::currentMSecsSinceEpoch());
    if (!img.save(outPath, "PNG")) return {};

    const QFileInfo fi(outPath);
    return QVariantMap{
        {QStringLiteral("kind"), QStringLiteral("image")},
        {QStringLiteral("attachMode"), QStringLiteral("multimodal")},
        {QStringLiteral("path"), fi.absoluteFilePath()},
        {QStringLiteral("name"), fi.fileName()},
        {QStringLiteral("sizeBytes"), fi.size()},
        {QStringLiteral("sizeText"), humanSizeStr(fi.size())},
        {QStringLiteral("isTextFile"), false},
        {QStringLiteral("canToggleMode"), false},
        {QStringLiteral("autoPathHint"), QString()},
        {QStringLiteral("content"), QString()},
        {QStringLiteral("estimatedTokens"), 512}
    };
}

void AppController::setPendingAttachmentsCount(int imageCount, int videoCount)
{
    const int est = qMax(0, imageCount) * 512 + qMax(0, videoCount) * 1536;
    if (m_pendingAttachmentTokens == est) return;
    m_pendingAttachmentTokens = est;
    recomputeContextEstimate(false);
}

void AppController::setPendingAttachments(const QVariantList& attachments)
{
    QJsonArray arr;
    for (const auto& item : attachments) {
        arr.append(QJsonObject::fromVariantMap(item.toMap()));
    }
    const int est = estimateAttachmentListTokens(arr);
    if (m_pendingAttachmentTokens == est) return;
    m_pendingAttachmentTokens = est;
    recomputeContextEstimate(false);
}

void AppController::loadMessagesForCurrentChat()
{
    if (m_currentChatId <= 0) {
        m_messageModel->clear();
        m_usedContextTokens = 0;
        m_lastPromptTokens = 0;
        m_lastCompletionTokens = 0;
        m_serverBaseContextTokens = 0;
        m_contextUsageIsExact = false;
        emit contextUsageChanged();
        return;
    }
    m_messageModel->setMessages(m_db->listMessages(m_currentChatId));
    recomputeContextEstimate(false);
    emit scrollToBottomRequested();
}

void AppController::persistActiveChatSettings()
{
    if (m_currentChatId <= 0) return;
    auto chatOpt = m_db->getChat(m_currentChatId);
    if (!chatOpt.has_value()) return;
    ChatRecord c = *chatOpt;
    c.reasoningEffort = m_currentEffort;
    c.webSearchEnabled = m_currentWebSearch;
    c.agentModeEnabled = m_currentAgentMode;
    c.executionMode = m_currentExecutionMode;
    c.artifactsEnabledOverride = m_currentArtifactsOverride;
    c.mdSummaryEnabledOverride = m_currentMdSummaryOverride;
    c.contextLimit = m_currentContextLimit;
    c.memoryModeOverride = m_currentMemoryMode;
    c.lastPromptTokens = m_lastPromptTokens;
    c.lastCompletionTokens = m_lastCompletionTokens;
    c.contextTokensUsed = m_usedContextTokens;
    m_db->updateChat(c);
}

void AppController::setCurrentEffort(const QString& effort)
{
    const QString norm = m_activeLlmEngine.isEmpty()
        ? effort.trimmed().toLower()
        : normalizeEffortForEngine(effort, m_activeLlmEngine);
    if (norm.isEmpty() || m_currentEffort == norm) return;
    m_currentEffort = norm;
    persistActiveChatSettings();
    emit chatSettingsChanged();
}

void AppController::setCurrentWebSearch(bool enabled)
{
    if (m_currentWebSearch == enabled) return;
    m_currentWebSearch = enabled;
    m_settings->setDefaultWebSearch(enabled);
    persistActiveChatSettings();
    emit chatSettingsChanged();
}

void AppController::setCurrentAgentMode(bool enabled)
{
    setCurrentExecutionMode(enabled ? QStringLiteral("agent") : QStringLiteral("chat"));
}

void AppController::setCurrentExecutionMode(const QString& mode)
{
    QString norm = mode.trimmed().toLower();
    if (norm != QStringLiteral("plan") && norm != QStringLiteral("agent")) {
        norm = QStringLiteral("chat");
    }
    const bool agentOn = (norm == QStringLiteral("agent") || norm == QStringLiteral("plan"));
    if (m_currentExecutionMode == norm && m_currentAgentMode == agentOn) return;
    m_currentExecutionMode = norm;
    m_currentAgentMode = agentOn;
    m_settings->setDefaultExecutionMode(norm);
    persistActiveChatSettings();
    emit chatSettingsChanged();
}

void AppController::setCurrentArtifactsEnabled(bool enabled)
{
    if (m_currentArtifactsEnabled == enabled && m_currentArtifactsOverride == (enabled ? 1 : 0)) return;
    m_currentArtifactsEnabled = enabled;
    m_currentArtifactsOverride = enabled ? 1 : 0;
    persistActiveChatSettings();
    emit chatSettingsChanged();
    emit contextUsageChanged();
}

void AppController::setCurrentMarkdownSummaryEnabled(bool enabled)
{
    if (m_currentMarkdownSummaryEnabled == enabled && m_currentMdSummaryOverride == (enabled ? 1 : 0)) return;
    m_currentMarkdownSummaryEnabled = enabled;
    m_currentMdSummaryOverride = enabled ? 1 : 0;
    if (m_isGenerating || m_isCompacting) {
        m_mdSummaryToggledDuringTurn = true;
    }
    persistActiveChatSettings();
    emit chatSettingsChanged();
    emit contextUsageChanged();
}

void AppController::setCurrentContextLimit(int limit)
{
    const int bounded = qBound(4096, limit, 262144);
    if (m_currentContextLimit == bounded) return;
    m_currentContextLimit = bounded;
    persistActiveChatSettings();
    emit chatSettingsChanged();
    emit contextUsageChanged();
}

void AppController::setCurrentMemoryMode(const QString& mode)
{
    if (m_currentMemoryMode == mode) return;
    m_currentMemoryMode = mode;
    persistActiveChatSettings();
    emit chatSettingsChanged();
}

void AppController::sendUserMessage(const QString& text, const QVariantList& attachments)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() && attachments.isEmpty()) return;
    if (m_isGenerating || m_isCompacting) return;

    if (needsChatEngineStart()) {
        const QString resolved = resolveConfiguredChatEngine();
        if (resolved == QStringLiteral("ask")) {
            m_pendingChoiceText = trimmed;
            m_pendingChoiceAttachments = attachments;
            m_engineChoicePending = true;
            emit engineChoiceChanged();
            return;
        }
        commitAndDispatchUserMessage(trimmed, attachments, resolved);
        return;
    }

    commitAndDispatchUserMessage(trimmed, attachments, QString());
}

void AppController::confirmChatEngineChoice(const QString& engine, bool rememberAsDefault)
{
    const QString normEng = (engine.trimmed().toLower() == QStringLiteral("glimmer"))
        ? QStringLiteral("glimmer")
        : QStringLiteral("qwen4");
    if (rememberAsDefault && m_settings) {
        m_settings->setDefaultChatEngine(normEng);
    }

    const QString text = m_pendingChoiceText;
    const QVariantList attachments = m_pendingChoiceAttachments;
    if (m_engineChoicePending || !m_pendingChoiceText.isEmpty() || !m_pendingChoiceAttachments.isEmpty()) {
        m_engineChoicePending = false;
        m_pendingChoiceText.clear();
        m_pendingChoiceAttachments.clear();
        emit engineChoiceChanged();
    }

    if (text.isEmpty() && attachments.isEmpty()) {
        startChatEngine(normEng);
        return;
    }
    commitAndDispatchUserMessage(text, attachments, normEng);
}

void AppController::cancelChatEngineChoice()
{
    if (!m_engineChoicePending) return;
    const QString text = m_pendingChoiceText;
    const QVariantList attachments = m_pendingChoiceAttachments;
    m_engineChoicePending = false;
    m_pendingChoiceText.clear();
    m_pendingChoiceAttachments.clear();
    emit engineChoiceChanged();
    emit restoreComposerDraftRequested(text, attachments);
}

void AppController::commitAndDispatchUserMessage(const QString& trimmed,
                                                 const QVariantList& attachments,
                                                 const QString& explicitSwitchEngine)
{
    clearAgentPauseState();
    if (m_currentChatId <= 0) newChat(m_currentProjectId.value_or(0));

    QJsonArray attArr;
    for (const auto& item : attachments) {
        attArr.append(QJsonObject::fromVariantMap(item.toMap()));
    }

    // Persist user message to SQLite WAL immediately BEFORE calling the LLM API
    MessageRecord userMsg;
    userMsg.chatId = m_currentChatId;
    userMsg.role = QStringLiteral("user");
    userMsg.content = trimmed;
    userMsg.attachmentsJson = QString::fromUtf8(QJsonDocument(attArr).toJson(QJsonDocument::Compact));
    userMsg.status = QStringLiteral("done");
    userMsg.id = m_db->insertMessage(userMsg);
    m_messageModel->appendMessage(userMsg, false);

    m_pendingAttachmentTokens = 0;
    m_hardCapPayloadTokens = 0;

    if (m_messageModel->rowCount() == 1 && (m_currentChatTitle == QStringLiteral("Novo Chat") || m_currentChatTitle.startsWith(QStringLiteral("Chat em ")))) {
        const QString firstName = !attArr.isEmpty() ? attArr.first().toObject().value(QStringLiteral("name")).toString() : QString();
        const QString provisionalTitle = ChatTitleGenerator::buildFallbackTitle(trimmed, firstName);
        applyAutoChatTitle(m_currentChatId, provisionalTitle, /*markGenerated=*/false);
    }

    // Immediately advance context usage bar using ONLY the delta of this new user message
    const int newUserTokens = approxTokensForChars(trimmed.size()) + estimateAttachmentListTokens(attArr) + 12;
    m_unmeasuredDeltaTokens += newUserTokens;
    const int fullEst = estimateFullPayloadTokens();
    if (m_serverBaseContextTokens > 0) {
        m_usedContextTokens = qMax(m_serverBaseContextTokens + m_unmeasuredDeltaTokens, fullEst);
    } else {
        m_usedContextTokens = fullEst;
    }
    m_turnBaseTokens = m_usedContextTokens;
    m_streamedTurnChars = 0;
    m_contextUsageIsExact = false;
    if (m_currentChatId > 0) {
        m_db->updateChatContextUsage(m_currentChatId, m_lastPromptTokens, m_lastCompletionTokens, m_usedContextTokens);
    }
    emit contextUsageChanged();

    if (!explicitSwitchEngine.isEmpty() && m_hub && m_hub->reachable()) {
        clearError();
        m_stopRequested.store(false, std::memory_order_release);
        beginLlmEngineSwitch(explicitSwitchEngine, userMsg.id);
        return;
    }

    startLlmTurn(userMsg.id);
}

QVariantList AppController::queuedMessages() const
{
    QVariantList out;
    const auto items = m_queuedByChat.value(m_currentChatId);
    out.reserve(items.size());
    for (const auto& qm : items) {
        QString preview = qm.text.simplified();
        if (preview.isEmpty() && !qm.attachments.isEmpty()) {
            const QString firstName = qm.attachments.first().toMap().value(QStringLiteral("name")).toString();
            preview = firstName.isEmpty()
                ? QStringLiteral("[%1 anexo(s)]").arg(qm.attachments.size())
                : QStringLiteral("[Anexo: %1]").arg(firstName);
        }
        out.append(QVariantMap{
            {QStringLiteral("id"), qm.id},
            {QStringLiteral("text"), qm.text},
            {QStringLiteral("preview"), preview},
            {QStringLiteral("attachmentCount"), qm.attachments.size()},
            {QStringLiteral("attachments"), qm.attachments},
            {QStringLiteral("createdAtMs"), qm.createdAtMs}
        });
    }
    return out;
}

int AppController::queuedMessageCount() const
{
    return m_queuedByChat.value(m_currentChatId).size();
}

qint64 AppController::enqueueMessage(const QString& text, const QVariantList& attachments)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() && attachments.isEmpty()) return 0;
    if (m_currentChatId <= 0) newChat(m_currentProjectId.value_or(0));

    // If idle and nothing ahead in queue, send immediately
    if (!m_isGenerating && !m_isCompacting && m_queuedByChat.value(m_currentChatId).isEmpty()) {
        sendUserMessage(trimmed, attachments);
        return 0;
    }

    QueuedMessage qm;
    qm.id = m_nextQueueId++;
    qm.text = trimmed;
    qm.attachments = attachments;
    qm.createdAtMs = QDateTime::currentMSecsSinceEpoch();
    m_queuedByChat[m_currentChatId].append(qm);
    emit queuedMessagesChanged();
    return qm.id;
}

void AppController::forceSendMessage(const QString& text, const QVariantList& attachments)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() && attachments.isEmpty()) return;
    if (m_currentChatId <= 0) newChat(m_currentProjectId.value_or(0));

    if (m_isGenerating || m_isCompacting) {
        stopGeneration();
    }
    sendUserMessage(trimmed, attachments);
}

void AppController::forceSendQueuedMessage(qint64 queueId)
{
    if (m_currentChatId <= 0 || queueId <= 0) return;
    auto& queue = m_queuedByChat[m_currentChatId];
    int foundIdx = -1;
    for (int i = 0; i < queue.size(); ++i) {
        if (queue.at(i).id == queueId) {
            foundIdx = i;
            break;
        }
    }
    if (foundIdx < 0) return;

    const QueuedMessage item = queue.takeAt(foundIdx);
    if (queue.isEmpty()) {
        m_queuedByChat.remove(m_currentChatId);
    }
    emit queuedMessagesChanged();

    if (m_isGenerating || m_isCompacting) {
        stopGeneration();
    }
    sendUserMessage(item.text, item.attachments);
}

void AppController::removeQueuedMessage(qint64 queueId)
{
    if (m_currentChatId <= 0 || queueId <= 0) return;
    auto it = m_queuedByChat.find(m_currentChatId);
    if (it == m_queuedByChat.end()) return;
    auto& queue = it.value();
    for (int i = 0; i < queue.size(); ++i) {
        if (queue.at(i).id == queueId) {
            queue.removeAt(i);
            if (queue.isEmpty()) {
                m_queuedByChat.erase(it);
            }
            emit queuedMessagesChanged();
            return;
        }
    }
}

void AppController::updateQueuedMessage(qint64 queueId, const QString& newText)
{
    if (m_currentChatId <= 0 || queueId <= 0) return;
    auto it = m_queuedByChat.find(m_currentChatId);
    if (it == m_queuedByChat.end()) return;
    auto& queue = it.value();
    for (int i = 0; i < queue.size(); ++i) {
        if (queue.at(i).id == queueId) {
            const QString trimmed = newText.trimmed();
            if (trimmed.isEmpty() && queue.at(i).attachments.isEmpty()) {
                queue.removeAt(i);
                if (queue.isEmpty()) {
                    m_queuedByChat.erase(it);
                }
            } else {
                queue[i].text = trimmed;
            }
            emit queuedMessagesChanged();
            return;
        }
    }
}

void AppController::clearQueuedMessages()
{
    if (m_currentChatId <= 0) return;
    if (m_queuedByChat.remove(m_currentChatId) > 0) {
        emit queuedMessagesChanged();
    }
}

void AppController::scheduleDrainQueuedMessage()
{
    const int64_t chatId = m_currentChatId;
    if (chatId <= 0 || m_queuedByChat.value(chatId).isEmpty()) return;

    QPointer<AppController> guard(this);
    QMetaObject::invokeMethod(this, [guard, chatId]() {
        if (!guard) return;
        guard->drainNextQueuedMessage(chatId);
    }, Qt::QueuedConnection);
}

void AppController::drainNextQueuedMessage(int64_t expectedChatId)
{
    if (expectedChatId <= 0 || m_currentChatId != expectedChatId) return;
    if (m_isGenerating || m_isCompacting || m_agentPaused || m_stopRequested.load(std::memory_order_acquire)) {
        return;
    }

    auto it = m_queuedByChat.find(expectedChatId);
    if (it == m_queuedByChat.end() || it.value().isEmpty()) return;

    const QueuedMessage next = it.value().takeFirst();
    if (it.value().isEmpty()) {
        m_queuedByChat.erase(it);
    }
    emit queuedMessagesChanged();
    sendUserMessage(next.text, next.attachments);
}

void AppController::compactContextNow()
{
    if (m_isGenerating || m_isCompacting || m_currentChatId <= 0 || m_messageModel->rowCount() == 0) {
        return;
    }
    clearError();
    clearAgentPauseState();
    m_stopRequested.store(false, std::memory_order_release);
    const uint64_t gen = ++m_compactionGeneration;
    m_pendingContinuation.clear();
    setTurnPhase(TurnPhase::Compacting);
    beginCompaction(CompactionOrigin::Manual, true, 0, gen);
}

bool AppController::shouldCompactBeforeSend(int nextPayloadTokens) const
{
    if (nextPayloadTokens <= 0) return false;
    const int hard = hardContextLimit();
    if (nextPayloadTokens >= hard) {
        return true; // Hard ceiling ALWAYS protects even if autoCompactEnabled is false
    }
    if (m_settings && m_settings->autoCompactEnabled()) {
        return nextPayloadTokens >= compactTriggerTokens();
    }
    return false;
}

void AppController::startLlmTurn(int64_t pendingUserMessageId)
{
    clearError();
    clearAgentPauseState();
    m_stopRequested.store(false, std::memory_order_release);
    m_midTurnCompactedSinceLastStep = false;

    // Auto-switch/wait ONLY when actually sending a message in Chat to the Hub-managed port (8080)
    // and neither Qwen4 nor Muse Glimmer 1.5 is currently healthy on port 8080.
    const QString hubEng = (m_hub && m_hub->reachable()) ? m_hub->activeEngine().trimmed().toLower() : QString();
    const bool hubChatEngineActive = (hubEng == QStringLiteral("qwen4") || hubEng == QStringLiteral("glimmer"));
    if (m_hub && m_hub->reachable()
        && m_settings && m_settings->serverPort() == m_hubManagedPort
        && (!hubChatEngineActive || !m_hub->activeHealthy())) {
        if (hubChatEngineActive && m_hub->activeLoading()) {
            // Wait for Qwen4 or Glimmer that is already loading instead of overriding
            m_switchingToQwen = true;
            m_switchingTargetEngine = hubEng;
            m_pendingSwitchUserMsgId = pendingUserMessageId;
            m_qwenSwitchTicks = 0;
            m_switchModelsProbed = false;
            m_switchModelsReady = false;
            m_engineSwitchStatus = (hubEng == QStringLiteral("glimmer"))
                ? QStringLiteral("Aguardando Muse Glimmer 1.5 terminar de carregar...")
                : QStringLiteral("Aguardando Qwen4 terminar de carregar...");
            emit engineSwitchChanged();
            m_qwenSwitchTimer.start();
            return;
        }
        const QString resolved = resolveConfiguredChatEngine();
        const QString target = (resolved == QStringLiteral("glimmer"))
            ? QStringLiteral("glimmer")
            : QStringLiteral("qwen4");
        beginLlmEngineSwitch(target, pendingUserMessageId);
        return;
    }

    // Pre-Flight Context Guard #1: before dispatching any user turn
    const int nextPayloadEst = qMax(m_usedContextTokens, estimateFullPayloadTokens());
    if (shouldCompactBeforeSend(nextPayloadEst)) {
        const uint64_t gen = ++m_compactionGeneration;
        m_pendingContinuation.kind = PendingContinuation::Kind::ResumeUserTurn;
        m_pendingContinuation.chatId = m_currentChatId;
        m_pendingContinuation.userMessageId = pendingUserMessageId;
        m_pendingContinuation.stepIndex = 0;
        m_pendingContinuation.generation = gen;

        setTurnPhase(TurnPhase::Compacting);
        beginCompaction(CompactionOrigin::PreUserSend, false, pendingUserMessageId, gen);
        return;
    }

    dispatchLlmTurnAfterPreflight();
}

void AppController::dispatchLlmTurnAfterPreflight()
{
    if (m_stopRequested.load(std::memory_order_acquire)) {
        m_pendingContinuation.clear();
        setTurnPhase(TurnPhase::Idle);
        return;
    }

    // Insert streaming assistant row in SQLite immediately for crash recovery
    MessageRecord assistantMsg;
    assistantMsg.chatId = m_currentChatId;
    assistantMsg.role = QStringLiteral("assistant");
    assistantMsg.status = QStringLiteral("streaming");
    assistantMsg.id = m_db->insertMessage(assistantMsg);
    m_streamingRow = m_messageModel->appendMessage(assistantMsg, true);

    m_agentStepCount = 0;
    m_currentTurnStepLimit = (m_settings && m_settings->agentStepLimitEnabled())
        ? m_settings->agentMaxSteps()
        : 0;
    m_lastErrorToolSignature.clear();
    m_consecutiveIdenticalErrors = 0;
    m_lastToolCallSignature.clear();
    m_consecutiveIdenticalCalls = 0;
    m_lastStepContent.clear();
    m_lastStepReasoning.clear();
    m_consecutiveRepetitiveSteps = 0;
    m_lastRepetitionCheckChars = 0;
    m_pausedFromLength = false;
    m_pausedFromLoop = false;
    m_pausedPartialContent.clear();
    m_activeTurnConversation = QJsonArray();
    m_turnArtifactNotices = m_artifacts ? m_artifacts->consumeManualEditNotices(m_currentChatId) : QString();
    m_turnMdSummaryUpdated = false;
    m_mdSummaryToggledDuringTurn = false;
    m_turnMdSummaryAtDispatch = false;
    m_accumulatedToolStates.clear();
    m_accumulatedSources.clear();
    m_activeSegments.clear();
    m_openReasoningSegmentIdx = -1;
    m_openTextSegmentIdx = -1;
    m_needContentStepBreak = false;
    m_needReasoningStepBreak = false;

    m_pendingReasoningDelta.clear();
    m_pendingContentDelta.clear();
    m_metricsDirty = false;
    m_checkpointDirty = false;
    m_streamedTurnChars = 0;
    m_lastRepetitionCheckChars = 0;
    m_turnBaseTokens = qMax(m_usedContextTokens, estimateFullPayloadTokens());

    setTurnPhase(TurnPhase::Streaming);
    m_liveTokPerSec = 0.0;
    m_liveElapsedMs = 0;
    m_streamFlushTimer.start();
    m_dbCheckpointTimer.start();

    emit agentPauseChanged();
    emit liveMetricsChanged();
    emit scrollToBottomRequested();

    sendAgentFollowUp();
}

void AppController::sendAgentFollowUp()
{
    if (m_stopRequested.load(std::memory_order_acquire)) return;

    // Pre-Flight Context Guard #2: before EVERY step inside the AgentRunner loop
    if (!m_midTurnCompactedSinceLastStep && !m_activeTurnConversation.isEmpty()) {
        const int nextPayloadEst = qMax(m_usedContextTokens, estimateFullPayloadTokens());
        if (shouldCompactBeforeSend(nextPayloadEst)) {
            const uint64_t gen = ++m_compactionGeneration;
            m_pendingContinuation.kind = PendingContinuation::Kind::ResumeAgentStep;
            m_pendingContinuation.chatId = m_currentChatId;
            m_pendingContinuation.userMessageId = 0;
            m_pendingContinuation.stepIndex = m_agentStepCount;
            m_pendingContinuation.generation = gen;

            setTurnPhase(TurnPhase::Compacting);
            beginCompaction(CompactionOrigin::MidAgentStep, false, 0, gen);
            return;
        }
    }
    m_midTurnCompactedSinceLastStep = false;

    m_activeTurnConversation = sanitizeToolSequence(m_activeTurnConversation);

    QJsonArray messages = buildApiMessages(false, 0);
    for (const auto& extra : m_activeTurnConversation) {
        messages.append(extra);
    }

    const MemoryMode memMode = memoryModeFromString(m_currentMemoryMode);
    ChatRequestOptions opts;
    opts.activeEngine = m_activeLlmEngine;
    opts.reasoningEffort = m_activeLlmEngine.isEmpty()
        ? m_currentEffort
        : normalizeEffortForEngine(m_currentEffort, m_activeLlmEngine);
    opts.temperature = m_settings->temperature();
    opts.topP = m_settings->topP();
    opts.topK = m_settings->topK();
    opts.maxTokens = m_settings->maxTokens();
    opts.contextLimit = m_currentContextLimit;
    opts.tools = ToolRegistry::schemasFor(m_currentAgentMode,
                                          m_currentWebSearch,
                                          memMode != MemoryMode::Off,
                                          m_currentArtifactsEnabled || m_currentMarkdownSummaryEnabled);

    m_turnMdSummaryAtDispatch = m_currentMarkdownSummaryEnabled;
    setTurnPhase(TurnPhase::Streaming);
    m_lastRepetitionCheckChars = static_cast<int>(m_streamedTurnChars);
    m_llm->sendChatCompletion(messages, opts);
}

QJsonArray AppController::buildCompactionSummaryPrompt(CompactionOrigin origin,
                                                       int64_t excludeFromMessageId) const
{
    // Preserve 100% of Basalt-Ada's cached KV prefix:
    // reuse the exact same system prompt + active history up to before the pending user message,
    // and only append a short continuity summary request at the end!
    QJsonArray msgs = buildApiMessages(/*forTokenEstimation=*/false, excludeFromMessageId);

    if (origin == CompactionOrigin::MidAgentStep && !m_activeTurnConversation.isEmpty()) {
        const QJsonArray cleanTurn = sanitizeToolSequence(m_activeTurnConversation);
        for (const auto& item : cleanTurn) {
            msgs.append(item);
        }
    }

    const QString summaryRequest = QStringLiteral(
        "[SOLICITAÇÃO INTERNA DE COMPACTAÇÃO DE CONTEXTO]\n"
        "Antes de continuar a resposta, gere um Resumo Estruturado de Continuidade objetivo, direto e fiel aos fatos "
        "(em português, sem emojis, sem invenções e sem chamar ferramentas), contendo exatamente estas 5 seções:\n"
        "1. **Objetivo original do usuário**\n"
        "2. **O que já foi concluído e validado**\n"
        "3. **Arquivos lidos/alterados e comandos relevantes**\n"
        "4. **Decisões técnicas, descobertas e problemas encontrados**\n"
        "5. **Estado atual exato e próximo passo imediato**");

    msgs.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                            {QStringLiteral("content"), summaryRequest}});
    return msgs;
}

QString AppController::buildDeterministicCompactionSummary(const QVector<MessageRecord>& msgsToCompact,
                                                           const QJsonArray& turnItemsToCompact) const
{
    QString firstGoal;
    QString latestGoal;
    QStringList recentAssistantNotes;
    QStringList touchedTools;
    QSet<QString> seenTools;
    QStringList latestToolOutcomes;

    auto extractGoalSnippet = [](const MessageRecord& m) -> QString {
        QString s = m.content.trimmed().simplified();
        if (s.isEmpty() && !m.attachmentsJson.isEmpty() && m.attachmentsJson != QStringLiteral("[]")) {
            const QJsonArray att = QJsonDocument::fromJson(m.attachmentsJson.toUtf8()).array();
            QStringList names;
            for (const auto& a : att) {
                const QString n = a.toObject().value(QStringLiteral("name")).toString();
                if (!n.isEmpty()) names.append(n);
            }
            if (!names.isEmpty()) {
                s = QStringLiteral("[Anexos: %1]").arg(names.join(QStringLiteral(", ")));
            }
        }
        return s;
    };

    for (const auto& m : msgsToCompact) {
        if (m.role == QStringLiteral("user")) {
            const QString g = extractGoalSnippet(m);
            if (!g.isEmpty()) {
                if (firstGoal.isEmpty()) firstGoal = g.left(500);
                latestGoal = g.left(350);
            }
        } else if (m.role == QStringLiteral("assistant")) {
            const QString c = m.content.trimmed().simplified();
            if (!c.isEmpty()) {
                recentAssistantNotes.append(c.left(280));
                if (recentAssistantNotes.size() > 3) recentAssistantNotes.removeFirst();
            }
            if (!m.toolCallsJson.isEmpty() && m.toolCallsJson != QStringLiteral("[]")) {
                const QJsonArray tcs = QJsonDocument::fromJson(m.toolCallsJson.toUtf8()).array();
                for (const auto& tcVal : tcs) {
                    const QJsonObject tc = tcVal.toObject();
                    const QString name = tc.value(QStringLiteral("name")).toString();
                    const QString args = tc.value(QStringLiteral("arguments")).toString();
                    const QJsonObject argObj = QJsonDocument::fromJson(args.toUtf8()).object();
                    QString target = argObj.value(QStringLiteral("path")).toString();
                    if (target.isEmpty()) target = argObj.value(QStringLiteral("command")).toString().left(90);
                    if (target.isEmpty()) target = argObj.value(QStringLiteral("pattern")).toString().left(60);
                    const QString entry = target.isEmpty() ? name : QStringLiteral("%1 (%2)").arg(name, target);
                    if (!entry.isEmpty() && !seenTools.contains(entry) && touchedTools.size() < 24) {
                        seenTools.insert(entry);
                        touchedTools.append(entry);
                    }
                }
            }
        }
    }

    for (const auto& item : turnItemsToCompact) {
        const QJsonObject obj = item.toObject();
        const QString role = obj.value(QStringLiteral("role")).toString();
        if (role == QStringLiteral("assistant")) {
            const QString c = obj.value(QStringLiteral("content")).toString().trimmed().simplified();
            if (!c.isEmpty()) {
                recentAssistantNotes.append(c.left(240));
                if (recentAssistantNotes.size() > 3) recentAssistantNotes.removeFirst();
            }
            const QJsonArray tcs = obj.value(QStringLiteral("tool_calls")).toArray();
            for (const auto& tcVal : tcs) {
                const QJsonObject fn = tcVal.toObject().value(QStringLiteral("function")).toObject();
                const QString name = fn.value(QStringLiteral("name")).toString();
                const QJsonObject argObj = QJsonDocument::fromJson(fn.value(QStringLiteral("arguments")).toString().toUtf8()).object();
                QString target = argObj.value(QStringLiteral("path")).toString();
                if (target.isEmpty()) target = argObj.value(QStringLiteral("command")).toString().left(90);
                const QString entry = target.isEmpty() ? name : QStringLiteral("%1 (%2)").arg(name, target);
                if (!entry.isEmpty() && !seenTools.contains(entry) && touchedTools.size() < 24) {
                    seenTools.insert(entry);
                    touchedTools.append(entry);
                }
            }
        } else if (role == QStringLiteral("tool")) {
            const QString name = obj.value(QStringLiteral("name")).toString(
                obj.value(QStringLiteral("tool_call_id")).toString());
            const QString out = obj.value(QStringLiteral("content")).toString();
            latestToolOutcomes.append(LlmClient::condenseToolOutputOneLine(name, out));
            if (latestToolOutcomes.size() > 5) latestToolOutcomes.removeFirst();
        }
    }

    QString summary;
    summary += QStringLiteral("1. **Objetivo original do usuário**\n");
    if (!firstGoal.isEmpty()) {
        summary += QStringLiteral("- %1\n").arg(firstGoal);
    }
    if (!latestGoal.isEmpty() && latestGoal != firstGoal) {
        summary += QStringLiteral("- Solicitação mais recente: %1\n").arg(latestGoal);
    }
    if (firstGoal.isEmpty() && !m_compactionSummary.trimmed().isEmpty()) {
        summary += QStringLiteral("- Continuidade do checkpoint anterior.\n");
    }

    summary += QStringLiteral("\n2. **O que já foi concluído e validado**\n");
    if (!recentAssistantNotes.isEmpty()) {
        for (const QString& note : recentAssistantNotes) {
            summary += QStringLiteral("- %1\n").arg(note);
        }
    } else {
        summary += QStringLiteral("- %1 mensagem(ns) e %2 passo(s) anteriores consolidados localmente.\n")
                       .arg(msgsToCompact.size())
                       .arg(turnItemsToCompact.size());
    }

    summary += QStringLiteral("\n3. **Arquivos lidos/alterados e comandos relevantes**\n");
    if (!touchedTools.isEmpty()) {
        for (const QString& t : touchedTools) {
            summary += QStringLiteral("- %1\n").arg(t);
        }
    } else {
        summary += QStringLiteral("- Nenhuma ferramenta registrada no trecho compactado.\n");
    }

    summary += QStringLiteral("\n4. **Últimos resultados de ferramentas / descobertas**\n");
    if (!latestToolOutcomes.isEmpty()) {
        for (const QString& o : latestToolOutcomes) {
            summary += QStringLiteral("- %1\n").arg(o);
        }
    } else {
        summary += QStringLiteral("- Compactação determinística local executada para respeitar o teto rígido de contexto.\n");
    }

    summary += QStringLiteral("\n5. **Estado atual exato e próximo passo imediato**\n");
    summary += QStringLiteral("- Retomar exatamente a partir das mensagens/passos mais recentes preservados abaixo sem repetir etapas já concluídas.");

    if (!m_compactionSummary.trimmed().isEmpty() && firstGoal.isEmpty()) {
        summary += QStringLiteral("\n\n**Resumo prévio herdado:**\n%1").arg(m_compactionSummary.left(1200));
    }

    return summary;
}

void AppController::beginCompaction(CompactionOrigin origin,
                                    bool manual,
                                    int64_t pendingUserMessageId,
                                    uint64_t gen)
{
    const int64_t chatId = m_currentChatId;
    const int hardLimit = hardContextLimit();
    const int beforeTokens = qMax(m_usedContextTokens, estimateFullPayloadTokens());

    const char* originLabel = (origin == CompactionOrigin::Manual)
        ? "Manual"
        : (origin == CompactionOrigin::PreUserSend ? "PreUserSend" : "MidAgentStep");
    qInfo().noquote() << QStringLiteral("[AutoCompact] trigger origin=%1 chatId=%2 tokens=%3 trigger=%4 limit=%5 pendingUserMsgId=%6")
                             .arg(QLatin1String(originLabel))
                             .arg(chatId)
                             .arg(beforeTokens)
                             .arg(compactTriggerTokens())
                             .arg(m_currentContextLimit)
                             .arg(pendingUserMessageId);

    // Gather currently active post-compaction messages from m_messageModel.
    // STRICT INVARIANT #1: When PreUserSend has a pendingUserMessageId, NEVER include it
    // (or anything >= pendingUserMessageId) in the compactable pool!
    QVector<MessageRecord> activeMsgs;
    int pendingUserTokens = 0;
    const int rowCount = m_messageModel->rowCount();
    for (int i = 0; i < rowCount; ++i) {
        if (i == m_streamingRow) continue;
        const auto m = m_messageModel->recordAt(i);
        if (m.role != QStringLiteral("user") && m.role != QStringLiteral("assistant")) continue;
        if (m_compactedBeforeMessageId > 0 && m.id <= m_compactedBeforeMessageId) continue;
        if (origin == CompactionOrigin::PreUserSend && pendingUserMessageId > 0 && m.id >= pendingUserMessageId) {
            if (m.id == pendingUserMessageId) {
                const QJsonArray att = QJsonDocument::fromJson(m.attachmentsJson.toUtf8()).array();
                pendingUserTokens = approxTokensForChars(m.content.size())
                    + (att.isEmpty() ? 0 : estimateAttachmentListTokens(att))
                    + 16;
            }
            continue;
        }
        activeMsgs.append(m);
    }

    const int configuredKeep = m_settings ? qBound(1, m_settings->autoCompactKeepRecentMessages(), 20) : 4;
    QVector<MessageRecord> msgsToSummarize;
    QJsonArray turnItemsToSummarize;
    QJsonArray keptActiveTurnTail;
    int64_t newCutoffMessageId = m_compactedBeforeMessageId;

    if (origin == CompactionOrigin::MidAgentStep) {
        // Compact all historical activeMsgs + finalized current streaming message + older atomic tool groups
        msgsToSummarize = activeMsgs;
        if (m_streamingRow >= 0 && m_streamingRow < m_messageModel->rowCount()) {
            const auto streamingRec = m_messageModel->recordAt(m_streamingRow);
            newCutoffMessageId = streamingRec.id;
        } else if (!activeMsgs.isEmpty()) {
            newCutoffMessageId = activeMsgs.last().id;
        }

        const QJsonArray cleanTurn = sanitizeToolSequence(m_activeTurnConversation);

        // Partition cleanTurn into atomic groups (STRICT INVARIANT #2: never split assistant(tool_calls) -> tool(result))
        struct GroupRange { int start; int end; int tokens; };
        QVector<GroupRange> groups;
        int idx = 0;
        const int n = cleanTurn.size();
        while (idx < n) {
            const QJsonObject obj = cleanTurn.at(idx).toObject();
            const QString role = obj.value(QStringLiteral("role")).toString();
            int end = idx + 1;
            if (role == QStringLiteral("assistant") && !obj.value(QStringLiteral("tool_calls")).toArray().isEmpty()) {
                while (end < n && cleanTurn.at(end).toObject().value(QStringLiteral("role")).toString() == QStringLiteral("tool")) {
                    ++end;
                }
            }
            int tok = 0;
            for (int k = idx; k < end; ++k) {
                tok += LlmClient::estimateMessageTokens(cleanTurn.at(k).toObject());
            }
            groups.append({idx, end, tok});
            idx = end;
        }

        // Keep trailing 1..2 atomic groups only if they stay genuinely compact (<= ~18k tokens)
        const int maxKeepGroups = qMin(qMin(configuredKeep, 2), qMax(0, groups.size() - 1));
        int keptGroups = 0;
        int keptTok = 0;
        const int tailBudget = qMin(18000, qMax(2048, hardLimit / 10));
        for (int g = groups.size() - 1; g >= 0 && keptGroups < maxKeepGroups; --g) {
            if (keptTok + groups.at(g).tokens > tailBudget) break;
            keptTok += groups.at(g).tokens;
            ++keptGroups;
        }

        const int splitGroupIdx = groups.size() - keptGroups;
        for (int g = 0; g < splitGroupIdx; ++g) {
            for (int k = groups.at(g).start; k < groups.at(g).end; ++k) {
                turnItemsToSummarize.append(cleanTurn.at(k));
            }
        }
        for (int g = splitGroupIdx; g < groups.size(); ++g) {
            for (int k = groups.at(g).start; k < groups.at(g).end; ++k) {
                keptActiveTurnTail.append(cleanTurn.at(k));
            }
        }
        keptActiveTurnTail = sanitizeToolSequence(keptActiveTurnTail);
    } else {
        // PreUserSend or Manual
        // Note: For PreUserSend with pendingUserMessageId > 0, activeMsgs ONLY contains messages strictly BEFORE pendingUserMessageId!
        const bool pendingExcluded = (origin == CompactionOrigin::PreUserSend && pendingUserMessageId > 0);
        const int minKeep = (origin == CompactionOrigin::PreUserSend && !pendingExcluded) ? 1 : 0;
        int keepCount = 0;
        if (origin == CompactionOrigin::Manual) {
            keepCount = (activeMsgs.size() > configuredKeep) ? configuredKeep : 0;
        } else if (pendingExcluded) {
            const int maxKeepHist = qMax(0, configuredKeep - 1);
            keepCount = qMin(maxKeepHist, qMax(0, activeMsgs.size() - 1));
        } else {
            keepCount = qMin(configuredKeep, qMax(minKeep, activeMsgs.size() - 1));
            if (activeMsgs.size() <= 1) keepCount = activeMsgs.size();
        }

        // Tighten kept-history budget so post-compaction payload actually drops sharply (e.g. 234k -> < 25k)
        const int keptHistoryBudget = qMin(18000, qMax(4096, hardLimit / 8));
        const int baseAndSummaryEst = approxTokensForChars(buildSystemPrompt().size()) + 2000;
        auto keptTokensForCount = [&](int kCount) -> int {
            int sum = 0;
            for (int i = activeMsgs.size() - kCount; i < activeMsgs.size(); ++i) {
                const auto& m = activeMsgs.at(i);
                const QJsonArray att = QJsonDocument::fromJson(m.attachmentsJson.toUtf8()).array();
                sum += approxTokensForChars(m.content.size())
                     + (att.isEmpty() ? 0 : estimateAttachmentListTokens(att))
                     + 16;
            }
            return sum;
        };

        while (keepCount > minKeep && (baseAndSummaryEst + pendingUserTokens + keptTokensForCount(keepCount) > keptHistoryBudget)) {
            --keepCount;
        }

        const int compactCount = activeMsgs.size() - keepCount;
        for (int i = 0; i < compactCount; ++i) {
            msgsToSummarize.append(activeMsgs.at(i));
        }
        if (compactCount > 0) {
            newCutoffMessageId = activeMsgs.at(compactCount - 1).id;
        }
    }

    // Double-check Invariant #1: cutoff can NEVER swallow pendingUserMessageId
    if (origin == CompactionOrigin::PreUserSend && pendingUserMessageId > 0 && newCutoffMessageId >= pendingUserMessageId) {
        newCutoffMessageId = m_compactedBeforeMessageId;
        for (const auto& m : activeMsgs) {
            if (m.id < pendingUserMessageId) {
                newCutoffMessageId = qMax(newCutoffMessageId, m.id);
            }
        }
    }

    // Build KV-cache-preserving summary prompt (reuses exact system + cached history prefix before pendingUserMessageId)
    const int64_t excludeFromId = (origin == CompactionOrigin::PreUserSend && pendingUserMessageId > 0)
        ? pendingUserMessageId
        : 0;
    const QJsonArray summaryPrompt = buildCompactionSummaryPrompt(origin, excludeFromId);
    const int summaryReqTokens = LlmClient::estimatePayloadTokens(summaryPrompt);
    const bool hasAnythingToSummarize = (!msgsToSummarize.isEmpty() || !turnItemsToSummarize.isEmpty() || !m_compactionSummary.isEmpty());
    const bool nearOrAboveCeiling = (beforeTokens + 2048 >= m_currentContextLimit)
        || (summaryReqTokens + 2048 >= m_currentContextLimit);

    // Show clear status immediately when entering Compacting
    m_isCompacting = true;
    m_compactionStatusText = QStringLiteral("Compactando contexto (%1 → ...) e salvando na memória...")
                                 .arg(formatCompactTokenCount(beforeTokens));
    emit compactionStateChanged();

    // Camada 3 immediate fast-path: if nothing to summarize or currentTokens + 2048 >= effectiveContextLimit,
    // skip LLM summary call (zero risk of OOM/SIGKILL/overflow) and apply deterministic local compaction immediately!
    if (!hasAnythingToSummarize || nearOrAboveCeiling) {
        qInfo().noquote() << QStringLiteral("[AutoCompact] summary fallback (fast-path) chatId=%1 reason=%2")
                                 .arg(chatId)
                                 .arg(!hasAnythingToSummarize ? QStringLiteral("no_history_to_summarize")
                                                              : QStringLiteral("near_or_above_context_ceiling"));
        const QString detSummary = buildDeterministicCompactionSummary(msgsToSummarize, turnItemsToSummarize);
        finalizeCompaction(origin,
                           manual,
                           /*forcedFallback=*/true,
                           beforeTokens,
                           newCutoffMessageId,
                           pendingUserMessageId,
                           gen,
                           detSummary,
                           keptActiveTurnTail);
        return;
    }

    // Camada 1: Asynchronous KV-cache-preserving LLM summary (reasoning_effort="none", max_tokens=1536, temp=0.2, no tools, 35s timeout)
    QPointer<AppController> guard(this);
    m_llm->requestCompactionSummary(
        summaryPrompt,
        m_compactionSummaryTimeoutMs,
        [guard, chatId, origin, manual, beforeTokens, newCutoffMessageId, pendingUserMessageId, gen,
         msgsToSummarize, turnItemsToSummarize, keptActiveTurnTail](
            bool ok, const QString& summary, const QString& err) {
            if (!guard) return;
            if (guard->m_compactionGeneration != gen
                || guard->m_currentChatId != chatId
                || guard->m_stopRequested.load(std::memory_order_acquire)) {
                qInfo().noquote() << QStringLiteral("[AutoCompact] summary ignored (cancelled/stale) chatId=%1 gen=%2")
                                         .arg(chatId)
                                         .arg(gen);
                return;
            }
            if (ok && !summary.trimmed().isEmpty()) {
                qInfo().noquote() << QStringLiteral("[AutoCompact] summary ok chatId=%1 chars=%2")
                                         .arg(chatId)
                                         .arg(summary.trimmed().size());
                guard->finalizeCompaction(origin,
                                          manual,
                                          /*forcedFallback=*/false,
                                          beforeTokens,
                                          newCutoffMessageId,
                                          pendingUserMessageId,
                                          gen,
                                          summary.trimmed(),
                                          keptActiveTurnTail);
            } else {
                // Camada 3 fallback: NEVER silently die on HTTP 4xx/5xx, socket close / SIGKILL, timeout or empty body
                qInfo().noquote() << QStringLiteral("[AutoCompact] summary fallback chatId=%1 reason=%2")
                                         .arg(chatId)
                                         .arg(err.isEmpty() ? QStringLiteral("empty_response") : err);
                const QString detSummary = guard->buildDeterministicCompactionSummary(msgsToSummarize, turnItemsToSummarize);
                guard->finalizeCompaction(origin,
                                          manual,
                                          /*forcedFallback=*/true,
                                          beforeTokens,
                                          newCutoffMessageId,
                                          pendingUserMessageId,
                                          gen,
                                          detSummary,
                                          keptActiveTurnTail);
            }
        },
        m_activeLlmEngine);
}

void AppController::finalizeCompaction(CompactionOrigin origin,
                                       bool manual,
                                       bool forcedFallback,
                                       int beforeTokens,
                                       int64_t cutoffMessageId,
                                       int64_t pendingUserMessageId,
                                       uint64_t gen,
                                       const QString& summary,
                                       const QJsonArray& keptActiveTurnTail)
{
    if (gen != m_compactionGeneration || m_stopRequested.load(std::memory_order_acquire)) {
        return;
    }

    const int hardLimit = hardContextLimit();
    const int hardTarget75 = static_cast<int>(static_cast<qint64>(hardLimit) * 75 / 100);

    // If compacting mid-turn, finalize the pre-compaction streaming bubble cleanly so history stays 100% preserved
    if (origin == CompactionOrigin::MidAgentStep && m_streamingRow >= 0 && m_streamingRow < m_messageModel->rowCount()) {
        m_streamFlushTimer.stop();
        m_dbCheckpointTimer.stop();
        flushStreamingBuffers(false);
        closeOpenTextAndReasoningSegments();

        MessageRecord prevRec = m_messageModel->recordAt(m_streamingRow);
        prevRec.segmentsJson = serializeActiveSegments();
        prevRec.elapsedMs = m_liveElapsedMs;
        prevRec.tokPerSec = m_liveTokPerSec;
        prevRec.status = QStringLiteral("done");
        m_db->updateMessage(prevRec);
        m_messageModel->setSegmentsJson(m_streamingRow, prevRec.segmentsJson);
        m_messageModel->finishStreaming(m_streamingRow, prevRec.promptTokens, prevRec.completionTokens, m_liveTokPerSec, m_liveElapsedMs, QStringLiteral("done"));

        if (prevRec.id > cutoffMessageId) {
            cutoffMessageId = prevRec.id;
        }
        m_streamingRow = -1;
        m_activeTurnConversation = sanitizeToolSequence(keptActiveTurnTail);
    }

    // STRICT INVARIANT #1: cutoffMessageId MUST remain strictly < pendingUserMessageId
    if (origin == CompactionOrigin::PreUserSend && pendingUserMessageId > 0 && cutoffMessageId >= pendingUserMessageId) {
        int64_t safeCutoff = m_compactedBeforeMessageId;
        for (int i = 0; i < m_messageModel->rowCount(); ++i) {
            const auto m = m_messageModel->recordAt(i);
            if ((m.role == QStringLiteral("user") || m.role == QStringLiteral("assistant"))
                && m.id < pendingUserMessageId) {
                safeCutoff = qMax(safeCutoff, m.id);
            }
        }
        cutoffMessageId = safeCutoff;
    }

    m_compactedBeforeMessageId = qMax(m_compactedBeforeMessageId, cutoffMessageId);
    m_compactionSummary = summary.trimmed();
    ++m_compactionCount;

    // Camada 3 safety check: guarantee post-compaction payload stays strictly below hardLimit * 0.75
    auto enforcePostCompactionBudget = [&]() {
        int est = estimateFullPayloadTokens();
        if (est <= hardTarget75) return;

        forcedFallback = true;

        // 1. Condense large tool outputs in m_activeTurnConversation to 1-line summaries
        for (int i = 0; i < m_activeTurnConversation.size(); ++i) {
            QJsonObject obj = m_activeTurnConversation.at(i).toObject();
            if (obj.value(QStringLiteral("role")).toString() == QStringLiteral("tool")) {
                const QString c = obj.value(QStringLiteral("content")).toString();
                if (c.size() > 360) {
                    const QString name = obj.value(QStringLiteral("name")).toString(
                        obj.value(QStringLiteral("tool_call_id")).toString());
                    obj.insert(QStringLiteral("content"), LlmClient::condenseToolOutputOneLine(name, c));
                    m_activeTurnConversation[i] = obj;
                }
            }
        }
        est = estimateFullPayloadTokens();
        if (est <= hardTarget75) return;

        // 2. Drop oldest atomic groups from m_activeTurnConversation without splitting tool_call/tool pairs
        while (!m_activeTurnConversation.isEmpty() && estimateFullPayloadTokens() > hardTarget75) {
            const QJsonObject first = m_activeTurnConversation.at(0).toObject();
            int dropEnd = 1;
            if (first.value(QStringLiteral("role")).toString() == QStringLiteral("assistant")
                && !first.value(QStringLiteral("tool_calls")).toArray().isEmpty()) {
                while (dropEnd < m_activeTurnConversation.size()
                       && m_activeTurnConversation.at(dropEnd).toObject().value(QStringLiteral("role")).toString() == QStringLiteral("tool")) {
                    ++dropEnd;
                }
            }
            for (int d = 0; d < dropEnd; ++d) {
                m_activeTurnConversation.removeFirst();
            }
        }
        m_activeTurnConversation = sanitizeToolSequence(m_activeTurnConversation);
        est = estimateFullPayloadTokens();
        if (est <= hardTarget75) return;

        // 3. Advance compaction cutoff across older kept DB messages while NEVER swallowing pendingUserMessageId
        QVector<MessageRecord> remaining;
        for (int i = 0; i < m_messageModel->rowCount(); ++i) {
            if (i == m_streamingRow) continue;
            const auto m = m_messageModel->recordAt(i);
            if (m.role != QStringLiteral("user") && m.role != QStringLiteral("assistant")) continue;
            if (m_compactedBeforeMessageId > 0 && m.id <= m_compactedBeforeMessageId) continue;
            if (origin == CompactionOrigin::PreUserSend && pendingUserMessageId > 0 && m.id >= pendingUserMessageId) continue;
            remaining.append(m);
        }
        const int keepFloor = (origin == CompactionOrigin::PreUserSend && pendingUserMessageId <= 0 && !remaining.isEmpty()) ? 1 : 0;
        int dropIdx = 0;
        while ((remaining.size() - dropIdx) > keepFloor && estimateFullPayloadTokens() > hardTarget75) {
            m_compactedBeforeMessageId = remaining.at(dropIdx).id;
            ++dropIdx;
        }
        if (estimateFullPayloadTokens() > hardTarget75) {
            m_hardCapPayloadTokens = hardTarget75;
        }
    };

    enforcePostCompactionBudget();

    // Camada 1.3: Automatically save checkpoint to active Memory scope (respecting strict isolation)
    bool savedToMemory = false;
    QString savedMemoryScope;
    if (m_settings && m_settings->autoCompactSaveToMemory() && m_memory) {
        const MemoryMode memMode = memoryModeFromString(m_currentMemoryMode);
        if (memMode == MemoryMode::ProjectOnly) {
            if (m_currentProjectId.has_value() && *m_currentProjectId > 0) {
                savedToMemory = (m_memory->upsertChatCheckpoint(
                                     QStringLiteral("project"), m_currentProjectId, m_currentChatId, m_currentChatTitle, m_compactionSummary) > 0);
                savedMemoryScope = QStringLiteral("project");
            }
        } else if (memMode == MemoryMode::GlobalAndProject) {
            if (m_currentProjectId.has_value() && *m_currentProjectId > 0) {
                savedToMemory = (m_memory->upsertChatCheckpoint(
                                     QStringLiteral("project"), m_currentProjectId, m_currentChatId, m_currentChatTitle, m_compactionSummary) > 0);
                savedMemoryScope = QStringLiteral("project");
            } else {
                savedToMemory = (m_memory->upsertChatCheckpoint(
                                     QStringLiteral("global"), std::nullopt, m_currentChatId, m_currentChatTitle, m_compactionSummary) > 0);
                savedMemoryScope = QStringLiteral("global");
            }
        } else if (memMode == MemoryMode::GlobalOnly) {
            savedToMemory = (m_memory->upsertChatCheckpoint(
                                 QStringLiteral("global"), std::nullopt, m_currentChatId, m_currentChatTitle, m_compactionSummary) > 0);
            savedMemoryScope = QStringLiteral("global");
        }
        // MemoryMode::Off -> strictly zero leakage to global or project memory
    }

    const int afterTokens = estimateFullPayloadTokens();

    QJsonObject meta;
    meta.insert(QStringLiteral("beforeTokens"), beforeTokens);
    meta.insert(QStringLiteral("afterTokens"), afterTokens);
    meta.insert(QStringLiteral("savedToMemory"), savedToMemory);
    meta.insert(QStringLiteral("memoryScope"), savedMemoryScope);
    meta.insert(QStringLiteral("manual"), manual);
    meta.insert(QStringLiteral("forced"), forcedFallback);
    meta.insert(QStringLiteral("compactionNumber"), m_compactionCount);

    MessageRecord dividerMsg;
    dividerMsg.chatId = m_currentChatId;
    dividerMsg.role = QStringLiteral("compaction");
    dividerMsg.content = m_compactionSummary;
    dividerMsg.segmentsJson = QString::fromUtf8(QJsonDocument(meta).toJson(QJsonDocument::Compact));
    dividerMsg.status = QStringLiteral("done");

    // Camada 2: Atomic SQLite commit (compaction_summary + compacted_before_message_id + context_tokens_used + visual divider)
    if (m_currentChatId > 0) {
        dividerMsg.id = m_db->commitCompactionAtomic(
            m_currentChatId,
            m_compactedBeforeMessageId,
            m_compactionSummary,
            m_compactionCount,
            afterTokens,
            dividerMsg);
    }
    m_messageModel->appendMessage(dividerMsg, false);

    // Immediately drop context usage bar to post-compaction real active payload size
    m_lastPromptTokens = 0;
    m_lastCompletionTokens = 0;
    m_serverBaseContextTokens = 0;
    m_unmeasuredDeltaTokens = 0;
    m_streamedTurnChars = 0;
    m_usedContextTokens = afterTokens;
    m_turnBaseTokens = afterTokens;
    m_contextUsageIsExact = false;
    emit contextUsageChanged();

    qInfo().noquote() << QStringLiteral("[AutoCompact] persisted chatId=%1 cutoffMsgId=%2 beforeTokens=%3 newTokens=%4 savedToMemory=%5 forced=%6")
                             .arg(m_currentChatId)
                             .arg(m_compactedBeforeMessageId)
                             .arg(beforeTokens)
                             .arg(afterTokens)
                             .arg(savedToMemory ? 1 : 0)
                             .arg(forcedFallback ? 1 : 0);

    emit contextCompacted(beforeTokens, afterTokens, savedToMemory, forcedFallback);
    emit scrollToBottomRequested();

    const bool hasContinuation = (m_pendingContinuation.isActive()
                                  && m_pendingContinuation.generation == gen
                                  && m_pendingContinuation.chatId == m_currentChatId);

    if (!hasContinuation) {
        // Manual compaction: fire-and-forget /v1/trim and return cleanly to Idle
        if (m_llm) {
            m_llm->trimVram(/*silent=*/true);
        }
        m_isCompacting = false;
        m_compactionStatusText.clear();
        emit compactionStateChanged();
        setTurnPhase(TurnPhase::Idle);
        scheduleDrainQueuedMessage();
        return;
    }

    // Continuation guaranteed: fire bounded POST /v1/trim (max 450ms, never blocks/aborts on failure)
    // and ALWAYS dispatch resumePendingContinuation(gen) via Qt::QueuedConnection!
    // Note: m_isGenerating stays true throughout so the Stop button never flickers.
    QPointer<AppController> guard(this);
    auto scheduleResume = [guard, gen]() {
        if (!guard) return;
        QMetaObject::invokeMethod(guard.data(), [guard, gen]() {
            if (!guard) return;
            guard->resumePendingContinuation(gen);
        }, Qt::QueuedConnection);
    };

    if (m_llm) {
        m_llm->trimVramBounded(450, scheduleResume);
    } else {
        scheduleResume();
    }
}

void AppController::resumePendingContinuation(uint64_t gen)
{
    if (gen != m_compactionGeneration || m_stopRequested.load(std::memory_order_acquire)) {
        return;
    }
    if (!m_pendingContinuation.isActive() || m_pendingContinuation.generation != gen
        || m_pendingContinuation.chatId != m_currentChatId) {
        if (m_isCompacting) {
            m_isCompacting = false;
            m_compactionStatusText.clear();
            emit compactionStateChanged();
        }
        setTurnPhase(TurnPhase::Idle);
        return;
    }

    const PendingContinuation cont = m_pendingContinuation;
    m_pendingContinuation.clear();

    // Clear compacting banner right as streaming begins; m_isGenerating stays true with zero flicker!
    m_isCompacting = false;
    m_compactionStatusText.clear();
    emit compactionStateChanged();

    if (cont.kind == PendingContinuation::Kind::ResumeUserTurn) {
        qInfo().noquote() << QStringLiteral("[AutoCompact] resuming user turn chatId=%1 userMsgId=%2")
                                 .arg(cont.chatId)
                                 .arg(cont.userMessageId);
        dispatchLlmTurnAfterPreflight();
    } else if (cont.kind == PendingContinuation::Kind::ResumeAgentStep) {
        qInfo().noquote() << QStringLiteral("[AutoCompact] resuming agent step chatId=%1 stepIndex=%2")
                                 .arg(cont.chatId)
                                 .arg(cont.stepIndex);
        // Seamlessly open continuation streaming assistant bubble below the divider and resume the agent loop
        MessageRecord contMsg;
        contMsg.chatId = m_currentChatId;
        contMsg.role = QStringLiteral("assistant");
        contMsg.status = QStringLiteral("streaming");
        contMsg.id = m_db->insertMessage(contMsg);
        m_streamingRow = m_messageModel->appendMessage(contMsg, true);

        m_accumulatedToolStates.clear();
        m_accumulatedSources.clear();
        m_activeSegments.clear();
        m_openReasoningSegmentIdx = -1;
        m_openTextSegmentIdx = -1;
        m_needContentStepBreak = false;
        m_needReasoningStepBreak = false;
        m_pendingReasoningDelta.clear();
        m_pendingContentDelta.clear();
        m_checkpointDirty = false;
        m_streamedTurnChars = 0;
        m_lastRepetitionCheckChars = 0;
        m_turnBaseTokens = m_usedContextTokens;
        m_midTurnCompactedSinceLastStep = true;

        setTurnPhase(TurnPhase::Streaming);
        m_streamFlushTimer.start();
        m_dbCheckpointTimer.start();
        emit scrollToBottomRequested();

        sendAgentFollowUp();
    }
}

QString AppController::buildSystemPrompt() const
{
    const QString engineLabel = (m_activeLlmEngine == QStringLiteral("glimmer"))
        ? QStringLiteral("Basalt-Ada Muse Glimmer 1.5")
        : QStringLiteral("Basalt-Ada Qwen4-35B-A3B");
    QString sysPrompt = QStringLiteral(
        "Você é o assistente DFDX047 rodando localmente (CachyOS Linux / %1). "
        "Seja preciso e honesto; responda no idioma do usuário (português por padrão).")
        .arg(engineLabel);

    if (m_settings && m_settings->directStyleNoEmoji()) {
        sysPrompt += QStringLiteral(
            "\nEstilo: responda de forma direta, séria, clara e técnica, explicando tudo o que for necessário sem enchimento. "
            "Organize a resposta com parágrafos, títulos e listas com quebras de linha limpas. "
            "Evite emojis decorativos (use texto e estrutura, salvo se o usuário pedir explicitamente).");
    }

    if (m_currentArtifactsEnabled) {
        sysPrompt += QStringLiteral(
            "\nArtefatos: para criar ou iterar interfaces/protótipos (html, react, qml), SVGs, tabelas CSV ou documentos Markdown, "
            "use a ferramenta artifact (create/update/patch; prefira patch para ajustes incrementais). "
            "Para entregar arquivos reais (.html, .svg, .png, .md, .csv, .zip, .pdf, .docx, .xlsx), use export_file. "
            "Ao gerar ou editar uma imagem por código (ex.: Python/Pillow/SVG), chame present_image(path) para exibi-la diretamente no chat para o usuário.");
    }

    if (m_currentMarkdownSummaryEnabled) {
        const QString targetPath = m_artifacts
            ? m_artifacts->canonicalSessionSummaryPath(m_currentChatId)
            : QStringLiteral("RESUMO_SESSAO.md");
        sysPrompt += QStringLiteral(
            "\n[RESUMO .MD DA SESSÃO ATIVO]: Ao concluir sua tarefa ou gerar um resumo/relatório estruturado, "
            "salve e atualize o arquivo único de sessão chamando `artifact` com `action=\"create\"`, `kind=\"markdown\"`, `session_summary=true` "
            "(isso atualiza sempre o mesmo arquivo `%1` na pasta ativa sem criar duplicatas). "
            "Só informe `file_path` diferente (ex.: `README.md`, `RELEASE_PT.md`, `RELEASE_EN.md`) quando o usuário pedir explicitamente arquivos `.md` específicos ou separados (como README ou release em vários idiomas para Git).")
            .arg(targetPath);
    } else if (m_mdSummaryToggledDuringTurn) {
        sysPrompt += QStringLiteral(
            "\n[RESUMO .MD DA SESSÃO DESLIGADO]: O usuário desativou o resumo automático em .md neste turno. "
            "NÃO crie nem atualize `RESUMO_SESSAO.md` automaticamente (responda normalmente no chat, salvo se o usuário pedir explicitamente um arquivo).");
    }

    if (m_currentExecutionMode == QStringLiteral("plan")) {
        sysPrompt += QStringLiteral(
            "\n[MODO PLANO]: Primeiro investigue com ferramentas de leitura (read_file/list_dir/search_text), apresente um plano claro e objetivo ao usuário e peça confirmação antes de editar arquivos ou executar comandos no shell.");
    } else if (m_currentExecutionMode == QStringLiteral("agent")) {
        sysPrompt += QStringLiteral(
            "\n[MODO AGENTE AUTÔNOMO]: Você tem acesso direto ao terminal bash (run_shell) e ao sistema de arquivos do PC. "
            "Use as ferramentas com objetividade para investigar, editar, compilar e verificar resultados reais sem inventar saídas. "
            "Em turnos com múltiplas ferramentas, não repita saudações, status ou a resposta inicial ao usuário a cada etapa intermediária; "
            "nunca narre ou simule saídas de comandos/arquivos em texto sem realmente chamar a ferramenta correspondente; "
            "avance diretamente nas ações e apresente o resumo final somente ao concluir.");
    }

    if (m_currentProjectId.has_value()) {
        const auto pOpt = m_db->getProject(*m_currentProjectId);
        if (pOpt.has_value()) {
            sysPrompt += QStringLiteral("\n\nProjeto: %1").arg(pOpt->name);
            if (!pOpt->workingDir.isEmpty()) {
                sysPrompt += QStringLiteral(" | Pasta raiz: %1").arg(pOpt->workingDir);
            }
            if (!pOpt->rulesFile.isEmpty() && QFile::exists(pOpt->rulesFile)) {
                QFile rf(pOpt->rulesFile);
                if (rf.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    sysPrompt += QStringLiteral("\n\nRegras do projeto:\n") + QString::fromUtf8(rf.readAll());
                }
            }
            if (!pOpt->instructions.trimmed().isEmpty()) {
                sysPrompt += QStringLiteral("\n\nInstruções do projeto:\n") + pOpt->instructions;
            }
            const QJsonArray ctxFiles = QJsonDocument::fromJson(pOpt->contextFilesJson.toUtf8()).array();
            for (const auto& item : ctxFiles) {
                const QJsonObject obj = item.toObject();
                const QString fpath = obj.value(QStringLiteral("path")).toString();
                const QString fname = obj.value(QStringLiteral("name")).toString();
                if (fpath.isEmpty() || !QFile::exists(fpath)) continue;
                QFile cf(fpath);
                if (cf.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    const QString chunk = QString::fromUtf8(cf.readAll());
                    if (!chunk.isEmpty()) {
                        sysPrompt += QStringLiteral("\n\nArquivo de contexto do projeto (%1):\n%2").arg(fname, chunk);
                    }
                }
            }
        }
    }

    const MemoryMode memMode = memoryModeFromString(m_currentMemoryMode);
    sysPrompt += m_memory->formatPromptBlock(memMode, m_currentProjectId);

    if (!m_turnArtifactNotices.isEmpty()) {
        sysPrompt += m_turnArtifactNotices;
    }

    return sysPrompt;
}

QJsonArray AppController::buildApiMessages(bool forTokenEstimation, int64_t excludeFromMessageId) const
{
    QJsonArray arr;

    const QString sysPrompt = buildSystemPrompt();
    arr.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                           {QStringLiteral("content"), sysPrompt}});

    // Enforce effective context window budget (hardContextLimit) keeping system + anchor + newest post-compaction turns
    const int inputBudgetTokens = hardContextLimit();
    int usedTokens = LlmClient::approxTokensForChars(sysPrompt.size()) + 32;

    const bool hasAnchor = !m_compactionSummary.trimmed().isEmpty();
    QString anchorText;
    if (hasAnchor) {
        anchorText = QStringLiteral("[Resumo de Continuidade — Contexto Compactado #%1]\n\n%2")
                         .arg(qMax(1, m_compactionCount))
                         .arg(m_compactionSummary.trimmed());
        usedTokens += LlmClient::approxTokensForChars(anchorText.size()) + 32;
    }

    const bool localSrv = m_settings->isLocalHostConnection();
    // Do NOT re-inject giant historical reasoning_content from already-completed turns!
    // Active multi-step tool reasoning is preserved in m_activeTurnConversation (after last user msg),
    // matching Qwen4's native preserve_thinking=False protocol and preventing 100k+ token thinking bloat & loops.
    const int count = m_messageModel->rowCount();
    QVector<QJsonObject> historyReversed;
    for (int i = count - 1; i >= 0; --i) {
        if (i == m_streamingRow) continue;
        const auto m = m_messageModel->recordAt(i);
        if (m.role != QStringLiteral("user") && m.role != QStringLiteral("assistant")) continue;
        if (excludeFromMessageId > 0 && m.id >= excludeFromMessageId) continue;
        if (m_compactedBeforeMessageId > 0 && m.id <= m_compactedBeforeMessageId) break;

        const QJsonArray att = QJsonDocument::fromJson(m.attachmentsJson.toUtf8()).array();
        const QString effectiveContent = (m.role == QStringLiteral("assistant"))
            ? formatHistoricalAssistantContent(m)
            : m.content;
        const int estMsgTokens = LlmClient::approxTokensForChars(effectiveContent.size())
            + (att.isEmpty() ? 0 : estimateAttachmentListTokens(att))
            + 16;
        if (!historyReversed.isEmpty() && (usedTokens + estMsgTokens > inputBudgetTokens)) {
            break;
        }
        usedTokens += estMsgTokens;

        QJsonObject msgObj;
        msgObj.insert(QStringLiteral("role"), m.role);
        if (m.role == QStringLiteral("user") && !att.isEmpty()) {
            if (LlmClient::hasMultimodalAttachments(att)) {
                if (forTokenEstimation) {
                    QJsonArray estParts;
                    for (const auto& item : att) {
                        const QString k = item.toObject().value(QStringLiteral("kind")).toString();
                        if (k == QStringLiteral("image")) {
                            estParts.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("image_url")}});
                        } else if (k == QStringLiteral("video")) {
                            estParts.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("video_url")}});
                        }
                    }
                    const QString txt = LlmClient::formatAttachmentsForPrompt(m.content, att);
                    if (!txt.isEmpty()) {
                        estParts.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                                    {QStringLiteral("text"), txt}});
                    }
                    msgObj.insert(QStringLiteral("content"), estParts);
                } else {
                    msgObj.insert(QStringLiteral("content"), LlmClient::buildMultimodalContent(m.content, att, localSrv));
                }
            } else {
                msgObj.insert(QStringLiteral("content"), LlmClient::formatAttachmentsForPrompt(m.content, att));
            }
        } else {
            msgObj.insert(QStringLiteral("content"), effectiveContent);
        }
        historyReversed.append(msgObj);
    }

    if (hasAnchor) {
        QString nextRole;
        if (!historyReversed.isEmpty()) {
            nextRole = historyReversed.last().value(QStringLiteral("role")).toString();
        } else if (!m_activeTurnConversation.isEmpty()) {
            nextRole = m_activeTurnConversation.at(0).toObject().value(QStringLiteral("role")).toString();
        }

        if (nextRole.isEmpty()) {
            anchorText += QStringLiteral("\n\nContinue imediatamente a execução da tarefa a partir do estado atual descrito acima.");
            arr.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                   {QStringLiteral("content"), anchorText}});
        } else if (nextRole == QStringLiteral("user")) {
            arr.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                   {QStringLiteral("content"), anchorText}});
            arr.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("assistant")},
                                   {QStringLiteral("content"), QStringLiteral("Contexto anterior consolidado a partir do resumo acima. Seguindo a partir deste ponto.")}});
        } else {
            // Next message is assistant (e.g. preserved mid-turn assistant(tool_calls) -> tool(result))
            arr.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                   {QStringLiteral("content"), anchorText}});
        }
    }

    for (int i = historyReversed.size() - 1; i >= 0; --i) {
        arr.append(historyReversed.at(i));
    }
    if (m_hardCapPayloadTokens > 0) {
        const MemoryMode memMode = memoryModeFromString(m_currentMemoryMode);
        const QJsonArray tools = ToolRegistry::schemasFor(
            m_currentAgentMode,
            m_currentWebSearch,
            memMode != MemoryMode::Off,
            m_currentArtifactsEnabled || m_currentMarkdownSummaryEnabled);
        arr = LlmClient::enforceContextCeiling(arr, tools, m_hardCapPayloadTokens);
    }
    return arr;
}

void AppController::stopGeneration()
{
    if (m_switchingToQwen) {
        cancelQwenAutoSwitch();
        return;
    }
    if (!m_isGenerating && !m_isCompacting && m_turnPhase == TurnPhase::Idle
        && !m_pendingContinuation.isActive() && m_streamingRow < 0
        && !m_llm->isStreaming() && !m_llm->isCompactionRequestActive() && !m_agent->isBusy()) {
        return;
    }

    m_stopRequested.store(true, std::memory_order_release);
    ++m_compactionGeneration;
    m_pendingContinuation.clear();
    m_streamFlushTimer.stop();
    m_dbCheckpointTimer.stop();

    // Preserve every already-received token before aborting
    flushStreamingBuffers(false);

    // Cancel active subprocesses (PGID SIGTERM -> async SIGKILL), web replies, SSE stream, trim & compaction call
    m_agent->reset();
    m_llm->abort();
    m_llm->abortCompaction();
    m_llm->abortTrim();

    if (m_streamingRow >= 0 && m_streamingRow < m_messageModel->rowCount()) {
        // Mark any still-running tool calls as interrupted
        bool toolsUpdated = false;
        for (auto& st : m_accumulatedToolStates) {
            if (st.status == QStringLiteral("running") || st.status == QStringLiteral("awaiting_approval")) {
                st.status = QStringLiteral("interrupted");
                st.summary = QStringLiteral("Interrompido pelo usuário");
                toolsUpdated = true;
            }
        }
        if (toolsUpdated) {
            m_messageModel->setToolCallsJson(
                m_streamingRow,
                QString::fromUtf8(QJsonDocument(ToolRegistry::toJsonArray(m_accumulatedToolStates)).toJson(QJsonDocument::Compact)));
        }

        MessageRecord rec = m_messageModel->recordAt(m_streamingRow);
        closeOpenTextAndReasoningSegments();
        rec.segmentsJson = serializeActiveSegments();
        m_messageModel->setSegmentsJson(m_streamingRow, rec.segmentsJson);
        rec.elapsedMs = m_liveElapsedMs;
        rec.tokPerSec = m_liveTokPerSec;
        rec.status = QStringLiteral("interrupted");
        m_db->updateMessage(rec);
        m_messageModel->finishStreaming(
            m_streamingRow,
            rec.promptTokens,
            rec.completionTokens,
            m_liveTokPerSec,
            m_liveElapsedMs,
            QStringLiteral("interrupted"));
    }

    const bool wasCompacting = m_isCompacting;
    m_streamingRow = -1;
    m_isCompacting = false;
    m_compactionStatusText.clear();
    m_activeTurnConversation = QJsonArray();
    m_midTurnCompactedSinceLastStep = false;
    m_pendingReasoningDelta.clear();
    m_pendingContentDelta.clear();
    m_checkpointDirty = false;
    clearAgentPauseState();
    if (m_activity) m_activity->setAgentIdle();

    if (wasCompacting) {
        emit compactionStateChanged();
    }
    emit liveMetricsChanged();
    setTurnPhase(TurnPhase::Idle);
    recomputeContextEstimate(true);
}

void AppController::regenerateLast()
{
    if (m_isGenerating || m_isCompacting || m_messageModel->rowCount() == 0) return;
    clearAgentPauseState();
    const int lastRow = m_messageModel->rowCount() - 1;
    const auto lastMsg = m_messageModel->recordAt(lastRow);
    if (lastMsg.role == QStringLiteral("assistant")) {
        m_db->deleteMessage(lastMsg.id);
        m_messageModel->removeFromRow(lastRow);
    }
    if (m_messageModel->rowCount() > 0) {
        int64_t pendingUserId = 0;
        for (int i = m_messageModel->rowCount() - 1; i >= 0; --i) {
            const auto rec = m_messageModel->recordAt(i);
            if (rec.role == QStringLiteral("user")) {
                pendingUserId = rec.id;
                break;
            }
        }
        recomputeContextEstimate(false);
        startLlmTurn(pendingUserId);
    }
}

void AppController::editAndResend(qint64 messageId, const QString& newText)
{
    if (m_isGenerating || m_isCompacting) return;
    clearAgentPauseState();
    const int row = m_messageModel->findRowById(messageId);
    if (row < 0) return;
    MessageRecord rec = m_messageModel->recordAt(row);
    rec.content = newText.trimmed();
    m_db->updateMessage(rec);
    m_db->deleteMessagesAfter(m_currentChatId, messageId);
    m_messageModel->updateMessageRecord(row, rec);
    m_messageModel->removeFromRow(row + 1);
    if (m_compactedBeforeMessageId >= messageId) {
        m_compactedBeforeMessageId = 0;
        m_compactionSummary.clear();
        m_db->updateChatCompaction(m_currentChatId, 0, QString(), m_compactionCount);
        emit compactionStateChanged();
    }
    m_serverBaseContextTokens = 0;
    m_unmeasuredDeltaTokens = 0;
    m_lastPromptTokens = 0;
    m_lastCompletionTokens = 0;
    m_activeTurnConversation = QJsonArray();
    recomputeContextEstimate(true);
    startLlmTurn(rec.role == QStringLiteral("user") ? rec.id : 0);
}

int AppController::estimateAttachmentListTokens(const QJsonArray& attachments) const
{
    int tok = 0;
    for (const auto& item : attachments) {
        const QJsonObject obj = item.toObject();
        const QString kind = obj.value(QStringLiteral("kind")).toString();
        if (kind == QStringLiteral("video")) {
            tok += 1536;
        } else if (kind == QStringLiteral("image")) {
            tok += 512;
        } else if (kind == QStringLiteral("folder")) {
            const QString path = obj.value(QStringLiteral("path")).toString();
            tok += approxTokensForChars(path.size() + 120);
        } else if (kind == QStringLiteral("file")) {
            const QString attachMode = obj.value(QStringLiteral("attachMode")).toString();
            const QString path = obj.value(QStringLiteral("path")).toString();
            if (attachMode == QStringLiteral("content")) {
                const QString content = obj.value(QStringLiteral("content")).toString();
                const qint64 chars = !content.isEmpty()
                    ? content.size()
                    : obj.value(QStringLiteral("sizeBytes")).toVariant().toLongLong();
                tok += approxTokensForChars(chars + path.size() + 80);
            } else {
                tok += approxTokensForChars(path.size() + 120);
            }
        } else {
            tok += 512;
        }
    }
    return tok;
}

int AppController::estimateFullPayloadTokens() const
{
    const int rowCount = m_messageModel->rowCount();
    if (rowCount == 0 && m_pendingAttachmentTokens == 0 && m_compactionSummary.trimmed().isEmpty()) {
        return 0;
    }

    // Estimate the EXACT next payload that will be sent to /v1/chat/completions:
    // system prompt + memories + compaction summary anchor + post-compaction messages
    // + active turn conversation (ONLY while generating or paused; NEVER double-counting m_streamingRow or old toolCallsJson!)
    QJsonArray payload = buildApiMessages(/*forTokenEstimation=*/true);
    if (m_isGenerating || m_agentPaused) {
        for (const auto& item : m_activeTurnConversation) {
            payload.append(item);
        }
    }

    const MemoryMode memMode = memoryModeFromString(m_currentMemoryMode);
    const QJsonArray tools = ToolRegistry::schemasFor(
        m_currentAgentMode,
        m_currentWebSearch,
        memMode != MemoryMode::Off,
        m_currentArtifactsEnabled || m_currentMarkdownSummaryEnabled);

    return LlmClient::estimatePayloadTokens(payload, tools) + m_pendingAttachmentTokens;
}

void AppController::calibrateFromServerUsage(int promptTokens, int completionTokens)
{
    if (promptTokens <= 0 && completionTokens <= 0) return;

    // Direct replacement (NEVER += promptTokens): prompt_tokens already represents the entire window of that request
    m_lastPromptTokens = promptTokens;
    m_lastCompletionTokens = completionTokens;
    const int total = promptTokens + completionTokens;
    m_serverBaseContextTokens = total;
    m_unmeasuredDeltaTokens = 0;
    m_streamedTurnChars = 0;
    m_turnBaseTokens = total;
    m_usedContextTokens = total + m_pendingAttachmentTokens;
    m_contextUsageIsExact = (m_pendingAttachmentTokens == 0);

    if (m_currentChatId > 0) {
        m_db->updateChatContextUsage(m_currentChatId, m_lastPromptTokens, m_lastCompletionTokens, total);
    }
    emit contextUsageChanged();
}

void AppController::recomputeContextEstimate(bool persistToDb)
{
    const int rowCount = m_messageModel->rowCount();
    if (rowCount == 0 && m_pendingAttachmentTokens == 0 && m_compactionSummary.trimmed().isEmpty()) {
        m_usedContextTokens = 0;
        m_lastPromptTokens = 0;
        m_lastCompletionTokens = 0;
        m_serverBaseContextTokens = 0;
        m_unmeasuredDeltaTokens = 0;
        m_contextUsageIsExact = false;
        if (persistToDb && m_currentChatId > 0) {
            m_db->updateChatContextUsage(m_currentChatId, 0, 0, 0);
        }
        emit contextUsageChanged();
        return;
    }

    // Scan post-compaction messages backwards for the latest exact server usage calibration
    int latestMsgServerTotal = 0;
    int latestPrompt = 0;
    int latestComp = 0;
    int unmeasuredDelta = 0;
    bool hasLaterUnmeasuredMsgs = false;

    for (int i = rowCount - 1; i >= 0; --i) {
        const auto m = m_messageModel->recordAt(i);
        if (m.role == QStringLiteral("compaction")) {
            break;
        }
        if (m_compactedBeforeMessageId > 0 && m.id <= m_compactedBeforeMessageId) {
            break;
        }
        if (m.role == QStringLiteral("assistant") && m.status == QStringLiteral("done")
            && (m.promptTokens > 0 || m.completionTokens > 0)) {
            latestMsgServerTotal = m.promptTokens + m.completionTokens;
            latestPrompt = m.promptTokens;
            latestComp = m.completionTokens;
            break;
        }
        if (m.role == QStringLiteral("user") || m.role == QStringLiteral("assistant")) {
            if (!m.content.isEmpty()
                || (!m.attachmentsJson.isEmpty() && m.attachmentsJson != QStringLiteral("[]"))) {
                hasLaterUnmeasuredMsgs = true;
                const QJsonArray att = QJsonDocument::fromJson(m.attachmentsJson.toUtf8()).array();
                unmeasuredDelta += approxTokensForChars(m.content.size())
                    + (att.isEmpty() ? 0 : estimateAttachmentListTokens(att))
                    + 12;
            }
        }
    }

    const int fullEst = estimateFullPayloadTokens();

    if (latestMsgServerTotal > 0 && !hasLaterUnmeasuredMsgs && m_pendingAttachmentTokens == 0) {
        m_usedContextTokens = latestMsgServerTotal;
        m_lastPromptTokens = latestPrompt;
        m_lastCompletionTokens = latestComp;
        m_serverBaseContextTokens = latestMsgServerTotal;
        m_unmeasuredDeltaTokens = 0;
        m_contextUsageIsExact = (latestPrompt > 0);
    } else if (latestMsgServerTotal > 0) {
        m_usedContextTokens = latestMsgServerTotal + unmeasuredDelta + m_pendingAttachmentTokens;
        m_lastPromptTokens = latestPrompt;
        m_lastCompletionTokens = latestComp;
        m_serverBaseContextTokens = latestMsgServerTotal;
        m_unmeasuredDeltaTokens = unmeasuredDelta;
        m_contextUsageIsExact = false;
    } else {
        // Fresh chat, right after compaction, or previous turn failed without server usage -> use exact active payload estimate
        m_usedContextTokens = fullEst;
        m_serverBaseContextTokens = 0;
        m_unmeasuredDeltaTokens = 0;
        m_lastPromptTokens = 0;
        m_lastCompletionTokens = 0;
        m_contextUsageIsExact = false;
    }

    if (persistToDb && m_currentChatId > 0) {
        m_db->updateChatContextUsage(m_currentChatId, m_lastPromptTokens, m_lastCompletionTokens, m_usedContextTokens);
    }
    emit contextUsageChanged();
}

void AppController::copyToClipboard(const QString& text)
{
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
    }
}

QString AppController::stripMarkdownToPlainText(const QString& markdown)
{
    if (markdown.isEmpty()) return {};
    QString text = markdown;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    // Unwrap fenced code blocks keeping their inner code clean
    static const QRegularExpression fencedRe(QStringLiteral("```[A-Za-z0-9_+.#-]*[ \\t]*\\n([\\s\\S]*?)```"));
    text.replace(fencedRe, QStringLiteral("\\1"));
    static const QRegularExpression imgRe(QStringLiteral("!\\[([^\\]]*)\\]\\([^)]*\\)"));
    text.replace(imgRe, QStringLiteral("\\1"));
    static const QRegularExpression linkRe(QStringLiteral("\\[([^\\]]+)\\]\\(([^)]*)\\)"));
    text.replace(linkRe, QStringLiteral("\\1 (\\2)"));
    static const QRegularExpression inlineCodeRe(QStringLiteral("`([^`]+)`"));
    text.replace(inlineCodeRe, QStringLiteral("\\1"));
    static const QRegularExpression headingRe(QStringLiteral("(?m)^[ \\t]*#{1,6}[ \\t]+"));
    text.replace(headingRe, QString());
    static const QRegularExpression quoteRe(QStringLiteral("(?m)^[ \\t]*>[ \\t]?"));
    text.replace(quoteRe, QString());
    static const QRegularExpression boldItalicRe(QStringLiteral("(\\*\\*\\*|___|\\*\\*|__|~~)"));
    text.replace(boldItalicRe, QString());
    static const QRegularExpression italicStarRe(QStringLiteral("(^|[\\s(])\\*([^\\s*][^*]*?)\\*(?=[\\s.,;:!?)]|$)"));
    text.replace(italicStarRe, QStringLiteral("\\1\\2"));
    return text.trimmed();
}

QString AppController::markdownToRichHtml(const QString& markdown)
{
    QTextDocument doc;
    doc.setMarkdown(markdown);
    return doc.toHtml();
}

void AppController::copyPlainTextToClipboard(const QString& markdown)
{
    const QString plain = stripMarkdownToPlainText(markdown);
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(plain);
    }
    setStatusNotice(QStringLiteral("Texto simples copiado"));
}

void AppController::copyRichHtmlToClipboard(const QString& markdown)
{
    if (auto* cb = QGuiApplication::clipboard()) {
        auto* mime = new QMimeData();
        mime->setHtml(markdownToRichHtml(markdown));
        mime->setText(stripMarkdownToPlainText(markdown));
        cb->setMimeData(mime);
    }
    setStatusNotice(QStringLiteral("Copiado com formatação rica (HTML)"));
}

qint64 AppController::branchChatFromMessage(qint64 messageId)
{
    if (!m_db || m_currentChatId <= 0 || messageId <= 0) return 0;
    if (m_speech) QMetaObject::invokeMethod(m_speech, "stop");
    if (m_isGenerating || m_isCompacting) stopGeneration();

    const int64_t newChatId = m_db->branchChatFromMessage(m_currentChatId, messageId);
    if (newChatId <= 0) {
        m_lastError = m_db->lastError().isEmpty()
            ? QStringLiteral("Não foi possível ramificar a conversa.")
            : m_db->lastError();
        emit errorChanged();
        return 0;
    }

    loadChatsForContext();
    selectChat(newChatId);
    setStatusNotice(QStringLiteral("Conversa ramificada"));
    return newChatId;
}

static QString messageExportMarkdown(const MessageRecord& msg)
{
    QString out = msg.content.trimmed();
    if (!out.isEmpty()) return out;
    // Fallback: assemble chronological text segments separated by \n\n
    const auto arr = QJsonDocument::fromJson(msg.segmentsJson.toUtf8()).array();
    QStringList parts;
    for (const auto& v : arr) {
        const auto obj = v.toObject();
        if (obj.value(QStringLiteral("type")).toString() == QStringLiteral("text")) {
            const QString t = obj.value(QStringLiteral("text")).toString().trimmed();
            if (!t.isEmpty()) parts.append(t);
        }
    }
    return parts.join(QStringLiteral("\n\n"));
}

static QString exportFilterForFormat(const QString& fmt)
{
    if (fmt == QStringLiteral("pdf")) return QStringLiteral("Documento PDF (*.pdf);;Todos os arquivos (*)");
    if (fmt == QStringLiteral("docx")) return QStringLiteral("Documento Word (*.docx);;Todos os arquivos (*)");
    if (fmt == QStringLiteral("html")) return QStringLiteral("Documento HTML (*.html);;Todos os arquivos (*)");
    if (fmt == QStringLiteral("txt")) return QStringLiteral("Texto puro (*.txt);;Todos os arquivos (*)");
    return QStringLiteral("Markdown (*.md);;Todos os arquivos (*)");
}

QString AppController::exportMessageToPath(qint64 messageId, const QString& format, const QString& destPath)
{
    if (!m_db || m_currentChatId <= 0 || messageId <= 0) return {};
    const int row = m_messageModel ? m_messageModel->findRowById(messageId) : -1;
    MessageRecord msg;
    if (row >= 0) {
        msg = m_messageModel->recordAt(row);
    } else {
        const auto all = m_db->listMessages(m_currentChatId);
        bool found = false;
        for (const auto& m : all) {
            if (m.id == messageId) {
                msg = m;
                found = true;
                break;
            }
        }
        if (!found) return {};
    }

    const QString fmt = format.trimmed().toLower();
    const QString md = messageExportMarkdown(msg);
    if (md.isEmpty()) {
        m_lastError = QStringLiteral("Mensagem vazia para exportação.");
        emit errorChanged();
        return {};
    }

    const QString title = m_currentChatTitle.trimmed().isEmpty()
        ? QStringLiteral("DFDX047 — Resposta")
        : m_currentChatTitle.trimmed();

    QString contentToWrite = md;
    QString sourceKind = QStringLiteral("markdown");
    if (fmt == QStringLiteral("txt")) {
        contentToWrite = stripMarkdownToPlainText(md);
        sourceKind = QStringLiteral("text");
    }

    FileExporter exporter(m_settings);
    const ExportResult res = exporter.exportToPath(destPath, fmt, contentToWrite, title, sourceKind);
    if (!res.ok) {
        m_lastError = res.message.isEmpty()
            ? QStringLiteral("Falha ao exportar documento .%1").arg(fmt)
            : res.message;
        emit errorChanged();
        return {};
    }

    m_lastExportedFilePath = res.filePath;
    emit lastExportedChanged();
    setStatusNotice(QStringLiteral("Exportado: %1 (%2)").arg(res.fileName, res.sizeText), 8000);
    return res.filePath;
}

QString AppController::exportMessageToDocument(qint64 messageId, const QString& format)
{
    const QString fmt = format.trimmed().toLower();
    const QString baseExports = m_settings ? m_settings->exportsDir() : QDir::homePath();
    QDir().mkpath(baseExports);
    const QString safeName = FileExporter::sanitizeFilename(
        m_currentChatTitle.trimmed().isEmpty() ? QStringLiteral("resposta_dfdx047") : m_currentChatTitle,
        fmt);
    const QString suggested = baseExports + QLatin1Char('/') + safeName;

    QString chosen;
    if (auto* dlg = qobject_cast<NativeFileDialog*>(m_nativeDialog)) {
        chosen = dlg->saveFileAs(QStringLiteral("Exportar resposta (.%1)").arg(fmt),
                                 suggested,
                                 exportFilterForFormat(fmt));
    } else {
        NativeFileDialog fallbackDlg;
        chosen = fallbackDlg.saveFileAs(QStringLiteral("Exportar resposta (.%1)").arg(fmt),
                                        suggested,
                                        exportFilterForFormat(fmt));
    }
    if (chosen.isEmpty()) return {};
    if (!chosen.endsWith(QLatin1Char('.') + fmt, Qt::CaseInsensitive)) {
        chosen += QLatin1Char('.') + fmt;
    }
    return exportMessageToPath(messageId, fmt, chosen);
}

QString AppController::exportShareableCardHtml(qint64 messageId, const QString& explicitDestPath)
{
    if (!m_db || m_currentChatId <= 0 || messageId <= 0) return {};
    const int row = m_messageModel ? m_messageModel->findRowById(messageId) : -1;
    MessageRecord msg;
    if (row >= 0) {
        msg = m_messageModel->recordAt(row);
    } else {
        const auto all = m_db->listMessages(m_currentChatId);
        bool found = false;
        for (const auto& m : all) {
            if (m.id == messageId) {
                msg = m;
                found = true;
                break;
            }
        }
        if (!found) return {};
    }

    const QString md = messageExportMarkdown(msg);
    if (md.isEmpty()) return {};

    const QString title = m_currentChatTitle.trimmed().isEmpty()
        ? QStringLiteral("DFDX047 — Resposta")
        : m_currentChatTitle.trimmed();
    const QString sub = QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm"));
    const QString cardHtml = FileExporter::buildStyledHtmlDocument(title, md, /*shareableCard=*/true, sub);

    QString destPath = explicitDestPath.trimmed();
    if (destPath.isEmpty()) {
        const QString baseExports = (m_settings ? m_settings->exportsDir() : QDir::homePath()) + QStringLiteral("/compartilhar");
        QDir().mkpath(baseExports);
        const QString safeName = FileExporter::sanitizeFilename(
            title + QStringLiteral("_cartao_") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")),
            QStringLiteral("html"));
        destPath = baseExports + QLatin1Char('/') + safeName;
    }

    FileExporter exporter(m_settings);
    const ExportResult res = exporter.exportToPath(destPath, QStringLiteral("html"), cardHtml, title, QStringLiteral("html"));
    if (!res.ok) {
        m_lastError = res.message;
        emit errorChanged();
        return {};
    }

    m_lastExportedFilePath = res.filePath;
    emit lastExportedChanged();
    copyToClipboard(res.filePath);
    if (explicitDestPath.trimmed().isEmpty() && m_platform) {
        m_platform->openExternalUrl(QUrl::fromLocalFile(QFileInfo(res.filePath).absolutePath()));
    }
    setStatusNotice(QStringLiteral("Cartão HTML salvo e caminho copiado: %1").arg(res.fileName), 8000);
    return res.filePath;
}

QString AppController::exportConversationUntilMessage(qint64 messageId, const QString& format, const QString& explicitDestPath)
{
    if (!m_db || m_currentChatId <= 0 || messageId <= 0) return {};
    const auto all = m_db->listMessages(m_currentChatId);
    int cutoff = -1;
    for (int i = 0; i < all.size(); ++i) {
        if (all[i].id == messageId) {
            cutoff = i;
            break;
        }
    }
    if (cutoff < 0) return {};

    const QString fmt = (format.trimmed().toLower() == QStringLiteral("html"))
        ? QStringLiteral("html")
        : QStringLiteral("md");
    const QString title = m_currentChatTitle.trimmed().isEmpty()
        ? QStringLiteral("Conversa DFDX047")
        : m_currentChatTitle.trimmed();

    QStringList sections;
    sections.append(QStringLiteral("# %1").arg(title));
    for (int i = 0; i <= cutoff; ++i) {
        const auto& m = all[i];
        if (m.role == QStringLiteral("compaction")) continue;
        const QString who = (m.role == QStringLiteral("user")) ? QStringLiteral("Você") : QStringLiteral("DFDX047");
        const QString body = messageExportMarkdown(m);
        if (body.isEmpty()) continue;
        sections.append(QStringLiteral("## %1\n\n%2").arg(who, body));
    }
    const QString combinedMd = sections.join(QStringLiteral("\n\n---\n\n"));

    QString destPath = explicitDestPath.trimmed();
    if (destPath.isEmpty()) {
        const QString baseExports = m_settings ? m_settings->exportsDir() : QDir::homePath();
        QDir().mkpath(baseExports);
        const QString safeName = FileExporter::sanitizeFilename(title + QStringLiteral("_conversa"), fmt);
        const QString suggested = baseExports + QLatin1Char('/') + safeName;
        if (auto* dlg = qobject_cast<NativeFileDialog*>(m_nativeDialog)) {
            destPath = dlg->saveFileAs(QStringLiteral("Exportar conversa até aqui (.%1)").arg(fmt),
                                       suggested,
                                       exportFilterForFormat(fmt));
        } else {
            NativeFileDialog fallbackDlg;
            destPath = fallbackDlg.saveFileAs(QStringLiteral("Exportar conversa até aqui (.%1)").arg(fmt),
                                              suggested,
                                              exportFilterForFormat(fmt));
        }
        if (destPath.isEmpty()) return {};
        if (!destPath.endsWith(QLatin1Char('.') + fmt, Qt::CaseInsensitive)) {
            destPath += QLatin1Char('.') + fmt;
        }
    }

    FileExporter exporter(m_settings);
    const QString outPayload = (fmt == QStringLiteral("html"))
        ? FileExporter::buildStyledHtmlDocument(title, combinedMd, true, QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm")))
        : combinedMd;
    const ExportResult res = exporter.exportToPath(destPath, fmt, outPayload, title, fmt == QStringLiteral("html") ? QStringLiteral("html") : QStringLiteral("markdown"));
    if (!res.ok) {
        m_lastError = res.message;
        emit errorChanged();
        return {};
    }

    m_lastExportedFilePath = res.filePath;
    emit lastExportedChanged();
    setStatusNotice(QStringLiteral("Conversa exportada: %1 (%2)").arg(res.fileName, res.sizeText), 8000);
    return res.filePath;
}

void AppController::openLastExportedFile()
{
    if (m_lastExportedFilePath.isEmpty() || !m_platform) return;
    m_platform->openExternalUrl(QUrl::fromLocalFile(m_lastExportedFilePath));
}

void AppController::openLastExportedFolder()
{
    if (m_lastExportedFilePath.isEmpty() || !m_platform) return;
    m_platform->openExternalUrl(QUrl::fromLocalFile(QFileInfo(m_lastExportedFilePath).absolutePath()));
}

void AppController::clearLastExportedFile()
{
    if (!m_lastExportedFilePath.isEmpty()) {
        m_lastExportedFilePath.clear();
        emit lastExportedChanged();
    }
}

void AppController::openUrl(const QString& url)
{
    m_platform->openExternalUrl(QUrl::fromUserInput(url));
}

void AppController::clearError()
{
    if (!m_lastError.isEmpty()) {
        m_lastError.clear();
        emit errorChanged();
    }
}

} // namespace dfdx

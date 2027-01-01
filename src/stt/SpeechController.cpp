// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "stt/SpeechController.h"

#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>

namespace dfdx {

namespace {

QString friendlyLanguageName(const QString& raw)
{
    const QString lang = raw.trimmed().toLower();
    if (lang.isEmpty()) return QString();
    if (lang == QStringLiteral("py") || lang == QStringLiteral("python")) return QStringLiteral("Python");
    if (lang == QStringLiteral("cpp") || lang == QStringLiteral("c++") || lang == QStringLiteral("cxx")) return QStringLiteral("C++");
    if (lang == QStringLiteral("c")) return QStringLiteral("C");
    if (lang == QStringLiteral("js") || lang == QStringLiteral("javascript")) return QStringLiteral("JavaScript");
    if (lang == QStringLiteral("ts") || lang == QStringLiteral("typescript")) return QStringLiteral("TypeScript");
    if (lang == QStringLiteral("sh") || lang == QStringLiteral("bash") || lang == QStringLiteral("zsh") || lang == QStringLiteral("shell")) return QStringLiteral("shell");
    if (lang == QStringLiteral("qml")) return QStringLiteral("QML");
    if (lang == QStringLiteral("sql")) return QStringLiteral("SQL");
    if (lang == QStringLiteral("json")) return QStringLiteral("JSON");
    if (lang == QStringLiteral("yaml") || lang == QStringLiteral("yml")) return QStringLiteral("YAML");
    if (lang == QStringLiteral("html")) return QStringLiteral("HTML");
    if (lang == QStringLiteral("css")) return QStringLiteral("CSS");
    if (lang == QStringLiteral("rust") || lang == QStringLiteral("rs")) return QStringLiteral("Rust");
    if (lang == QStringLiteral("go") || lang == QStringLiteral("golang")) return QStringLiteral("Go");
    if (lang == QStringLiteral("kotlin") || lang == QStringLiteral("kt")) return QStringLiteral("Kotlin");
    if (lang == QStringLiteral("java")) return QStringLiteral("Java");
    if (lang == QStringLiteral("cmake")) return QStringLiteral("CMake");
    return raw.trimmed();
}

} // namespace

SpeechController::SpeechController(AppSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    m_backendName = resolveBackend().name;
}

SpeechController::~SpeechController()
{
    stop();
}

void SpeechController::setCustomTestCommand(const QString& program, const QStringList& args)
{
    m_hasCustomTestCmd = !program.isEmpty();
    m_customTestProgram = program;
    m_customTestArgs = args;
    m_backendName = m_hasCustomTestCmd ? QStringLiteral("custom-test") : resolveBackend().name;
    emit stateChanged();
}

qint64 SpeechController::activeProcessPid() const
{
    if (m_playerProc && m_playerProc->state() != QProcess::NotRunning) {
        return m_playerProc->processId();
    }
    if (m_synthProc && m_synthProc->state() != QProcess::NotRunning) {
        return m_synthProc->processId();
    }
    return 0;
}

QString SpeechController::cleanMarkdownForSpeech(const QString& markdown)
{
    if (markdown.trimmed().isEmpty()) return {};

    QString text = markdown;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));

    // 1) Replace fenced code blocks ```lang ... ``` with a natural summary
    static const QRegularExpression fencedCodeRe(
        QStringLiteral("```([A-Za-z0-9_+.#-]*)[ \\t]*\\n([\\s\\S]*?)```"));
    QString out;
    int lastPos = 0;
    auto it = fencedCodeRe.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        out += text.mid(lastPos, m.capturedStart() - lastPos);
        const QString lang = friendlyLanguageName(m.captured(1));
        if (!lang.isEmpty()) {
            out += QStringLiteral("\nBloco de código em %1 omitido.\n").arg(lang);
        } else {
            out += QStringLiteral("\nBloco de código omitido.\n");
        }
        lastPos = m.capturedEnd();
    }
    out += text.mid(lastPos);
    text = out;

    // 2) Summarize markdown tables (3+ consecutive pipe rows) so TTS doesn't read raw pipes
    const QStringList lines = text.split(QLatin1Char('\n'));
    QStringList filteredLines;
    filteredLines.reserve(lines.size());
    int i = 0;
    while (i < lines.size()) {
        const QString trimmed = lines[i].trimmed();
        const bool isTableLine = trimmed.contains(QLatin1Char('|'))
            && (trimmed.startsWith(QLatin1Char('|')) || trimmed.endsWith(QLatin1Char('|'))
                || trimmed.count(QLatin1Char('|')) >= 2);
        if (isTableLine) {
            int j = i;
            while (j < lines.size()) {
                const QString t = lines[j].trimmed();
                if (t.contains(QLatin1Char('|')) && (t.startsWith(QLatin1Char('|')) || t.endsWith(QLatin1Char('|')) || t.count(QLatin1Char('|')) >= 2)) {
                    ++j;
                } else {
                    break;
                }
            }
            if (j - i >= 3) {
                filteredLines.append(QStringLiteral("Tabela omitida."));
                i = j;
                continue;
            }
        }
        filteredLines.append(lines[i]);
        ++i;
    }
    text = filteredLines.join(QLatin1Char('\n'));

    // 3) Images ![alt](url) -> alt ; Links [label](url) -> label
    static const QRegularExpression imgRe(QStringLiteral("!\\[([^\\]]*)\\]\\([^)]*\\)"));
    text.replace(imgRe, QStringLiteral("\\1"));
    static const QRegularExpression linkRe(QStringLiteral("\\[([^\\]]+)\\]\\([^)]*\\)"));
    text.replace(linkRe, QStringLiteral("\\1"));

    // 4) Inline code `foo` -> foo
    static const QRegularExpression inlineCodeRe(QStringLiteral("`([^`]+)`"));
    text.replace(inlineCodeRe, QStringLiteral("\\1"));

    // 5) Headings, blockquotes, horizontal rules, bullet markers
    static const QRegularExpression hrRe(QStringLiteral("(?m)^[ \\t]*([-*_]){3,}[ \\t]*$"));
    text.replace(hrRe, QString());
    static const QRegularExpression headingRe(QStringLiteral("(?m)^[ \\t]*#{1,6}[ \\t]+"));
    text.replace(headingRe, QString());
    static const QRegularExpression quoteRe(QStringLiteral("(?m)^[ \\t]*>[ \\t]?"));
    text.replace(quoteRe, QString());
    static const QRegularExpression bulletRe(QStringLiteral("(?m)^[ \\t]*[-*+][ \\t]+"));
    text.replace(bulletRe, QString());

    // 6) Bold / italic / strikethrough markers & stray HTML tags
    static const QRegularExpression boldItalicRe(QStringLiteral("(\\*\\*\\*|___|\\*\\*|__|~~)"));
    text.replace(boldItalicRe, QString());
    static const QRegularExpression italicStarRe(QStringLiteral("(^|[\\s(])\\*([^\\s*][^*]*?)\\*(?=[\\s.,;:!?)]|$)"));
    text.replace(italicStarRe, QStringLiteral("\\1\\2"));
    static const QRegularExpression htmlTagRe(QStringLiteral("<[^>]+>"));
    text.replace(htmlTagRe, QString());

    // 7) Collapse excessive whitespace while preserving sentence cadence across paragraphs
    static const QRegularExpression multiNewlineRe(QStringLiteral("\\n{2,}"));
    text.replace(multiNewlineRe, QStringLiteral(". "));
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    static const QRegularExpression multiSpaceRe(QStringLiteral("[ \\t]{2,}"));
    text.replace(multiSpaceRe, QStringLiteral(" "));
    static const QRegularExpression dupPeriodRe(QStringLiteral("\\.\\s*\\."));
    text.replace(dupPeriodRe, QStringLiteral("."));

    return text.trimmed();
}

QString SpeechController::resolvePiperBinary() const
{
    if (m_settings) {
        const QString venvPiper = m_settings->baseDir() + QStringLiteral("/.venv/bin/piper");
        if (QFileInfo::exists(venvPiper) && QFileInfo(venvPiper).isExecutable()) {
            return venvPiper;
        }
        const QString localPiper = m_settings->modelsDir() + QStringLiteral("/tts/piper/piper");
        if (QFileInfo::exists(localPiper) && QFileInfo(localPiper).isExecutable()) {
            return localPiper;
        }
    }
    const QString sysPiper = QStandardPaths::findExecutable(QStringLiteral("piper"));
    if (!sysPiper.isEmpty()) return sysPiper;
    return QStandardPaths::findExecutable(QStringLiteral("piper-tts"));
}

QString SpeechController::resolvePiperVoiceModel() const
{
    if (!m_settings) return {};
    const QString ttsDir = m_settings->modelsDir() + QStringLiteral("/tts");
    const QString preferred = ttsDir + QStringLiteral("/pt_BR-faber-medium.onnx");
    if (QFileInfo::exists(preferred)) return preferred;

    QDir dir(ttsDir);
    if (dir.exists()) {
        const QStringList onnxFiles = dir.entryList({QStringLiteral("*.onnx")}, QDir::Files, QDir::Name);
        if (!onnxFiles.isEmpty()) {
            return dir.filePath(onnxFiles.first());
        }
    }
    return {};
}

QString SpeechController::resolveAudioPlayer(QStringList& argsOut) const
{
    argsOut.clear();
    const QString pwPlay = QStandardPaths::findExecutable(QStringLiteral("pw-play"));
    if (!pwPlay.isEmpty()) {
        argsOut = {QStringLiteral("-")};
        return pwPlay;
    }
    const QString aplay = QStandardPaths::findExecutable(QStringLiteral("aplay"));
    if (!aplay.isEmpty()) {
        argsOut = {QStringLiteral("-q"), QStringLiteral("-")};
        return aplay;
    }
    const QString paplay = QStandardPaths::findExecutable(QStringLiteral("paplay"));
    if (!paplay.isEmpty()) {
        argsOut = {};
        return paplay;
    }
    return {};
}

SpeechController::BackendSpec SpeechController::resolveBackend() const
{
    BackendSpec spec;
    if (m_hasCustomTestCmd) {
        spec.name = QStringLiteral("custom-test");
        spec.synthExe = m_customTestProgram;
        spec.synthArgs = m_customTestArgs;
        return spec;
    }

#ifdef Q_OS_MACOS
    const QString sayExe = QStandardPaths::findExecutable(QStringLiteral("say"));
    if (!sayExe.isEmpty()) {
        spec.name = QStringLiteral("macOS say (PT-BR)");
        spec.synthExe = sayExe;
        // Prefer Luciana PT-BR when installed; macOS falls back cleanly if unavailable
        QProcess probe;
        probe.start(sayExe, {QStringLiteral("-v"), QStringLiteral("?")});
        bool hasLuciana = false;
        if (probe.waitForFinished(1500)) {
            const QString list = QString::fromUtf8(probe.readAllStandardOutput());
            hasLuciana = list.contains(QStringLiteral("Luciana"), Qt::CaseInsensitive);
        }
        if (hasLuciana) {
            spec.synthArgs = {QStringLiteral("-v"), QStringLiteral("Luciana")};
        }
        return spec;
    }
#else
    const QString piperExe = resolvePiperBinary();
    const QString voiceModel = resolvePiperVoiceModel();
    QStringList playerArgs;
    const QString playerExe = resolveAudioPlayer(playerArgs);
    if (!piperExe.isEmpty() && !voiceModel.isEmpty() && !playerExe.isEmpty()) {
        spec.name = QStringLiteral("Piper TTS CPU (PT-BR)");
        spec.usePipe = true;
        spec.synthExe = piperExe;
        spec.synthArgs = {
            QStringLiteral("-m"), voiceModel,
            QStringLiteral("-f"), QStringLiteral("-")
        };
        spec.playerExe = playerExe;
        spec.playerArgs = playerArgs;
        return spec;
    }

    const QString espeakExe = QStandardPaths::findExecutable(QStringLiteral("espeak-ng"));
    if (!espeakExe.isEmpty()) {
        spec.name = QStringLiteral("espeak-ng (PT-BR)");
        spec.synthExe = espeakExe;
        spec.synthArgs = {QStringLiteral("-v"), QStringLiteral("pt-br")};
        return spec;
    }

    const QString spdExe = QStandardPaths::findExecutable(QStringLiteral("spd-say"));
    if (!spdExe.isEmpty()) {
        spec.name = QStringLiteral("spd-say (PT-BR)");
        spec.synthExe = spdExe;
        spec.synthArgs = {QStringLiteral("-w"), QStringLiteral("-l"), QStringLiteral("pt-BR")};
        return spec;
    }
#endif

    spec.name = QStringLiteral("indisponível");
    return spec;
}

void SpeechController::toggleSpeak(qint64 messageId, const QString& markdownText)
{
    if (m_speaking && m_activeMessageId == messageId) {
        stop();
        return;
    }
    speak(messageId, markdownText);
}

void SpeechController::speak(qint64 messageId, const QString& markdownText)
{
    stop();

    const QString spoken = cleanMarkdownForSpeech(markdownText);
    if (spoken.isEmpty()) {
        m_lastError = QStringLiteral("Nada legível para reproduzir nesta mensagem.");
        emit stateChanged();
        return;
    }

    const BackendSpec spec = resolveBackend();
    m_backendName = spec.name;
    if (spec.synthExe.isEmpty()) {
        m_lastError = QStringLiteral("Nenhum motor TTS offline encontrado (Piper, espeak-ng ou say).");
        emit stateChanged();
        return;
    }

    m_lastError.clear();
    const uint64_t gen = ++m_generation;

    // Guarantee 0 MiB VRAM / CPU-only execution for Piper/ONNX
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("CUDA_VISIBLE_DEVICES"), QString());
    env.insert(QStringLiteral("ORT_DISABLE_ALL_GPU"), QStringLiteral("1"));

    m_synthProc = new QProcess(this);
    m_synthProc->setProcessEnvironment(env);

    if (spec.usePipe) {
        m_playerProc = new QProcess(this);
        m_playerProc->setProcessEnvironment(env);
        m_synthProc->setStandardOutputProcess(m_playerProc);

        connect(m_playerProc, &QProcess::finished, this, [this, gen](int, QProcess::ExitStatus) {
            handleFinished(gen);
        });
        connect(m_playerProc, &QProcess::errorOccurred, this, [this, gen](QProcess::ProcessError) {
            if (gen != m_generation) return;
            m_lastError = QStringLiteral("Falha no reprodutor de áudio (%1).").arg(m_playerProc ? m_playerProc->errorString() : QString());
            handleFinished(gen);
        });
        connect(m_synthProc, &QProcess::errorOccurred, this, [this, gen](QProcess::ProcessError) {
            if (gen != m_generation) return;
            m_lastError = QStringLiteral("Falha ao iniciar Piper TTS (%1).").arg(m_synthProc ? m_synthProc->errorString() : QString());
            handleFinished(gen);
        });

        m_playerProc->start(spec.playerExe, spec.playerArgs);
        m_synthProc->start(spec.synthExe, spec.synthArgs);
        if (!m_synthProc->waitForStarted(3000) || !m_playerProc->waitForStarted(3000)) {
            m_lastError = QStringLiteral("Não foi possível iniciar Piper TTS ou o reprodutor de áudio.");
            stop();
            return;
        }
        m_synthProc->write(spoken.toUtf8());
        m_synthProc->write("\n");
        m_synthProc->closeWriteChannel();
    } else {
        QStringList args = spec.synthArgs;
        bool passViaStdin = true;
        if (!m_hasCustomTestCmd) {
#ifdef Q_OS_MACOS
            args.append(spoken);
            passViaStdin = false;
#else
            if (spec.synthExe.endsWith(QStringLiteral("spd-say"))) {
                args.append(spoken);
                passViaStdin = false;
            }
#endif
        }

        connect(m_synthProc, &QProcess::finished, this, [this, gen](int, QProcess::ExitStatus) {
            handleFinished(gen);
        });
        connect(m_synthProc, &QProcess::errorOccurred, this, [this, gen](QProcess::ProcessError) {
            if (gen != m_generation) return;
            m_lastError = QStringLiteral("Falha no motor TTS (%1).").arg(m_synthProc ? m_synthProc->errorString() : QString());
            handleFinished(gen);
        });

        m_synthProc->start(spec.synthExe, args);
        if (!m_synthProc->waitForStarted(3000)) {
            m_lastError = QStringLiteral("Não foi possível iniciar o motor TTS (%1).").arg(spec.synthExe);
            stop();
            return;
        }
        if (passViaStdin) {
            m_synthProc->write(spoken.toUtf8());
            m_synthProc->write("\n");
            m_synthProc->closeWriteChannel();
        }
    }

    m_speaking = true;
    m_activeMessageId = messageId;
    emit stateChanged();
}

void SpeechController::terminateProcessCleanly(QProcess*& proc)
{
    if (!proc) return;
    QProcess* p = proc;
    proc = nullptr;
    p->disconnect(this);
    if (p->state() != QProcess::NotRunning) {
        p->terminate();
        if (!p->waitForFinished(300)) {
            p->kill();
            p->waitForFinished(500);
        }
    }
    p->deleteLater();
}

void SpeechController::handleFinished(uint64_t gen)
{
    if (gen != m_generation) return;
    terminateProcessCleanly(m_synthProc);
    terminateProcessCleanly(m_playerProc);
    const bool changed = m_speaking || m_activeMessageId != 0;
    m_speaking = false;
    m_activeMessageId = 0;
    if (changed || !m_lastError.isEmpty()) {
        emit stateChanged();
    }
}

void SpeechController::stop()
{
    ++m_generation;
    terminateProcessCleanly(m_playerProc);
    terminateProcessCleanly(m_synthProc);
    if (m_speaking || m_activeMessageId != 0) {
        m_speaking = false;
        m_activeMessageId = 0;
        emit stateChanged();
    }
}

} // namespace dfdx

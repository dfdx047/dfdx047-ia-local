// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "agent/AgentRunner.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMetaObject>
#include <QProcess>
#include <QSaveFile>
#include <QThreadPool>
#include <QTimer>

#ifdef Q_OS_UNIX
#include <csignal>
#include <unistd.h>
#endif

namespace dfdx {

namespace {
// Upper bound on raw bytes accumulated in RAM from a single subprocess stdout/stderr stream.
// Keeping head + tail avoids OOM even if a runaway command emits hundreds of MiB.
constexpr int MaxRawHeadBytes = 64 * 1024;
constexpr int MaxRawTailBytes = 32 * 1024;

struct BoundedStreamCapture {
    QByteArray head;
    QByteArray tail;
    qint64 totalBytes = 0;
    qint64 droppedBytes = 0;
    bool overflowed = false;

    void append(const QByteArray& chunk)
    {
        if (chunk.isEmpty()) return;
        totalBytes += chunk.size();

        if (!overflowed) {
            if (head.size() + chunk.size() <= MaxRawHeadBytes) {
                head.append(chunk);
                return;
            }
            const int takeHead = qMax(0, MaxRawHeadBytes - head.size());
            if (takeHead > 0) {
                head.append(chunk.left(takeHead));
            }
            const QByteArray rem = chunk.mid(takeHead);
            overflowed = true;
            appendTail(rem);
        } else {
            appendTail(chunk);
        }
    }

    void appendTail(const QByteArray& chunk)
    {
        if (chunk.size() >= MaxRawTailBytes) {
            droppedBytes += tail.size() + (chunk.size() - MaxRawTailBytes);
            tail = chunk.right(MaxRawTailBytes);
            return;
        }
        tail.append(chunk);
        if (tail.size() > MaxRawTailBytes) {
            const int drop = tail.size() - MaxRawTailBytes;
            tail.remove(0, drop);
            droppedBytes += drop;
        }
    }

    QString finalize(int maxOutputBytes) const
    {
        if (!overflowed) {
            return ToolRegistry::truncateToolOutput(QString::fromUtf8(head), maxOutputBytes);
        }
        const QString merged = QString::fromUtf8(head)
            + QStringLiteral("\n\n[... %1 KiB de saída intermediária descartados durante captura em tempo real ...]\n\n")
                  .arg(static_cast<double>(droppedBytes) / 1024.0, 0, 'f', 1)
            + QString::fromUtf8(tail);
        return ToolRegistry::truncateToolOutput(merged, maxOutputBytes);
    }
};

QString readTextIfExists(const QString& path, bool* existedOut = nullptr)
{
    const QFileInfo fi(path);
    const bool exists = fi.exists() && fi.isFile();
    if (existedOut) *existedOut = exists;
    if (!exists || fi.size() > 2 * 1024 * 1024) return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(f.readAll());
}

void signalProcessGroup(qint64 pid, int sig)
{
#ifdef Q_OS_UNIX
    if (pid > 0) {
        // Negative PID sends signal to the entire process group (PGID == pid from setsid())
        ::kill(-static_cast<pid_t>(pid), sig);
        ::kill(static_cast<pid_t>(pid), sig);
    }
#else
    Q_UNUSED(pid);
    Q_UNUSED(sig);
#endif
}

} // namespace

AgentRunner::AgentRunner(MemoryManager* memory,
                         WebTools* web,
                         ArtifactManager* artifacts,
                         ActivityTracker* activity,
                         QObject* parent)
    : QObject(parent)
    , m_memory(memory)
    , m_web(web)
    , m_artifacts(artifacts)
    , m_activity(activity)
{
}

AgentRunner::~AgentRunner()
{
    m_aborted.store(true, std::memory_order_release);
    ++m_generation;
    killActiveProcessAsync(true);
}

qint64 AgentRunner::activeProcessPid() const
{
    if (m_activeProcess && m_activeProcess->state() != QProcess::NotRunning) {
        const qint64 p = m_activeProcess->processId();
        return p > 0 ? p : m_activeProcessPid;
    }
    return m_activeProcessPid;
}

void AgentRunner::killActiveProcessAsync(bool immediateKill)
{
    QProcess* proc = m_activeProcess.data();
    const qint64 pid = (proc && proc->processId() > 0) ? proc->processId() : m_activeProcessPid;
    m_activeProcess.clear();
    m_activeProcessPid = 0;

    if (!proc && pid <= 0) {
        return;
    }

    if (proc) {
        // Disconnect all callbacks to AgentRunner immediately so abort never triggers tool completion
        QObject::disconnect(proc, nullptr, this, nullptr);
    }

    if (immediateKill) {
#ifdef Q_OS_UNIX
        if (pid > 0) {
            signalProcessGroup(pid, SIGTERM);
            signalProcessGroup(pid, SIGKILL);
        }
#endif
        if (proc) {
            if (proc->state() != QProcess::NotRunning) {
                proc->kill();
            }
            proc->deleteLater();
        }
        return;
    }

    // Non-blocking clean PGID termination: SIGTERM immediately, SIGKILL fallback after 1000ms.
    // Never calls waitForFinished() on the GUI thread.
#ifdef Q_OS_UNIX
    if (pid > 0) {
        signalProcessGroup(pid, SIGTERM);
    }
#endif
    if (proc) {
        // Re-parent to qApp so the process finishes cleaning up even if AgentRunner is reset/destroyed
        if (QCoreApplication::instance()) {
            proc->setParent(QCoreApplication::instance());
        }
        if (proc->state() != QProcess::NotRunning) {
            proc->terminate();
        }
        QObject::connect(proc, &QProcess::finished, proc, [proc, pid]() {
#ifdef Q_OS_UNIX
            // Also ensure any lingering children in the process group get SIGTERM
            if (pid > 0 && ::kill(-static_cast<pid_t>(pid), 0) == 0) {
                signalProcessGroup(pid, SIGTERM);
            }
#else
            Q_UNUSED(pid);
#endif
            proc->deleteLater();
        });
        QPointer<QProcess> procGuard(proc);
        QTimer::singleShot(1000, QCoreApplication::instance(), [procGuard, pid]() {
#ifdef Q_OS_UNIX
            if (pid > 0 && ::kill(-static_cast<pid_t>(pid), 0) == 0) {
                signalProcessGroup(pid, SIGKILL);
            }
#else
            Q_UNUSED(pid);
#endif
            if (procGuard) {
                if (procGuard->state() != QProcess::NotRunning) {
                    procGuard->kill();
                }
                procGuard->deleteLater();
            }
        });
    } else if (pid > 0) {
#ifdef Q_OS_UNIX
        QTimer::singleShot(1000, QCoreApplication::instance(), [pid]() {
            if (::kill(-static_cast<pid_t>(pid), 0) == 0) {
                signalProcessGroup(pid, SIGKILL);
            }
        });
#endif
    }
}

void AgentRunner::reset()
{
    m_aborted.store(true, std::memory_order_release);
    ++m_generation;
    m_busy = false;
    killActiveProcessAsync(false);
    if (m_web) {
        m_web->abortAll();
    }
    m_states.clear();
    m_sources.clear();
    m_currentIdx = -1;
    m_onUpdate = nullptr;
    m_onComplete = nullptr;
    if (m_activity) m_activity->setAgentIdle();
    emit pendingApprovalChanged(false);
}

void AgentRunner::startBatch(const QVector<ToolCallAcc>& calls,
                             const Context& ctx,
                             std::function<void(const QVector<ToolCallState>&, const QVector<QPair<QString, QString>>&)> onUpdate,
                             std::function<void(const QJsonArray&)> onBatchComplete)
{
    m_aborted.store(false, std::memory_order_release);
    ++m_generation;
    m_busy = true;
    m_ctx = ctx;
    if (m_ctx.maxOutputBytes <= 0) {
        m_ctx.maxOutputBytes = 12 * 1024;
    }
    m_states.clear();
    m_sources.clear();
    m_currentIdx = -1;
    m_onUpdate = std::move(onUpdate);
    m_onComplete = std::move(onBatchComplete);

    for (const auto& c : calls) {
        ToolCallState st;
        st.id = c.id.isEmpty() ? QStringLiteral("call_%1").arg(c.index) : c.id;
        st.name = c.name;
        st.argumentsJson = c.arguments;
        st.status = QStringLiteral("running");
        st.summary = QStringLiteral("Aguardando execução...");
        m_states.append(st);
    }

    if (m_onUpdate) m_onUpdate(m_states, m_sources);
    processNext();
}

void AgentRunner::processNext()
{
    if (m_aborted.load(std::memory_order_acquire)) return;
    ++m_currentIdx;
    if (m_currentIdx >= m_states.size()) {
        completeBatch();
        return;
    }

    ToolCallState& st = m_states[m_currentIdx];
    const QJsonObject args = QJsonDocument::fromJson(st.argumentsJson.toUtf8()).object();

    if (ToolRegistry::requiresApproval(st.name, args, m_ctx.permissionMode, m_ctx.workingDir, m_ctx.executionMode)) {
        st.status = QStringLiteral("awaiting_approval");
        st.summary = QStringLiteral("Aguardando aprovação do usuário");
        const uint64_t gen = m_generation.load(std::memory_order_acquire);
        const QString toolId = st.id;
        const QString toolName = st.name;
        const QString argsJson = st.argumentsJson;
        const QString workingDir = m_ctx.workingDir;

        if (m_activity && (toolName == QStringLiteral("write_file") || toolName == QStringLiteral("edit_file"))) {
            // Read existing file off the GUI thread so approval diff preview never stalls UI
            const QString resolvedPath = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), workingDir);
            QPointer<AgentRunner> guard(this);
            QThreadPool::globalInstance()->start([guard, gen, toolId, toolName, argsJson, args, workingDir, resolvedPath]() {
                const QString beforeContent = readTextIfExists(resolvedPath);
                QString proposedAfter;
                if (toolName == QStringLiteral("write_file")) {
                    proposedAfter = args.value(QStringLiteral("content")).toString();
                } else {
                    proposedAfter = beforeContent;
                    const QString oldText = args.value(QStringLiteral("old_text")).toString();
                    const QString newText = args.value(QStringLiteral("new_text")).toString();
                    if (!oldText.isEmpty()) proposedAfter.replace(oldText, newText);
                }
                if (!guard) return;
                QMetaObject::invokeMethod(guard.data(), [guard, gen, toolId, toolName, argsJson, workingDir, resolvedPath, beforeContent, proposedAfter]() {
                    if (!guard || guard->m_aborted.load(std::memory_order_acquire)
                        || guard->m_generation.load(std::memory_order_acquire) != gen) {
                        return;
                    }
                    if (guard->m_activity) {
                        guard->m_activity->onToolAwaitingApproval(toolId, toolName, argsJson, workingDir,
                                                                  resolvedPath, beforeContent, proposedAfter);
                    }
                    if (guard->m_onUpdate) guard->m_onUpdate(guard->m_states, guard->m_sources);
                    emit guard->pendingApprovalChanged(true);
                }, Qt::QueuedConnection);
            });
            return;
        }

        if (m_activity) {
            m_activity->onToolAwaitingApproval(toolId, toolName, argsJson, workingDir, QString(), QString(), QString());
        }
        if (m_onUpdate) m_onUpdate(m_states, m_sources);
        emit pendingApprovalChanged(true);
        return;
    }

    executeCurrentTool();
}

void AgentRunner::approvePending(const QString& toolCallId)
{
    if (m_aborted.load(std::memory_order_acquire)) return;
    if (m_currentIdx < 0 || m_currentIdx >= m_states.size()) return;
    if (m_states[m_currentIdx].id != toolCallId) return;
    emit pendingApprovalChanged(false);
    executeCurrentTool();
}

void AgentRunner::denyPending(const QString& toolCallId)
{
    if (m_aborted.load(std::memory_order_acquire)) return;
    if (m_currentIdx < 0 || m_currentIdx >= m_states.size()) return;
    if (m_states[m_currentIdx].id != toolCallId) return;
    emit pendingApprovalChanged(false);
    finishCurrentTool(QStringLiteral("denied"),
                      QStringLiteral("Recusado pelo usuário"),
                      QStringLiteral("Tool execution denied by user."));
}

void AgentRunner::startManagedProcess(const QString& program,
                                      const QStringList& arguments,
                                      const QString& workingDir,
                                      int timeoutSec,
                                      bool isRipgrep,
                                      const QString& resolvedPath)
{
    const uint64_t gen = m_generation.load(std::memory_order_acquire);
    const int maxOutBytes = m_ctx.maxOutputBytes;

    auto* proc = new QProcess(this);
    m_activeProcess = proc;
    m_activeProcessPid = 0;
    proc->setProcessChannelMode(QProcess::MergedChannels);

    if (!workingDir.isEmpty() && QDir(workingDir).exists()) {
        proc->setWorkingDirectory(workingDir);
    } else if (!m_ctx.workingDir.isEmpty() && QDir(m_ctx.workingDir).exists()) {
        proc->setWorkingDirectory(m_ctx.workingDir);
    } else {
        proc->setWorkingDirectory(QDir::homePath());
    }

#ifdef Q_OS_UNIX
    // Isolate every child command in its own session / process group (PGID == child PID)
    // so cancel/timeout cleanly kills the entire subtree (e.g. bash + sleep/make/rg) with zero orphans.
    proc->setChildProcessModifier([]() {
        ::setsid();
    });
#endif

    auto capture = std::make_shared<BoundedStreamCapture>();
    auto timedOut = std::make_shared<bool>(false);
    auto finishedHandled = std::make_shared<bool>(false);

    connect(proc, &QProcess::started, this, [this, proc, gen]() {
        if (m_generation.load(std::memory_order_acquire) != gen) return;
        if (m_activeProcess == proc) {
            m_activeProcessPid = proc->processId();
        }
    });

    connect(proc, &QProcess::readyReadStandardOutput, this, [proc, capture]() {
        capture->append(proc->readAllStandardOutput());
    });

    QTimer* timer = nullptr;
    if (timeoutSec > 0) {
        timer = new QTimer(proc);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, this, [this, proc, timedOut, gen, timeoutSec, finishedHandled, capture, maxOutBytes, isRipgrep, resolvedPath]() {
            if (*finishedHandled) return;
            if (m_aborted.load(std::memory_order_acquire) || m_generation.load(std::memory_order_acquire) != gen) return;
            *timedOut = true;
            *finishedHandled = true;
            capture->append(proc->readAllStandardOutput());
            killActiveProcessAsync(false);
            const QString out = capture->finalize(maxOutBytes);
            const QString msg = isRipgrep
                ? QStringLiteral("[Erro] Timeout no ripgrep (%1s)\n%2").arg(timeoutSec).arg(out)
                : QStringLiteral("exit_code=-1\n[Timeout após %1s — processo encerrado]\n%2").arg(timeoutSec).arg(out);
            finishCurrentTool(QStringLiteral("error"),
                              QStringLiteral("Timeout (%1s)").arg(timeoutSec),
                              msg,
                              resolvedPath);
        });
        timer->start(timeoutSec * 1000);
    }

    connect(proc, &QProcess::errorOccurred, this, [this, proc, timer, finishedHandled, gen, isRipgrep, resolvedPath](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart || *finishedHandled) return;
        *finishedHandled = true;
        if (timer) timer->stop();
        if (m_activeProcess == proc) {
            m_activeProcess.clear();
            m_activeProcessPid = 0;
        }
        const QString errStr = proc->errorString();
        proc->deleteLater();
        if (m_aborted.load(std::memory_order_acquire) || m_generation.load(std::memory_order_acquire) != gen) return;
        finishCurrentTool(QStringLiteral("error"),
                          isRipgrep ? QStringLiteral("Erro ao iniciar rg") : QStringLiteral("Erro ao iniciar comando"),
                          QStringLiteral("[Erro] Falha ao iniciar processo: %1").arg(errStr),
                          resolvedPath);
    });

    connect(proc, &QProcess::finished, this, [this, proc, timer, capture, timedOut, finishedHandled, gen, maxOutBytes, isRipgrep, resolvedPath](int code, QProcess::ExitStatus status) {
        if (*finishedHandled) return;
        *finishedHandled = true;
        if (timer) timer->stop();
        capture->append(proc->readAllStandardOutput());
        const qint64 pid = (proc->processId() > 0) ? proc->processId() : m_activeProcessPid;
        if (m_activeProcess == proc) {
            m_activeProcess.clear();
            m_activeProcessPid = 0;
        }
        proc->deleteLater();
        if (m_aborted.load(std::memory_order_acquire) || m_generation.load(std::memory_order_acquire) != gen) {
            if (pid > 0) signalProcessGroup(pid, SIGTERM);
            return;
        }
        if (*timedOut) return;

        const QString out = capture->finalize(maxOutBytes);
        if (isRipgrep) {
            if (status == QProcess::NormalExit && code == 1 && out.trimmed().isEmpty()) {
                finishCurrentTool(QStringLiteral("done"),
                                  QStringLiteral("Busca concluída (0 ocorrências)"),
                                  QStringLiteral("Nenhuma ocorrência encontrada."),
                                  resolvedPath);
                return;
            }
            if (status != QProcess::NormalExit || code > 1) {
                finishCurrentTool(QStringLiteral("error"),
                                  QStringLiteral("Erro na busca (rg exit %1)").arg(code),
                                  QStringLiteral("[Erro] rg falhou (exit %1): %2").arg(code).arg(out),
                                  resolvedPath);
                return;
            }
            finishCurrentTool(QStringLiteral("done"),
                              QStringLiteral("Busca concluída"),
                              out.isEmpty() ? QStringLiteral("Nenhuma ocorrência encontrada.") : out,
                              resolvedPath);
            return;
        }

        const bool ok = (status == QProcess::NormalExit && code == 0);
        finishCurrentTool(ok ? QStringLiteral("done") : QStringLiteral("error"),
                          QStringLiteral("Exit code %1").arg(code),
                          QStringLiteral("exit_code=%1\n%2").arg(code).arg(out),
                          resolvedPath);
    });

    proc->start(program, arguments);
    if (proc->processId() > 0) {
        m_activeProcessPid = proc->processId();
    }
}

void AgentRunner::executeCurrentTool()
{
    if (m_aborted.load(std::memory_order_acquire) || m_currentIdx < 0 || m_currentIdx >= m_states.size()) return;
    ToolCallState& st = m_states[m_currentIdx];
    st.status = QStringLiteral("running");
    m_toolTimer.start();
    const QJsonObject args = QJsonDocument::fromJson(st.argumentsJson.toUtf8()).object();
    const uint64_t gen = m_generation.load(std::memory_order_acquire);

    if (st.name == QStringLiteral("web_search")) {
        const QString query = args.value(QStringLiteral("query")).toString();
        const int maxR = args.value(QStringLiteral("max_results")).toInt(5);
        st.summary = QStringLiteral("Pesquisando na web: \"%1\"").arg(query);
        if (m_activity) m_activity->onToolStarted(st.id, st.name, st.argumentsJson, m_ctx.workingDir);
        if (m_onUpdate) m_onUpdate(m_states, m_sources);

        const int maxOutBytes = m_ctx.maxOutputBytes;
        m_web->search(query, maxR, [this, gen, maxOutBytes](bool ok, const QVector<WebSearchResult>& results, const QString& err) {
            if (m_aborted.load(std::memory_order_acquire) || m_generation.load(std::memory_order_acquire) != gen) return;
            if (!ok) {
                finishCurrentTool(QStringLiteral("error"), QStringLiteral("Falha na busca web"), err);
                return;
            }
            QString out;
            for (int i = 0; i < results.size(); ++i) {
                const auto& r = results.at(i);
                out += QStringLiteral("%1. [%2](%3)\n   %4\n\n").arg(i + 1).arg(r.title, r.url, r.snippet);
                m_sources.append({r.title, r.url});
            }
            finishCurrentTool(QStringLiteral("done"),
                              QStringLiteral("%1 resultado(s) encontrados").arg(results.size()),
                              ToolRegistry::truncateToolOutput(out, maxOutBytes));
        });
        return;
    }

    if (st.name == QStringLiteral("fetch_webpage")) {
        const QString url = args.value(QStringLiteral("url")).toString();
        st.summary = QStringLiteral("Lendo página: %1").arg(url);
        if (m_activity) m_activity->onToolStarted(st.id, st.name, st.argumentsJson, m_ctx.workingDir);
        if (m_onUpdate) m_onUpdate(m_states, m_sources);

        const int maxOutBytes = m_ctx.maxOutputBytes;
        m_web->fetchWebpage(url, [this, gen, maxOutBytes](bool ok, const QString& md, const QString& finalUrl, const QString& err) {
            if (m_aborted.load(std::memory_order_acquire) || m_generation.load(std::memory_order_acquire) != gen) return;
            if (!ok) {
                finishCurrentTool(QStringLiteral("error"), QStringLiteral("Erro ao ler página"), err);
                return;
            }
            m_sources.append({finalUrl, finalUrl});
            finishCurrentTool(QStringLiteral("done"),
                              QStringLiteral("Página lida (%1 chars)").arg(md.size()),
                              ToolRegistry::truncateToolOutput(QStringLiteral("URL: %1\n\n%2").arg(finalUrl, md), maxOutBytes));
        });
        return;
    }

    if (st.name == QStringLiteral("run_shell")) {
        const QString cmd = args.value(QStringLiteral("command")).toString();
        const QString customDir = args.value(QStringLiteral("working_dir")).toString().trimmed();
        const int explicitTimeout = args.value(QStringLiteral("timeout_sec")).toInt(-1);
        const int timeoutSec = (explicitTimeout > 0) ? explicitTimeout : m_ctx.defaultShellTimeoutSec;
        st.summary = QStringLiteral("Executando comando: %1").arg(cmd.left(80));
        if (m_activity) m_activity->onToolStarted(st.id, st.name, st.argumentsJson, customDir.isEmpty() ? m_ctx.workingDir : customDir);
        if (m_onUpdate) m_onUpdate(m_states, m_sources);

        startManagedProcess(QStringLiteral("/bin/bash"),
                            {QStringLiteral("-lc"), cmd},
                            customDir,
                            timeoutSec,
                            false,
                            QString());
        return;
    }

    if (st.name == QStringLiteral("search_text")) {
        const QString pattern = args.value(QStringLiteral("pattern")).toString();
        const QString resolvedPath = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), m_ctx.workingDir);
        st.summary = QStringLiteral("Buscando \"%1\"").arg(pattern.left(60));
        if (m_activity) m_activity->onToolStarted(st.id, st.name, st.argumentsJson, m_ctx.workingDir, resolvedPath);
        if (m_onUpdate) m_onUpdate(m_states, m_sources);

        if (pattern.isEmpty()) {
            finishCurrentTool(QStringLiteral("error"), QStringLiteral("Erro na busca"), QStringLiteral("[Erro] pattern vazio."), resolvedPath);
            return;
        }
        const int timeoutSec = m_ctx.defaultShellTimeoutSec > 0 ? m_ctx.defaultShellTimeoutSec : 60;
        startManagedProcess(QStringLiteral("rg"),
                            {QStringLiteral("-n"), QStringLiteral("--color"), QStringLiteral("never"), pattern, resolvedPath},
                            m_ctx.workingDir,
                            timeoutSec,
                            true,
                            resolvedPath);
        return;
    }

    // Async worker-thread local filesystem tools (zero GUI-thread disk I/O)
    if (st.name == QStringLiteral("read_file")
        || st.name == QStringLiteral("write_file")
        || st.name == QStringLiteral("edit_file")
        || st.name == QStringLiteral("list_dir")) {

        const QString toolName = st.name;
        const QString toolId = st.id;
        const QString argsJson = st.argumentsJson;
        const QString workingDir = m_ctx.workingDir;
        const int maxOutBytes = m_ctx.maxOutputBytes;
        const QString resolvedPath = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), workingDir);

        if (toolName == QStringLiteral("read_file")) {
            st.summary = QStringLiteral("Lendo arquivo: %1").arg(args.value(QStringLiteral("path")).toString());
        } else if (toolName == QStringLiteral("write_file")) {
            st.summary = QStringLiteral("Gravando arquivo: %1").arg(args.value(QStringLiteral("path")).toString());
        } else if (toolName == QStringLiteral("edit_file")) {
            st.summary = QStringLiteral("Editando arquivo: %1").arg(args.value(QStringLiteral("path")).toString());
        } else {
            st.summary = QStringLiteral("Listando diretório: %1").arg(args.value(QStringLiteral("path")).toString());
        }
        if (m_activity) m_activity->onToolStarted(toolId, toolName, argsJson, workingDir, resolvedPath);
        if (m_onUpdate) m_onUpdate(m_states, m_sources);

        QPointer<AgentRunner> guard(this);
        QThreadPool::globalInstance()->start([guard, gen, toolName, args, workingDir, resolvedPath, maxOutBytes]() {
            AsyncToolOutcome outcome;
            outcome.resolvedPath = resolvedPath;

            if (toolName == QStringLiteral("read_file")) {
                outcome.output = ToolRegistry::truncateToolOutput(execReadFile(args, workingDir, maxOutBytes * 4), maxOutBytes);
                outcome.ok = !outcome.output.startsWith(QStringLiteral("[Erro]"));
                outcome.summary = outcome.ok
                    ? QStringLiteral("Arquivo lido (%1 chars)").arg(outcome.output.size())
                    : QStringLiteral("Erro de leitura");
            } else if (toolName == QStringLiteral("write_file")) {
                outcome.beforeContent = readTextIfExists(resolvedPath, &outcome.existedBefore);
                outcome.output = execWriteFile(args, workingDir);
                outcome.ok = !outcome.output.startsWith(QStringLiteral("[Erro]"));
                if (outcome.ok) outcome.afterContent = args.value(QStringLiteral("content")).toString();
                outcome.summary = outcome.ok
                    ? (outcome.existedBefore ? QStringLiteral("Arquivo atualizado") : QStringLiteral("Arquivo criado"))
                    : QStringLiteral("Erro ao gravar");
            } else if (toolName == QStringLiteral("edit_file")) {
                outcome.beforeContent = readTextIfExists(resolvedPath, &outcome.existedBefore);
                outcome.output = execEditFile(args, workingDir);
                outcome.ok = !outcome.output.startsWith(QStringLiteral("[Erro]"));
                if (outcome.ok) outcome.afterContent = readTextIfExists(resolvedPath);
                outcome.summary = outcome.ok ? QStringLiteral("Patch aplicado") : QStringLiteral("Erro ao editar");
            } else if (toolName == QStringLiteral("list_dir")) {
                outcome.output = ToolRegistry::truncateToolOutput(execListDir(args, workingDir), maxOutBytes);
                outcome.ok = !outcome.output.startsWith(QStringLiteral("[Erro]"));
                outcome.summary = outcome.ok ? QStringLiteral("Diretório listado") : QStringLiteral("Erro ao listar");
            }

            if (!guard) return;
            QMetaObject::invokeMethod(guard.data(), [guard, gen, outcome]() {
                if (!guard || guard->m_aborted.load(std::memory_order_acquire)
                    || guard->m_generation.load(std::memory_order_acquire) != gen) {
                    return;
                }
                guard->finishCurrentTool(outcome.ok ? QStringLiteral("done") : QStringLiteral("error"),
                                         outcome.summary,
                                         outcome.output,
                                         outcome.resolvedPath,
                                         outcome.existedBefore,
                                         outcome.beforeContent,
                                         outcome.afterContent,
                                         outcome.meta);
            }, Qt::QueuedConnection);
        });
        return;
    }

    // Fast SQLite/in-app tools (save_memory, artifact, export_file)
    QString out;
    QString summary;
    bool ok = true;
    QJsonObject meta;

    if (st.name == QStringLiteral("save_memory")) {
        out = execSaveMemory(args);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = out;
    } else if (st.name == QStringLiteral("artifact")) {
        out = execArtifact(args, meta);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = ok ? meta.value(QStringLiteral("summaryText")).toString(QStringLiteral("Artefato salvo")) : QStringLiteral("Erro no artefato");
    } else if (st.name == QStringLiteral("export_file")) {
        out = execExportFile(args, meta);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = ok ? meta.value(QStringLiteral("summaryText")).toString(QStringLiteral("Arquivo exportado")) : QStringLiteral("Erro na exportação");
    } else if (st.name == QStringLiteral("present_image")) {
        out = execPresentImage(args, meta);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = ok ? meta.value(QStringLiteral("summaryText")).toString(QStringLiteral("Imagem anexada")) : QStringLiteral("Erro ao exibir imagem");
    } else {
        ok = false;
        summary = QStringLiteral("Ferramenta desconhecida");
        out = QStringLiteral("[Erro] Ferramenta não registrada: %1").arg(st.name);
    }

    finishCurrentTool(ok ? QStringLiteral("done") : QStringLiteral("error"),
                      summary,
                      ToolRegistry::truncateToolOutput(out, m_ctx.maxOutputBytes),
                      QString(),
                      true,
                      QString(),
                      QString(),
                      meta);
}

void AgentRunner::finishCurrentTool(const QString& status,
                                    const QString& summary,
                                    const QString& output,
                                    const QString& resolvedPath,
                                    bool existedBefore,
                                    const QString& beforeContent,
                                    const QString& afterContent,
                                    const QJsonObject& meta)
{
    if (m_aborted.load(std::memory_order_acquire)) return;
    if (m_currentIdx >= 0 && m_currentIdx < m_states.size()) {
        auto& st = m_states[m_currentIdx];
        st.status = status;
        st.summary = summary;
        st.output = output;
        if (!meta.isEmpty()) st.meta = meta;
        const qint64 elapsed = m_toolTimer.isValid() ? m_toolTimer.elapsed() : 0;
        if (m_activity) {
            m_activity->onToolFinished(st.id, st.name, st.argumentsJson, status, summary, output,
                                       elapsed, m_ctx.workingDir, resolvedPath, existedBefore,
                                       beforeContent, afterContent);
        }
        if (m_artifacts && status == QStringLiteral("done") && !resolvedPath.isEmpty()) {
            const QFileInfo rfi(resolvedPath);
            if (rfi.isDir()) {
                m_artifacts->setRuntimeWorkingDir(rfi.absoluteFilePath());
            } else if (rfi.exists()) {
                m_artifacts->setRuntimeWorkingDir(rfi.absolutePath());
            }
            if (m_ctx.syncMarkdownArtifacts
                && (st.name == QStringLiteral("write_file") || st.name == QStringLiteral("edit_file"))
                && ArtifactManager::isMarkdownFileName(resolvedPath)) {
                m_artifacts->syncMarkdownFileFromDisk(m_ctx.chatId,
                                                      m_ctx.projectId,
                                                      resolvedPath,
                                                      afterContent,
                                                      summary,
                                                      true);
            }
        }
        if (m_onUpdate) m_onUpdate(m_states, m_sources);
    }
    if (m_aborted.load(std::memory_order_acquire)) return;
    processNext();
}

void AgentRunner::completeBatch()
{
    m_busy = false;
    if (m_aborted.load(std::memory_order_acquire)) return;
    QJsonArray toolMessages;
    for (const auto& s : m_states) {
        QJsonObject msg;
        msg.insert(QStringLiteral("role"), QStringLiteral("tool"));
        msg.insert(QStringLiteral("tool_call_id"), s.id);
        msg.insert(QStringLiteral("content"), s.output);
        toolMessages.append(msg);
    }
    auto cb = m_onComplete;
    if (cb) cb(toolMessages);
}

QString AgentRunner::execReadFile(const QJsonObject& args, const QString& workingDir, int maxBytes)
{
    const QString path = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), workingDir);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QStringLiteral("[Erro] Não foi possível abrir %1: %2").arg(path, f.errorString());
    }
    const int startLine = qMax(1, args.value(QStringLiteral("start_line")).toInt(1));
    const int endLine = args.value(QStringLiteral("end_line")).toInt(0);
    const int hardReadLimit = qMax(64 * 1024, maxBytes * 4);

    QString out;
    int lineNo = 0;
    bool hitCap = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine());
        ++lineNo;
        if (lineNo < startLine) continue;
        if (endLine > 0 && lineNo > endLine) break;
        out += QStringLiteral("%1: %2").arg(lineNo).arg(line);
        if (out.size() > hardReadLimit) {
            hitCap = true;
            break;
        }
    }
    if (hitCap) {
        int remaining = 0;
        while (!f.atEnd()) {
            f.readLine();
            ++remaining;
        }
        if (remaining > 0) {
            out += QStringLiteral("\n[... %1 linhas adicionais no arquivo; use start_line/end_line para ler trechos específicos ...]\n").arg(remaining);
        }
    }
    return out;
}

QString AgentRunner::execWriteFile(const QJsonObject& args, const QString& workingDir)
{
    const QString path = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), workingDir);
    const QString content = args.value(QStringLiteral("content")).toString();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return QStringLiteral("[Erro] Falha ao abrir %1 para escrita").arg(path);
    }
    f.write(content.toUtf8());
    if (!f.commit()) {
        return QStringLiteral("[Erro] Falha ao gravar %1").arg(path);
    }
    return QStringLiteral("Arquivo gravado com sucesso: %1 (%2 bytes)").arg(path).arg(content.toUtf8().size());
}

QString AgentRunner::execEditFile(const QJsonObject& args, const QString& workingDir)
{
    const QString path = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), workingDir);
    const QString oldText = args.value(QStringLiteral("old_text")).toString();
    const QString newText = args.value(QStringLiteral("new_text")).toString();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QStringLiteral("[Erro] Não foi possível abrir %1").arg(path);
    }
    QString content = QString::fromUtf8(f.readAll());
    f.close();

    const int count = content.count(oldText);
    if (count == 0) {
        return QStringLiteral("[Erro] old_text não encontrado em %1").arg(path);
    }
    content.replace(oldText, newText);
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return QStringLiteral("[Erro] Falha ao regravar %1").arg(path);
    }
    out.write(content.toUtf8());
    if (!out.commit()) {
        return QStringLiteral("[Erro] Falha ao salvar alterações em %1").arg(path);
    }
    return QStringLiteral("Editado %1 (%2 ocorrência(s) substituída(s)).").arg(path).arg(count);
}

QString AgentRunner::execListDir(const QJsonObject& args, const QString& workingDir)
{
    const QString path = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), workingDir);
    QDir dir(path);
    if (!dir.exists()) {
        return QStringLiteral("[Erro] Diretório não encontrado: %1").arg(path);
    }
    const auto entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name);
    QString out;
    for (const auto& fi : entries) {
        out += QStringLiteral("%1%2\n").arg(fi.fileName(), fi.isDir() ? QStringLiteral("/") : QString());
    }
    return out.isEmpty() ? QStringLiteral("(diretório vazio)") : out;
}

QString AgentRunner::execSaveMemory(const QJsonObject& args) const
{
    if (m_ctx.memoryMode == MemoryMode::Off) {
        return QStringLiteral("[Erro] Modo de memória está desligado (Off) neste chat.");
    }
    const QString title = args.value(QStringLiteral("title")).toString();
    const QString content = args.value(QStringLiteral("content")).toString();
    QString scope = args.value(QStringLiteral("scope")).toString().trimmed().toLower();

    if (m_ctx.memoryMode == MemoryMode::ProjectOnly) {
        scope = QStringLiteral("project");
    } else if (m_ctx.memoryMode == MemoryMode::GlobalOnly) {
        scope = QStringLiteral("global");
    } else if (scope.isEmpty()) {
        scope = m_ctx.projectId.has_value() ? QStringLiteral("project") : QStringLiteral("global");
    }

    const int64_t projId = (scope == QStringLiteral("project")) ? m_ctx.projectId.value_or(0) : 0;
    const int64_t id = m_memory->addMemory(scope, projId, title, content, false, QStringLiteral("agent"));
    if (id <= 0) {
        return QStringLiteral("[Erro] Não foi possível salvar memória.");
    }
    return (scope == QStringLiteral("project") && projId > 0)
        ? QStringLiteral("Salvo na Memória do Projeto (ID %1): %2").arg(id).arg(title)
        : QStringLiteral("Salvo na Memória Global (ID %1): %2").arg(id).arg(title);
}

QString AgentRunner::execArtifact(const QJsonObject& args, QJsonObject& metaOut) const
{
    if (!m_artifacts) {
        return QStringLiteral("[Erro] ArtifactManager indisponível.");
    }
    const QString action = args.value(QStringLiteral("action")).toString().trimmed().toLower();
    const QString artifactId = args.value(QStringLiteral("artifact_id")).toString().trimmed();
    const QString title = args.value(QStringLiteral("title")).toString();
    const QString kind = args.value(QStringLiteral("kind")).toString();
    const QString language = args.value(QStringLiteral("language")).toString();
    const QString filePath = args.value(QStringLiteral("file_path")).toString().trimmed();
    const bool explicitSummary = args.value(QStringLiteral("session_summary")).toBool(false);
    const QString content = args.value(QStringLiteral("content")).toString();
    const QString search = args.value(QStringLiteral("search")).toString();
    const QString replace = args.value(QStringLiteral("replace")).toString();
    const QString summary = args.value(QStringLiteral("summary")).toString();

    const QString normKind = ArtifactManager::normalizeKind(kind, language);
    const bool treatAsSessionSummary = (normKind == QStringLiteral("markdown"))
        && (explicitSummary || (filePath.isEmpty() && artifactId.isEmpty() && m_ctx.mdSummaryEnabled));

    ArtifactManager::OpResult res;
    if (action == QStringLiteral("create")) {
        res = m_artifacts->createArtifact(m_ctx.chatId,
                                          m_ctx.projectId,
                                          title,
                                          kind,
                                          language,
                                          content,
                                          summary,
                                          artifactId,
                                          filePath,
                                          treatAsSessionSummary,
                                          true);
    } else if (action == QStringLiteral("update")) {
        if (artifactId.isEmpty() && treatAsSessionSummary) {
            res = m_artifacts->upsertSessionSummaryMarkdown(m_ctx.chatId, m_ctx.projectId, title, content, summary);
        } else if (artifactId.isEmpty() && !filePath.isEmpty()) {
            res = m_artifacts->createArtifact(m_ctx.chatId, m_ctx.projectId, title, kind, language, content, summary,
                                              QString(), filePath, false, true);
        } else {
            res = m_artifacts->updateArtifact(artifactId, content, summary, title, kind, language, true);
        }
    } else if (action == QStringLiteral("patch")) {
        res = m_artifacts->patchArtifact(artifactId, search, replace, summary);
    } else {
        return QStringLiteral("[Erro] action inválida para artifact: '%1' (use create, update ou patch).").arg(action);
    }

    if (!res.ok) {
        return QStringLiteral("[Erro] ") + res.message;
    }

    metaOut.insert(QStringLiteral("cardType"), QStringLiteral("artifact"));
    metaOut.insert(QStringLiteral("artifactId"), res.artifactId);
    metaOut.insert(QStringLiteral("title"), res.title);
    metaOut.insert(QStringLiteral("kind"), res.kind);
    metaOut.insert(QStringLiteral("language"), res.language);
    metaOut.insert(QStringLiteral("version"), res.version);
    if (!res.filePath.isEmpty()) {
        metaOut.insert(QStringLiteral("filePath"), res.filePath);
        metaOut.insert(QStringLiteral("fileName"), QFileInfo(res.filePath).fileName());
    }
    metaOut.insert(QStringLiteral("isSessionSummary"), res.isSessionSummary);
    metaOut.insert(QStringLiteral("summaryText"), QStringLiteral("%1 (v%2)").arg(res.title).arg(res.version));

    QString result = QStringLiteral("ok=true\nartifact_id=%1\ntitle=%2\nkind=%3\nversion=%4\nmessage=%5")
        .arg(res.artifactId, res.title, res.kind)
        .arg(res.version)
        .arg(res.message);
    if (!res.filePath.isEmpty()) {
        result += QStringLiteral("\nfile_path=%1").arg(res.filePath);
    }
    return result;
}

QString AgentRunner::execExportFile(const QJsonObject& args, QJsonObject& metaOut) const
{
    const QString sourcePath = args.value(QStringLiteral("source_path")).toString().trimmed();
    if (!sourcePath.isEmpty()) {
        QJsonObject imgArgs;
        imgArgs.insert(QStringLiteral("path"), sourcePath);
        imgArgs.insert(QStringLiteral("title"), args.value(QStringLiteral("title")).toString());
        return execPresentImage(imgArgs, metaOut);
    }

    if (!m_artifacts || !m_artifacts->exporter()) {
        return QStringLiteral("[Erro] FileExporter indisponível.");
    }
    const QString filename = args.value(QStringLiteral("filename")).toString().trimmed();
    const QString format = args.value(QStringLiteral("format")).toString().trimmed();
    QString content = args.value(QStringLiteral("content")).toString();
    QString title = args.value(QStringLiteral("title")).toString();
    QString sourceKind;

    const QString artifactId = args.value(QStringLiteral("artifact_id")).toString().trimmed();
    if (!artifactId.isEmpty() && content.isEmpty()) {
        const QVariantMap card = m_artifacts->getArtifactCardInfo(artifactId);
        if (!card.isEmpty()) {
            const int ver = card.value(QStringLiteral("version"), 1).toInt();
            content = m_artifacts->contentForSvgProvider(artifactId, ver);
            sourceKind = card.value(QStringLiteral("kind")).toString();
            if (title.isEmpty()) title = card.value(QStringLiteral("title")).toString();
        }
    }

    QVector<QPair<QString, QByteArray>> zipEntries;
    const QJsonArray filesArr = args.value(QStringLiteral("files")).toArray();
    for (const auto& item : filesArr) {
        const QJsonObject o = item.toObject();
        const QString name = o.value(QStringLiteral("name")).toString();
        const QString c = o.value(QStringLiteral("content")).toString();
        if (!name.isEmpty()) {
            zipEntries.append({name, c.toUtf8()});
        }
    }

    const ExportResult res = m_artifacts->exporter()->exportFile(
        m_ctx.chatId,
        filename.isEmpty() ? QStringLiteral("export.txt") : filename,
        format,
        content,
        title,
        sourceKind,
        zipEntries);

    if (!res.ok) {
        return QStringLiteral("[Erro] ") + res.message;
    }

    const QString fmtLower = res.format.toLower();
    const bool isImg = (fmtLower == QStringLiteral("png") || fmtLower == QStringLiteral("jpg")
                        || fmtLower == QStringLiteral("jpeg") || fmtLower == QStringLiteral("webp"));
    metaOut.insert(QStringLiteral("cardType"), QStringLiteral("export"));
    metaOut.insert(QStringLiteral("isImage"), isImg);
    metaOut.insert(QStringLiteral("filePath"), res.filePath);
    metaOut.insert(QStringLiteral("fileName"), res.fileName);
    metaOut.insert(QStringLiteral("title"), title.isEmpty() ? res.fileName : title);
    metaOut.insert(QStringLiteral("sizeText"), res.sizeText);
    metaOut.insert(QStringLiteral("format"), res.format);
    metaOut.insert(QStringLiteral("summaryText"), QStringLiteral("%1 (%2)").arg(res.fileName, res.sizeText));

    return QStringLiteral("ok=true\nfile_path=%1\nfile_name=%2\nsize=%3\nformat=%4\nmessage=%5")
        .arg(res.filePath, res.fileName, res.sizeText, res.format, res.message);
}

QString AgentRunner::execPresentImage(const QJsonObject& args, QJsonObject& metaOut) const
{
    QString rawPath = args.value(QStringLiteral("path")).toString().trimmed();
    if (rawPath.isEmpty()) {
        return QStringLiteral("[Erro] Informe o parâmetro 'path' com o caminho da imagem.");
    }
    if (rawPath.startsWith(QStringLiteral("file://"))) {
        rawPath = QUrl(rawPath).toLocalFile();
    }
    QFileInfo fi(rawPath);
    if (fi.isRelative() && !m_ctx.workingDir.isEmpty()) {
        fi = QFileInfo(QDir(m_ctx.workingDir).filePath(rawPath));
    }
    if (!fi.exists() || !fi.isFile()) {
        return QStringLiteral("[Erro] Imagem não encontrada: %1").arg(fi.absoluteFilePath());
    }
    const QString ext = fi.suffix().toLower();
    if (ext != QStringLiteral("png") && ext != QStringLiteral("jpg")
        && ext != QStringLiteral("jpeg") && ext != QStringLiteral("webp")) {
        return QStringLiteral("[Erro] Formato não suportado para preview inline (.%1). Use png, jpg, jpeg ou webp.").arg(ext);
    }

    const qint64 bytes = fi.size();
    const QString sizeText = (bytes >= 1024 * 1024)
        ? QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 2)
        : QStringLiteral("%1 KB").arg(qMax<qint64>(1, bytes / 1024));
    const QString title = args.value(QStringLiteral("title")).toString().trimmed();

    metaOut.insert(QStringLiteral("cardType"), QStringLiteral("export"));
    metaOut.insert(QStringLiteral("isImage"), true);
    metaOut.insert(QStringLiteral("filePath"), fi.absoluteFilePath());
    metaOut.insert(QStringLiteral("fileName"), fi.fileName());
    metaOut.insert(QStringLiteral("title"), title.isEmpty() ? fi.fileName() : title);
    metaOut.insert(QStringLiteral("sizeText"), sizeText);
    metaOut.insert(QStringLiteral("format"), ext.toUpper());
    metaOut.insert(QStringLiteral("summaryText"), QStringLiteral("%1 (%2)").arg(fi.fileName(), sizeText));

    return QStringLiteral("ok=true\nfile_path=%1\nfile_name=%2\nsize=%3\nformat=%4\ninline_preview=true")
        .arg(fi.absoluteFilePath(), fi.fileName(), sizeText, ext.toUpper());
}

} // namespace dfdx

#include "agent/AgentRunner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QTimer>

namespace dfdx {

namespace {
// High safety ceiling (512 KiB) solely to prevent multi-GB binary stdout from OOMing RAM
constexpr int MaxToolOutputChars = 524288;

QString truncateOutput(QString s)
{
    if (s.size() > MaxToolOutputChars) {
        s = s.left(MaxToolOutputChars) + QStringLiteral("\n\n[... saída truncada em 512 KiB por proteção de RAM ...]");
    }
    return s;
}
} // namespace

AgentRunner::AgentRunner(MemoryManager* memory, WebTools* web, QObject* parent)
    : QObject(parent)
    , m_memory(memory)
    , m_web(web)
{
}

void AgentRunner::reset()
{
    m_aborted = true;
    if (m_activeProcess && m_activeProcess->state() != QProcess::NotRunning) {
        m_activeProcess->terminate();
        if (!m_activeProcess->waitForFinished(400)) {
            m_activeProcess->kill();
        }
    }
    m_activeProcess.clear();
    m_states.clear();
    m_sources.clear();
    m_currentIdx = -1;
    emit pendingApprovalChanged(false);
}

void AgentRunner::startBatch(const QVector<ToolCallAcc>& calls,
                             const Context& ctx,
                             std::function<void(const QVector<ToolCallState>&, const QVector<QPair<QString, QString>>&)> onUpdate,
                             std::function<void(const QJsonArray&)> onBatchComplete)
{
    m_aborted = false;
    m_ctx = ctx;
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
    if (m_aborted) return;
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
        if (m_onUpdate) m_onUpdate(m_states, m_sources);
        emit pendingApprovalChanged(true);
        return;
    }

    executeCurrentTool();
}

void AgentRunner::approvePending(const QString& toolCallId)
{
    if (m_currentIdx < 0 || m_currentIdx >= m_states.size()) return;
    if (m_states[m_currentIdx].id != toolCallId) return;
    emit pendingApprovalChanged(false);
    executeCurrentTool();
}

void AgentRunner::denyPending(const QString& toolCallId)
{
    if (m_currentIdx < 0 || m_currentIdx >= m_states.size()) return;
    if (m_states[m_currentIdx].id != toolCallId) return;
    emit pendingApprovalChanged(false);
    finishCurrentTool(QStringLiteral("denied"),
                      QStringLiteral("Recusado pelo usuário"),
                      QStringLiteral("Tool execution denied by user."));
}

void AgentRunner::executeCurrentTool()
{
    if (m_aborted || m_currentIdx < 0 || m_currentIdx >= m_states.size()) return;
    ToolCallState& st = m_states[m_currentIdx];
    st.status = QStringLiteral("running");
    const QJsonObject args = QJsonDocument::fromJson(st.argumentsJson.toUtf8()).object();

    if (st.name == QStringLiteral("web_search")) {
        const QString query = args.value(QStringLiteral("query")).toString();
        const int maxR = args.value(QStringLiteral("max_results")).toInt(5);
        st.summary = QStringLiteral("Pesquisando na web: \"%1\"").arg(query);
        if (m_onUpdate) m_onUpdate(m_states, m_sources);

        m_web->search(query, maxR, [this](bool ok, const QVector<WebSearchResult>& results, const QString& err) {
            if (m_aborted) return;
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
                              truncateOutput(out));
        });
        return;
    }

    if (st.name == QStringLiteral("fetch_webpage")) {
        const QString url = args.value(QStringLiteral("url")).toString();
        st.summary = QStringLiteral("Lendo página: %1").arg(url);
        if (m_onUpdate) m_onUpdate(m_states, m_sources);

        m_web->fetchWebpage(url, [this](bool ok, const QString& md, const QString& finalUrl, const QString& err) {
            if (m_aborted) return;
            if (!ok) {
                finishCurrentTool(QStringLiteral("error"), QStringLiteral("Erro ao ler página"), err);
                return;
            }
            m_sources.append({finalUrl, finalUrl});
            finishCurrentTool(QStringLiteral("done"),
                              QStringLiteral("Página lida (%1 chars)").arg(md.size()),
                              truncateOutput(QStringLiteral("URL: %1\n\n%2").arg(finalUrl, md)));
        });
        return;
    }

    if (st.name == QStringLiteral("run_shell")) {
        const QString cmd = args.value(QStringLiteral("command")).toString();
        const QString customDir = args.value(QStringLiteral("working_dir")).toString().trimmed();
        const int timeoutSec = args.value(QStringLiteral("timeout_sec")).toInt(0); // 0 = no timeout limit
        st.summary = QStringLiteral("Executando comando: %1").arg(cmd.left(80));
        if (m_onUpdate) m_onUpdate(m_states, m_sources);

        auto* proc = new QProcess(this);
        m_activeProcess = proc;
        proc->setProcessChannelMode(QProcess::MergedChannels);
        if (!customDir.isEmpty() && QDir(customDir).exists()) {
            proc->setWorkingDirectory(customDir);
        } else if (!m_ctx.workingDir.isEmpty() && QDir(m_ctx.workingDir).exists()) {
            proc->setWorkingDirectory(m_ctx.workingDir);
        } else {
            proc->setWorkingDirectory(QDir::homePath());
        }
        QTimer* timer = nullptr;
        if (timeoutSec > 0) {
            timer = new QTimer(proc);
            timer->setSingleShot(true);
            connect(timer, &QTimer::timeout, proc, [proc]() {
                if (proc->state() != QProcess::NotRunning) {
                    proc->kill();
                }
            });
            timer->start(timeoutSec * 1000);
        }
        connect(proc, &QProcess::finished, this, [this, proc, timer](int code, QProcess::ExitStatus status) {
            if (timer) timer->stop();
            const QString out = truncateOutput(QString::fromUtf8(proc->readAllStandardOutput()));
            if (m_activeProcess == proc) m_activeProcess.clear();
            proc->deleteLater();
            if (m_aborted) return;
            const bool ok = (status == QProcess::NormalExit && code == 0);
            finishCurrentTool(ok ? QStringLiteral("done") : QStringLiteral("error"),
                              QStringLiteral("Exit code %1").arg(code),
                              QStringLiteral("exit_code=%1\n%2").arg(code).arg(out));
        });
        proc->start(QStringLiteral("/bin/bash"), {QStringLiteral("-lc"), cmd});
        return;
    }

    // Synchronous fast local tools
    QString out;
    QString summary;
    bool ok = true;

    if (st.name == QStringLiteral("read_file")) {
        st.summary = QStringLiteral("Lendo arquivo: %1").arg(args.value(QStringLiteral("path")).toString());
        if (m_onUpdate) m_onUpdate(m_states, m_sources);
        out = execReadFile(args);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = ok ? QStringLiteral("Arquivo lido (%1 chars)").arg(out.size()) : QStringLiteral("Erro de leitura");
    } else if (st.name == QStringLiteral("write_file")) {
        out = execWriteFile(args);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = ok ? QStringLiteral("Arquivo salvo") : QStringLiteral("Erro ao gravar");
    } else if (st.name == QStringLiteral("edit_file")) {
        out = execEditFile(args);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = ok ? QStringLiteral("Patch aplicado") : QStringLiteral("Erro ao editar");
    } else if (st.name == QStringLiteral("list_dir")) {
        out = execListDir(args);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = ok ? QStringLiteral("Diretório listado") : QStringLiteral("Erro ao listar");
    } else if (st.name == QStringLiteral("search_text")) {
        out = execSearchText(args);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = ok ? QStringLiteral("Busca concluída") : QStringLiteral("Erro na busca");
    } else if (st.name == QStringLiteral("save_memory")) {
        out = execSaveMemory(args);
        ok = !out.startsWith(QStringLiteral("[Erro]"));
        summary = out;
    } else {
        ok = false;
        summary = QStringLiteral("Ferramenta desconhecida");
        out = QStringLiteral("[Erro] Ferramenta não registrada: %1").arg(st.name);
    }

    finishCurrentTool(ok ? QStringLiteral("done") : QStringLiteral("error"), summary, truncateOutput(out));
}

void AgentRunner::finishCurrentTool(const QString& status, const QString& summary, const QString& output)
{
    if (m_currentIdx >= 0 && m_currentIdx < m_states.size()) {
        m_states[m_currentIdx].status = status;
        m_states[m_currentIdx].summary = summary;
        m_states[m_currentIdx].output = output;
        if (m_onUpdate) m_onUpdate(m_states, m_sources);
    }
    processNext();
}

void AgentRunner::completeBatch()
{
    QJsonArray toolMessages;
    for (const auto& s : m_states) {
        QJsonObject msg;
        msg.insert(QStringLiteral("role"), QStringLiteral("tool"));
        msg.insert(QStringLiteral("tool_call_id"), s.id);
        msg.insert(QStringLiteral("content"), s.output);
        toolMessages.append(msg);
    }
    if (m_onComplete) m_onComplete(toolMessages);
}

QString AgentRunner::execReadFile(const QJsonObject& args) const
{
    const QString path = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), m_ctx.workingDir);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QStringLiteral("[Erro] Não foi possível abrir %1: %2").arg(path, f.errorString());
    }
    const int startLine = qMax(1, args.value(QStringLiteral("start_line")).toInt(1));
    const int endLine = args.value(QStringLiteral("end_line")).toInt(0);

    QString out;
    int lineNo = 0;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine());
        ++lineNo;
        if (lineNo < startLine) continue;
        if (endLine > 0 && lineNo > endLine) break;
        out += QStringLiteral("%1: %2").arg(lineNo).arg(line);
        if (out.size() > MaxToolOutputChars) break;
    }
    return out;
}

QString AgentRunner::execWriteFile(const QJsonObject& args) const
{
    const QString path = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), m_ctx.workingDir);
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

QString AgentRunner::execEditFile(const QJsonObject& args) const
{
    const QString path = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), m_ctx.workingDir);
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

QString AgentRunner::execListDir(const QJsonObject& args) const
{
    const QString path = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), m_ctx.workingDir);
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

QString AgentRunner::execSearchText(const QJsonObject& args) const
{
    const QString pattern = args.value(QStringLiteral("pattern")).toString();
    const QString path = ToolRegistry::resolvePath(args.value(QStringLiteral("path")).toString(), m_ctx.workingDir);
    if (pattern.isEmpty()) return QStringLiteral("[Erro] pattern vazio.");

    QProcess rg;
    rg.start(QStringLiteral("rg"), {QStringLiteral("-n"), pattern, path});
    if (!rg.waitForFinished(120000)) {
        rg.kill();
        return QStringLiteral("[Erro] Timeout no ripgrep (120s)");
    }
    const QString out = QString::fromUtf8(rg.readAllStandardOutput());
    const QString err = QString::fromUtf8(rg.readAllStandardError());
    if (rg.exitCode() == 1 && out.isEmpty()) {
        return QStringLiteral("Nenhuma ocorrência encontrada.");
    }
    if (rg.exitCode() > 1) {
        return QStringLiteral("[Erro] rg falhou: %1").arg(err);
    }
    return out;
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

} // namespace dfdx

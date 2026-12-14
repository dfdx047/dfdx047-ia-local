#include "agent/ToolRegistry.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace dfdx {

namespace {
QJsonObject makeToolSchema(const QString& name,
                           const QString& desc,
                           const QJsonObject& props,
                           const QStringList& required)
{
    QJsonObject params;
    params.insert(QStringLiteral("type"), QStringLiteral("object"));
    params.insert(QStringLiteral("properties"), props);
    QJsonArray req;
    for (const QString& r : required) req.append(r);
    params.insert(QStringLiteral("required"), req);

    QJsonObject fn;
    fn.insert(QStringLiteral("name"), name);
    fn.insert(QStringLiteral("description"), desc);
    fn.insert(QStringLiteral("parameters"), params);

    QJsonObject root;
    root.insert(QStringLiteral("type"), QStringLiteral("function"));
    root.insert(QStringLiteral("function"), fn);
    return root;
}

QJsonObject propStr(const QString& desc)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                       {QStringLiteral("description"), desc}};
}

QJsonObject propInt(const QString& desc)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")},
                       {QStringLiteral("description"), desc}};
}
} // namespace

QJsonArray ToolRegistry::schemasFor(bool agentMode, bool webSearch, bool memoryActive)
{
    QJsonArray tools;

    if (agentMode) {
        tools.append(makeToolSchema(
            QStringLiteral("read_file"),
            QStringLiteral("Read a file from disk with optional 1-based line range."),
            {{QStringLiteral("path"), propStr(QStringLiteral("File path"))},
             {QStringLiteral("start_line"), propInt(QStringLiteral("Optional start line (1-based)"))},
             {QStringLiteral("end_line"), propInt(QStringLiteral("Optional end line (1-based)"))}},
            {QStringLiteral("path")}));

        tools.append(makeToolSchema(
            QStringLiteral("write_file"),
            QStringLiteral("Create or overwrite a file with exact content."),
            {{QStringLiteral("path"), propStr(QStringLiteral("File path"))},
             {QStringLiteral("content"), propStr(QStringLiteral("Full file content"))}},
            {QStringLiteral("path"), QStringLiteral("content")}));

        tools.append(makeToolSchema(
            QStringLiteral("edit_file"),
            QStringLiteral("Replace exact old_text with new_text in an existing file."),
            {{QStringLiteral("path"), propStr(QStringLiteral("File path"))},
             {QStringLiteral("old_text"), propStr(QStringLiteral("Exact existing text to replace"))},
             {QStringLiteral("new_text"), propStr(QStringLiteral("Replacement text"))}},
            {QStringLiteral("path"), QStringLiteral("old_text"), QStringLiteral("new_text")}));

        tools.append(makeToolSchema(
            QStringLiteral("list_dir"),
            QStringLiteral("List entries in a directory."),
            {{QStringLiteral("path"), propStr(QStringLiteral("Directory path"))}},
            {QStringLiteral("path")}));

        tools.append(makeToolSchema(
            QStringLiteral("search_text"),
            QStringLiteral("Search text or regex pattern using ripgrep (rg)."),
            {{QStringLiteral("pattern"), propStr(QStringLiteral("Search pattern"))},
             {QStringLiteral("path"), propStr(QStringLiteral("Directory or file path"))}},
            {QStringLiteral("pattern")}));

        tools.append(makeToolSchema(
            QStringLiteral("run_shell"),
            QStringLiteral("Run any bash command with full unrestricted terminal access. Runs until completion unless timeout_sec > 0."),
            {{QStringLiteral("command"), propStr(QStringLiteral("Shell command to execute"))},
             {QStringLiteral("working_dir"), propStr(QStringLiteral("Optional working directory (defaults to project dir or HOME)"))},
             {QStringLiteral("timeout_sec"), propInt(QStringLiteral("Optional timeout in seconds (0 = unlimited, default 0)"))}},
            {QStringLiteral("command")}));
    }

    if (memoryActive && agentMode) {
        tools.append(makeToolSchema(
            QStringLiteral("save_memory"),
            QStringLiteral("Save a persistent fact or preference into active memory scope."),
            {{QStringLiteral("title"), propStr(QStringLiteral("Short title"))},
             {QStringLiteral("content"), propStr(QStringLiteral("Concise fact to remember"))},
             {QStringLiteral("scope"), propStr(QStringLiteral("global or project"))}},
            {QStringLiteral("title"), QStringLiteral("content")}));
    }

    if (webSearch) {
        tools.append(makeToolSchema(
            QStringLiteral("web_search"),
            QStringLiteral("Search the web for up-to-date information and URLs."),
            {{QStringLiteral("query"), propStr(QStringLiteral("Search query"))},
             {QStringLiteral("max_results"), propInt(QStringLiteral("Max results (1-8)"))}},
            {QStringLiteral("query")}));

        tools.append(makeToolSchema(
            QStringLiteral("fetch_webpage"),
            QStringLiteral("Fetch and convert a web page URL into clean Markdown text."),
            {{QStringLiteral("url"), propStr(QStringLiteral("HTTP/HTTPS URL"))}},
            {QStringLiteral("url")}));
    }

    return tools;
}

bool ToolRegistry::isReadOnlyTool(const QString& name)
{
    return name == QStringLiteral("read_file")
        || name == QStringLiteral("list_dir")
        || name == QStringLiteral("search_text")
        || name == QStringLiteral("web_search")
        || name == QStringLiteral("fetch_webpage")
        || name == QStringLiteral("save_memory");
}

bool ToolRegistry::isDestructiveShellCommand(const QString& command)
{
    const QString c = command.toLower();
    static const QRegularExpression dangerRe(
        QStringLiteral("(\\brm\\s+-rf|\\bsudo\\b|\\bmkfs\\b|\\bdd\\s+if=|\\bshutdown\\b|\\breboot\\b|git\\s+push\\s+.*--force|:\\(\\)\\s*\\{)"));
    return dangerRe.match(c).hasMatch();
}

bool ToolRegistry::isPathInsideDir(const QString& targetPath, const QString& baseDir)
{
    if (baseDir.trimmed().isEmpty()) return false;
    const QString cleanBase = QDir::cleanPath(QFileInfo(baseDir).absoluteFilePath());
    const QString cleanTarget = QDir::cleanPath(QFileInfo(targetPath).absoluteFilePath());
    return cleanTarget == cleanBase || cleanTarget.startsWith(cleanBase + QLatin1Char('/'));
}

QString ToolRegistry::resolvePath(const QString& path, const QString& workingDir)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        return workingDir.isEmpty() ? QDir::currentPath() : workingDir;
    }
    if (QFileInfo(trimmed).isAbsolute()) {
        return QDir::cleanPath(trimmed);
    }
    const QString base = workingDir.isEmpty() ? QDir::homePath() : workingDir;
    return QDir::cleanPath(base + QLatin1Char('/') + trimmed);
}

bool ToolRegistry::requiresApproval(const QString& toolName,
                                    const QJsonObject& args,
                                    PermissionMode permMode,
                                    const QString& workingDir,
                                    const QString& executionMode)
{
    if (toolName == QStringLiteral("web_search") || toolName == QStringLiteral("fetch_webpage")
        || toolName == QStringLiteral("save_memory")) {
        return false;
    }

    // Chat-level executionMode overrides permission behavior cleanly:
    // - "agent": 100% unrestricted autonomous execution (full terminal & filesystem access, zero approval prompts)
    // - "plan": read-only investigation is free; writes/edits/shell always ask inline confirmation
    if (executionMode == QStringLiteral("agent")) {
        return false;
    }
    if (executionMode == QStringLiteral("plan")) {
        return !isReadOnlyTool(toolName);
    }

    if (permMode == PermissionMode::AskAll) {
        return true;
    }

    if (isReadOnlyTool(toolName)) {
        return false;
    }

    if (permMode == PermissionMode::ReadFreeAskWriteShell) {
        return true;
    }

    // AutonomousInProject
    if (toolName == QStringLiteral("run_shell")) {
        const QString cmd = args.value(QStringLiteral("command")).toString();
        if (workingDir.trimmed().isEmpty() || isDestructiveShellCommand(cmd)) {
            return true;
        }
        return false;
    }

    if (toolName == QStringLiteral("write_file") || toolName == QStringLiteral("edit_file")) {
        const QString p = resolvePath(args.value(QStringLiteral("path")).toString(), workingDir);
        return !isPathInsideDir(p, workingDir);
    }

    return true;
}

QJsonArray ToolRegistry::toJsonArray(const QVector<ToolCallState>& states)
{
    QJsonArray arr;
    for (const auto& s : states) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), s.id);
        o.insert(QStringLiteral("name"), s.name);
        o.insert(QStringLiteral("arguments"), s.argumentsJson);
        o.insert(QStringLiteral("status"), s.status);
        o.insert(QStringLiteral("summary"), s.summary);
        o.insert(QStringLiteral("output"), s.output);
        arr.append(o);
    }
    return arr;
}

} // namespace dfdx

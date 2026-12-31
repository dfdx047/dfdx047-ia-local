// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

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

QJsonObject propBool(const QString& desc)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                       {QStringLiteral("description"), desc}};
}
} // namespace

QJsonArray ToolRegistry::schemasFor(bool agentMode, bool webSearch, bool memoryActive, bool artifactsEnabled)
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

    if (artifactsEnabled) {
        tools.append(makeToolSchema(
            QStringLiteral("artifact"),
            QStringLiteral("Create, update, or surgically patch a versioned artifact (html, react, qml, svg, markdown, code, csv). For markdown session summaries, set session_summary=true so the single RESUMO_SESSAO.md file is updated in place. Pass file_path (e.g. README.md, RELEASE_EN.md) only when creating/updating specific .md files in the working folder."),
            {{QStringLiteral("action"), propStr(QStringLiteral("create | update | patch"))},
             {QStringLiteral("artifact_id"), propStr(QStringLiteral("Artifact ID (optional on create, required on update/patch)"))},
             {QStringLiteral("title"), propStr(QStringLiteral("Short descriptive title"))},
             {QStringLiteral("kind"), propStr(QStringLiteral("html | react | qml | svg | markdown | code | csv"))},
             {QStringLiteral("language"), propStr(QStringLiteral("Language or format tag (e.g. html, jsx, qml, svg, md, csv, cpp, py)"))},
             {QStringLiteral("file_path"), propStr(QStringLiteral("Optional target file path inside working dir for disk-synced markdown (e.g. README.md, RELEASE_PT.md, docs/GUIDE.md)"))},
             {QStringLiteral("session_summary"), propBool(QStringLiteral("Set true for session summaries to update the single canonical RESUMO_SESSAO.md file in the active folder without creating duplicates"))},
             {QStringLiteral("content"), propStr(QStringLiteral("Full content (for create or update)"))},
             {QStringLiteral("search"), propStr(QStringLiteral("Exact snippet to find (for patch)"))},
             {QStringLiteral("replace"), propStr(QStringLiteral("Replacement snippet (for patch)"))},
             {QStringLiteral("summary"), propStr(QStringLiteral("Short change summary"))}},
            {QStringLiteral("action")}));

        QJsonObject filesProp;
        filesProp.insert(QStringLiteral("type"), QStringLiteral("array"));
        filesProp.insert(QStringLiteral("description"), QStringLiteral("Optional list of {name, content} objects for multi-file .zip export"));

        tools.append(makeToolSchema(
            QStringLiteral("export_file"),
            QStringLiteral("Export a real file (.html, .svg, .png, .md, .txt, .csv, .json, .zip, .pdf, .docx, .xlsx, or source code) to the chat exports folder."),
            {{QStringLiteral("filename"), propStr(QStringLiteral("Target filename with extension (e.g. layout.html, chart.png, report.pdf, bundle.zip)"))},
             {QStringLiteral("format"), propStr(QStringLiteral("Optional format override (html, svg, png, md, txt, csv, json, zip, pdf, docx, xlsx)"))},
             {QStringLiteral("content"), propStr(QStringLiteral("File content (optional if artifact_id, source_path or files is provided)"))},
             {QStringLiteral("source_path"), propStr(QStringLiteral("Optional path to an existing file on disk (e.g. generated .png/.jpg/.webp) to attach/export directly"))},
             {QStringLiteral("artifact_id"), propStr(QStringLiteral("Optional existing artifact ID to export"))},
             {QStringLiteral("title"), propStr(QStringLiteral("Optional document or image title"))},
             {QStringLiteral("files"), filesProp}},
            {QStringLiteral("filename")}));

        if (agentMode) {
            tools.append(makeToolSchema(
                QStringLiteral("present_image"),
                QStringLiteral("Display a generated or edited local image (.png, .jpg, .jpeg, .webp) inline inside the chat bubble with Save As controls."),
                {{QStringLiteral("path"), propStr(QStringLiteral("Absolute or working-dir relative path to the image file on disk"))},
                 {QStringLiteral("title"), propStr(QStringLiteral("Optional short caption/title for the image"))}},
                {QStringLiteral("path")}));
        }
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
        || name == QStringLiteral("save_memory")
        || name == QStringLiteral("artifact")
        || name == QStringLiteral("export_file")
        || name == QStringLiteral("present_image");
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

QString ToolRegistry::truncateToolOutput(const QString& raw, int maxBytes)
{
    if (maxBytes <= 0) return raw;
    const QByteArray utf8 = raw.toUtf8();
    if (utf8.size() <= maxBytes) {
        return raw;
    }

    const int headBudget = qMax(256, (maxBytes * 60) / 100);
    const int tailBudget = qMax(256, maxBytes - headBudget);

    QByteArray headBytes = utf8.left(headBudget);
    // Avoid splitting a multi-byte UTF-8 sequence at the end of headBytes
    while (!headBytes.isEmpty() && (static_cast<unsigned char>(headBytes.back()) & 0xC0) == 0x80) {
        headBytes.chop(1);
    }
    if (!headBytes.isEmpty() && (static_cast<unsigned char>(headBytes.back()) & 0x80) != 0) {
        // Also trim leading byte of potentially incomplete multibyte char
        const unsigned char last = static_cast<unsigned char>(headBytes.back());
        if ((last & 0xE0) == 0xC0 || (last & 0xF0) == 0xE0 || (last & 0xF8) == 0xF0) {
            headBytes.chop(1);
        }
    }
    const int lastNl = headBytes.lastIndexOf('\n');
    if (lastNl > headBudget / 2) {
        headBytes.truncate(lastNl);
    }

    QByteArray tailBytes = utf8.right(tailBudget);
    while (!tailBytes.isEmpty() && (static_cast<unsigned char>(tailBytes.front()) & 0xC0) == 0x80) {
        tailBytes.remove(0, 1);
    }
    const int firstNl = tailBytes.indexOf('\n');
    if (firstNl >= 0 && firstNl < tailBudget / 2) {
        tailBytes.remove(0, firstNl + 1);
    }

    const int omittedBytes = qMax(0, utf8.size() - headBytes.size() - tailBytes.size());
    const QByteArray middle = utf8.mid(headBytes.size(), omittedBytes);
    const int omittedLines = middle.count('\n') + (omittedBytes > 0 ? 1 : 0);

    const QString notice = QStringLiteral(
        "\n\n[... saída truncada: %1 linhas (%2 KiB) omitidas para preservar contexto e fluidez da interface ...]\n\n")
        .arg(omittedLines)
        .arg(static_cast<double>(omittedBytes) / 1024.0, 0, 'f', 1);

    return QString::fromUtf8(headBytes) + notice + QString::fromUtf8(tailBytes);
}

bool ToolRegistry::requiresApproval(const QString& toolName,
                                    const QJsonObject& args,
                                    PermissionMode permMode,
                                    const QString& workingDir,
                                    const QString& executionMode)
{
    if (toolName == QStringLiteral("web_search") || toolName == QStringLiteral("fetch_webpage")
        || toolName == QStringLiteral("save_memory")
        || toolName == QStringLiteral("artifact")
        || toolName == QStringLiteral("export_file")
        || toolName == QStringLiteral("present_image")) {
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
        if (!s.meta.isEmpty()) {
            o.insert(QStringLiteral("meta"), s.meta);
        }
        arr.append(o);
    }
    return arr;
}

} // namespace dfdx

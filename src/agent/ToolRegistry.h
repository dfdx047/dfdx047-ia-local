// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/Database.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace dfdx {

struct ToolCallState {
    QString id;
    QString name;
    QString argumentsJson;
    QString status; // "running" | "awaiting_approval" | "done" | "error" | "denied"
    QString summary;
    QString output;
    QJsonObject meta; // optional structured card metadata (artifact / export_file)
};

class ToolRegistry {
public:
    static QJsonArray schemasFor(bool agentMode, bool webSearch, bool memoryActive, bool artifactsEnabled = true);
    static bool isReadOnlyTool(const QString& name);
    static bool isDestructiveShellCommand(const QString& command);
    static bool isPathInsideDir(const QString& targetPath, const QString& baseDir);
    static bool requiresApproval(const QString& toolName,
                                 const QJsonObject& args,
                                 PermissionMode permMode,
                                 const QString& workingDir,
                                 const QString& executionMode = QString());

    static QString resolvePath(const QString& path, const QString& workingDir);
    static QString truncateToolOutput(const QString& raw, int maxBytes = 12 * 1024);
    static QJsonArray toJsonArray(const QVector<ToolCallState>& states);
};

} // namespace dfdx

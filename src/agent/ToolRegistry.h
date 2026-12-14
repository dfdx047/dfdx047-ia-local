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
};

class ToolRegistry {
public:
    static QJsonArray schemasFor(bool agentMode, bool webSearch, bool memoryActive);
    static bool isReadOnlyTool(const QString& name);
    static bool isDestructiveShellCommand(const QString& command);
    static bool isPathInsideDir(const QString& targetPath, const QString& baseDir);
    static bool requiresApproval(const QString& toolName,
                                 const QJsonObject& args,
                                 PermissionMode permMode,
                                 const QString& workingDir,
                                 const QString& executionMode = QString());

    static QString resolvePath(const QString& path, const QString& workingDir);
    static QJsonArray toJsonArray(const QVector<ToolCallState>& states);
};

} // namespace dfdx

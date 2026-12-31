// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/Database.h"

#include <QAbstractListModel>
#include <QVector>

namespace dfdx {

class MessageModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        RoleRole,
        ContentRole,
        ReasoningRole,
        AttachmentsRole,
        ToolCallsRole,
        SourcesRole,
        SegmentsRole,
        PromptTokensRole,
        CompletionTokensRole,
        TokPerSecRole,
        ElapsedMsRole,
        IsStreamingRole,
        StatusRole
    };

    explicit MessageModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setMessages(const QVector<MessageRecord>& msgs);
    int appendMessage(const MessageRecord& msg, bool streaming = false);
    void appendReasoningDelta(int row, const QString& delta);
    void appendContentDelta(int row, const QString& delta);
    void appendStreamDeltas(int row,
                            const QString& reasoningDelta,
                            const QString& contentDelta,
                            const QString& segmentsJson = QString());
    void setToolCallsJson(int row, const QString& json);
    void setSourcesJson(int row, const QString& json);
    void setSegmentsJson(int row, const QString& json);
    void setStreamingState(int row, bool streaming, const QString& status = QString());
    void finishStreaming(int row, int promptTokens, int completionTokens, double tokPerSec, qint64 elapsedMs,
                         const QString& status = QStringLiteral("done"));
    void updateMessageRecord(int row, const MessageRecord& rec);
    void removeFromRow(int startRow);
    void clear();

    MessageRecord recordAt(int row) const;
    int findRowById(int64_t id) const;

private:
    struct Item {
        MessageRecord rec;
        bool streaming = false;
    };
    QVector<Item> m_items;
};

} // namespace dfdx

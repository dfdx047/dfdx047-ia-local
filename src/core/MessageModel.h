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
        PromptTokensRole,
        CompletionTokensRole,
        TokPerSecRole,
        ElapsedMsRole,
        IsStreamingRole
    };

    explicit MessageModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setMessages(const QVector<MessageRecord>& msgs);
    int appendMessage(const MessageRecord& msg, bool streaming = false);
    void appendReasoningDelta(int row, const QString& delta);
    void appendContentDelta(int row, const QString& delta);
    void setToolCallsJson(int row, const QString& json);
    void setSourcesJson(int row, const QString& json);
    void finishStreaming(int row, int promptTokens, int completionTokens, double tokPerSec, qint64 elapsedMs);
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

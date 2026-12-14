#include "core/MessageModel.h"

namespace dfdx {

MessageModel::MessageModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int MessageModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid()) return 0;
    return m_items.size();
}

QVariant MessageModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const auto& it = m_items.at(index.row());
    switch (role) {
        case IdRole: return static_cast<qint64>(it.rec.id);
        case RoleRole: return it.rec.role;
        case ContentRole: return it.rec.content;
        case ReasoningRole: return it.rec.reasoningContent;
        case AttachmentsRole: return it.rec.attachmentsJson;
        case ToolCallsRole: return it.rec.toolCallsJson;
        case SourcesRole: return it.rec.sourcesJson;
        case PromptTokensRole: return it.rec.promptTokens;
        case CompletionTokensRole: return it.rec.completionTokens;
        case TokPerSecRole: return it.rec.tokPerSec;
        case ElapsedMsRole: return static_cast<qint64>(it.rec.elapsedMs);
        case IsStreamingRole: return it.streaming;
        default: return {};
    }
}

QHash<int, QByteArray> MessageModel::roleNames() const
{
    return {
        {IdRole, "msgId"},
        {RoleRole, "role"},
        {ContentRole, "content"},
        {ReasoningRole, "reasoningContent"},
        {AttachmentsRole, "attachmentsJson"},
        {ToolCallsRole, "toolCallsJson"},
        {SourcesRole, "sourcesJson"},
        {PromptTokensRole, "promptTokens"},
        {CompletionTokensRole, "completionTokens"},
        {TokPerSecRole, "tokPerSec"},
        {ElapsedMsRole, "elapsedMs"},
        {IsStreamingRole, "isStreaming"}
    };
}

void MessageModel::setMessages(const QVector<MessageRecord>& msgs)
{
    beginResetModel();
    m_items.clear();
    m_items.reserve(msgs.size());
    for (const auto& m : msgs) {
        m_items.append({m, false});
    }
    endResetModel();
}

int MessageModel::appendMessage(const MessageRecord& msg, bool streaming)
{
    const int row = m_items.size();
    beginInsertRows(QModelIndex(), row, row);
    m_items.append({msg, streaming});
    endInsertRows();
    return row;
}

void MessageModel::appendReasoningDelta(int row, const QString& delta)
{
    if (row < 0 || row >= m_items.size()) return;
    m_items[row].rec.reasoningContent += delta;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {ReasoningRole});
}

void MessageModel::appendContentDelta(int row, const QString& delta)
{
    if (row < 0 || row >= m_items.size()) return;
    m_items[row].rec.content += delta;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {ContentRole});
}

void MessageModel::setToolCallsJson(int row, const QString& json)
{
    if (row < 0 || row >= m_items.size()) return;
    m_items[row].rec.toolCallsJson = json;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {ToolCallsRole});
}

void MessageModel::setSourcesJson(int row, const QString& json)
{
    if (row < 0 || row >= m_items.size()) return;
    m_items[row].rec.sourcesJson = json;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {SourcesRole});
}

void MessageModel::finishStreaming(int row, int promptTokens, int completionTokens, double tokPerSec, qint64 elapsedMs)
{
    if (row < 0 || row >= m_items.size()) return;
    auto& it = m_items[row];
    it.streaming = false;
    it.rec.promptTokens = promptTokens;
    it.rec.completionTokens = completionTokens;
    it.rec.tokPerSec = tokPerSec;
    it.rec.elapsedMs = elapsedMs;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {PromptTokensRole, CompletionTokensRole, TokPerSecRole, ElapsedMsRole, IsStreamingRole});
}

void MessageModel::updateMessageRecord(int row, const MessageRecord& rec)
{
    if (row < 0 || row >= m_items.size()) return;
    m_items[row].rec = rec;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx);
}

void MessageModel::removeFromRow(int startRow)
{
    if (startRow < 0 || startRow >= m_items.size()) return;
    beginRemoveRows(QModelIndex(), startRow, m_items.size() - 1);
    m_items.resize(startRow);
    endRemoveRows();
}

void MessageModel::clear()
{
    beginResetModel();
    m_items.clear();
    endResetModel();
}

MessageRecord MessageModel::recordAt(int row) const
{
    if (row < 0 || row >= m_items.size()) return {};
    return m_items.at(row).rec;
}

int MessageModel::findRowById(int64_t id) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).rec.id == id) return i;
    }
    return -1;
}

} // namespace dfdx

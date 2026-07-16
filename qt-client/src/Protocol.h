#ifndef CHAT_GUI_CLIENT_PROTOCOL_H
#define CHAT_GUI_CLIENT_PROTOCOL_H

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QtGlobal>

namespace Protocol
{

QByteArray buildRegister(const QString& username,
                         const QString& displayName,
                         const QString& password);
QByteArray buildLogin(const QString& username, const QString& password);
QByteArray buildAuthenticate(const QString& token);
QByteArray buildLogout();
QByteArray buildUsersRequest();
QByteArray buildPrivateMessage(const QString& target,
                               const QString& message,
                               const QString& clientMessageId = QString(),
                               qint64 replyToMessageId = 0);
QByteArray buildCreateRoom(const QString& room);
QByteArray buildJoinRoom(const QString& room);
QByteArray buildLeaveRoom(const QString& room);
QByteArray buildRoomMessage(const QString& room,
                            const QString& message,
                            const QString& clientMessageId = QString(),
                            qint64 replyToMessageId = 0);
QByteArray buildMessageReceipt(qint64 messageId, bool read);
QByteArray buildRecallMessage(qint64 messageId);
QByteArray buildPrivateHistoryRequest(const QString& peer, int limit);
QByteArray buildRoomHistoryRequest(const QString& room, int limit);
QByteArray buildHistorySearchRequest(const QString& conversationType,
                                     const QString& conversationId,
                                     const QString& query,
                                     int limit,
                                     qint64 beforeMessageId = 0);

QJsonObject parseJsonLine(const QByteArray& line, QString* errorMessage = nullptr);
QString stringValue(const QJsonObject& object, const QString& key);
qint64 int64Value(const QJsonObject& object, const QString& key, qint64 fallback = 0);
bool boolValue(const QJsonObject& object, const QString& key);

}  // namespace Protocol

#endif  // CHAT_GUI_CLIENT_PROTOCOL_H

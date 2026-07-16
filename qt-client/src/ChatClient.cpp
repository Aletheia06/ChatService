#include "ChatClient.h"

#include "Protocol.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QUuid>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QTimer>

ChatClient::ChatClient(QObject* parent)
  : QObject(parent),
    socket_(new QSslSocket(this)),
    registrationPending_(false),
    loggedIn_(false),
    tlsFailureReported_(false)
{
  connect(socket_, &QSslSocket::encrypted, this, &ChatClient::onEncrypted);
  connect(socket_, &QSslSocket::disconnected, this, &ChatClient::onDisconnected);
  connect(socket_, &QSslSocket::readyRead, this, &ChatClient::onReadyRead);
  connect(socket_, &QSslSocket::errorOccurred, this, &ChatClient::onSocketError);
  connect(socket_, &QSslSocket::sslErrors, this, &ChatClient::onSslErrors);
}

QString ChatClient::username() const
{
  return currentUsername_;
}

bool ChatClient::isLoggedIn() const
{
  return loggedIn_;
}

void ChatClient::connectToServer(const QString& host,
                                 quint16 port,
                                 const QString& caCertificatePath)
{
  serverHost_ = host;
  serverPort_ = port;
  caCertificatePath_ = caCertificatePath;
  manualDisconnect_ = false;
  buffer_.clear();
  resetLoginState();
  tlsFailureReported_ = false;

  if (socket_->state() != QAbstractSocket::UnconnectedState)
  {
    socket_->abort();
  }

  QSslConfiguration sslConfiguration = QSslConfiguration::defaultConfiguration();
  sslConfiguration.setPeerVerifyMode(QSslSocket::VerifyPeer);

  if (!caCertificatePath.isEmpty())
  {
    const QList<QSslCertificate> testAuthorities =
        QSslCertificate::fromPath(caCertificatePath);
    if (testAuthorities.isEmpty())
    {
      tlsFailureReported_ = true;
      emit connectionError("TLS CA certificate could not be loaded");
      return;
    }

    QList<QSslCertificate> authorities = sslConfiguration.caCertificates();
    authorities.append(testAuthorities);
    sslConfiguration.setCaCertificates(authorities);
  }

  socket_->setSslConfiguration(sslConfiguration);
  socket_->setPeerVerifyName(host);
  socket_->connectToHostEncrypted(host, port);
}

void ChatClient::disconnectFromServer()
{
  manualDisconnect_ = true;
  reconnecting_ = false;
  if (socket_->state() == QAbstractSocket::UnconnectedState)
  {
    return;
  }
  socket_->disconnectFromHost();
}

void ChatClient::registerUser(const QString& username,
                              const QString& displayName,
                              const QString& password)
{
  registrationPending_ = true;
  sendLine(Protocol::buildRegister(username, displayName, password));
}

void ChatClient::login(const QString& username, const QString& password)
{
  pendingLoginUsername_ = username;
  sendLine(Protocol::buildLogin(username, password));
}

void ChatClient::logout()
{
  sendLine(Protocol::buildLogout());
}

void ChatClient::requestUsers()
{
  sendLine(Protocol::buildUsersRequest());
}

QString ChatClient::sendPrivateMessage(const QString& target,
                                       const QString& message,
                                       qint64 replyToMessageId)
{
  qDebug() << "ChatClient sending private message to target:" << target;
  const QString clientMessageId =
      QUuid::createUuid().toString(QUuid::WithoutBraces);
  pendingMessageOwner_ = currentUsername_;
  const QByteArray line = Protocol::buildPrivateMessage(target,
                                                        message,
                                                        clientMessageId,
                                                        replyToMessageId);
  pendingMessages_.insert(clientMessageId, line);
  sendLine(line);
  return clientMessageId;
}

void ChatClient::createRoom(const QString& room)
{
  sendLine(Protocol::buildCreateRoom(room));
}

void ChatClient::joinRoom(const QString& room)
{
  sendLine(Protocol::buildJoinRoom(room));
}

void ChatClient::leaveRoom(const QString& room)
{
  sendLine(Protocol::buildLeaveRoom(room));
}

QString ChatClient::sendRoomMessage(const QString& room,
                                    const QString& message,
                                    qint64 replyToMessageId)
{
  const QString clientMessageId =
      QUuid::createUuid().toString(QUuid::WithoutBraces);
  pendingMessageOwner_ = currentUsername_;
  const QByteArray line = Protocol::buildRoomMessage(room,
                                                     message,
                                                     clientMessageId,
                                                     replyToMessageId);
  pendingMessages_.insert(clientMessageId, line);
  sendLine(line);
  return clientMessageId;
}

void ChatClient::recallMessage(qint64 messageId)
{
  if (messageId > 0)
  {
    sendLine(Protocol::buildRecallMessage(messageId));
  }
}

void ChatClient::markMessageRead(qint64 messageId)
{
  if (messageId > 0)
  {
    sendLine(Protocol::buildMessageReceipt(messageId, true));
  }
}

void ChatClient::requestPrivateHistory(const QString& peer, int limit)
{
  sendLine(Protocol::buildPrivateHistoryRequest(peer, limit));
}

void ChatClient::requestRoomHistory(const QString& room, int limit)
{
  sendLine(Protocol::buildRoomHistoryRequest(room, limit));
}

void ChatClient::requestHistorySearch(const QString& conversationType,
                                      const QString& conversationId,
                                      const QString& query,
                                      int limit,
                                      qint64 beforeMessageId)
{
  sendLine(Protocol::buildHistorySearchRequest(conversationType,
                                               conversationId,
                                               query,
                                               limit,
                                               beforeMessageId));
}

void ChatClient::onEncrypted()
{
  if (reconnecting_ && !sessionToken_.isEmpty())
  {
    sendLine(Protocol::buildAuthenticate(sessionToken_));
  }
  else
  {
    emit connected();
  }
}

void ChatClient::onDisconnected()
{
  const bool shouldReconnect = !manualDisconnect_ && !sessionToken_.isEmpty();
  resetLoginState();
  buffer_.clear();
  emit disconnected();
  if (shouldReconnect)
  {
    QTimer::singleShot(1000, this, [this]() {
      if (!manualDisconnect_ && !sessionToken_.isEmpty() &&
          socket_->state() == QAbstractSocket::UnconnectedState)
      {
        reconnecting_ = true;
        connectToServer(serverHost_, serverPort_, caCertificatePath_);
      }
    });
  }
}

void ChatClient::onReadyRead()
{
  buffer_.append(socket_->readAll());

  while (true)
  {
    const qsizetype newline = buffer_.indexOf('\n');
    if (newline < 0)
    {
      break;
    }

    const QByteArray line = buffer_.left(newline);
    buffer_.remove(0, newline + 1);
    if (!line.trimmed().isEmpty())
    {
      handleLine(line);
    }
  }
}

void ChatClient::onSocketError(QAbstractSocket::SocketError)
{
  if (tlsFailureReported_)
  {
    return;
  }
  emit connectionError(socket_->errorString());
  if (!pendingLoginUsername_.isEmpty() && !loggedIn_)
  {
    emit loginFailed(socket_->errorString());
  }
}

void ChatClient::onSslErrors(const QList<QSslError>& errors)
{
  QStringList messages;
  for (const QSslError& error : errors)
  {
    messages.append(error.errorString());
  }

  tlsFailureReported_ = true;
  emit connectionError("TLS certificate validation failed: " + messages.join("; "));
  socket_->abort();
}

void ChatClient::sendLine(const QByteArray& line)
{
  if (socket_->state() != QAbstractSocket::ConnectedState)
  {
    emit connectionError("Socket is not connected");
    return;
  }

  socket_->write(line);
}

void ChatClient::handleLine(const QByteArray& line)
{
  QString error;
  const QJsonObject object = Protocol::parseJsonLine(line, &error);
  if (!error.isEmpty())
  {
    emit errorMessage("Invalid JSON from server: " + error);
    return;
  }

  handleObject(object);
}

void ChatClient::handleObject(const QJsonObject& object)
{
  const QString type = Protocol::stringValue(object, "type");

  if (type == "register_result")
  {
    registrationPending_ = false;
    if (Protocol::stringValue(object, "success") == "true")
    {
      emit registrationSucceeded();
    }
    else
    {
      emit registrationFailed(Protocol::stringValue(object, "message"));
    }
    return;
  }

  if (type == "login_result")
  {
    if (Protocol::stringValue(object, "success") != "true")
    {
      pendingLoginUsername_.clear();
      emit loginFailed(Protocol::stringValue(object, "message"));
      return;
    }
    const bool restoredConnection = reconnecting_;
    const QString restoredUsername = Protocol::stringValue(object, "username");
    if (!pendingMessageOwner_.isEmpty() &&
        pendingMessageOwner_ != restoredUsername)
    {
      pendingMessages_.clear();
    }
    currentUsername_ = restoredUsername;
    sessionToken_ = Protocol::stringValue(object, "token");
    pendingMessageOwner_ = currentUsername_;
    pendingLoginUsername_.clear();
    loggedIn_ = true;
    reconnecting_ = false;
    if (restoredConnection)
    {
      emit sessionRestored();
    }
    else
    {
      emit loginSucceeded(currentUsername_);
    }
    for (const QByteArray& line : pendingMessages_)
    {
      sendLine(line);
    }
    return;
  }

  if (type == "logout_result")
  {
    pendingMessages_.clear();
    pendingMessageOwner_.clear();
    sessionToken_.clear();
    reconnecting_ = false;
    resetLoginState();
    emit infoMessage("logged out");
    return;
  }

  if (type == "ok")
  {
    const QString message = Protocol::stringValue(object, "message");
    if (Protocol::stringValue(object, "action") == "message_ack")
    {
      const QString clientMessageId =
          Protocol::stringValue(object, "client_message_id");
      pendingMessages_.remove(clientMessageId);
      emit messageAcknowledged(
          clientMessageId,
          Protocol::int64Value(object, "id"),
          Protocol::int64Value(object, "created_at"),
          static_cast<int>(Protocol::int64Value(object,
                                                "delivered_device_count")),
          Protocol::boolValue(object, "read"));
      return;
    }
    qDebug() << "ChatClient received ok response:" << message;
    if (message.startsWith("logged in as "))
    {
      currentUsername_ = message.mid(QString("logged in as ").size());
      pendingLoginUsername_.clear();
      loggedIn_ = true;
      emit loginSucceeded(currentUsername_);
      return;
    }

    if (message == "logged out")
    {
      pendingMessages_.clear();
      pendingMessageOwner_.clear();
      sessionToken_.clear();
      reconnecting_ = false;
      resetLoginState();
    }

    emit infoMessage(message);
    return;
  }

  if (type == "error")
  {
    const QString message = Protocol::stringValue(object, "message");
    if (reconnecting_)
    {
      reconnecting_ = false;
      sessionToken_.clear();
      manualDisconnect_ = true;
      const QList<QString> pendingIds = pendingMessages_.keys();
      pendingMessages_.clear();
      pendingMessageOwner_.clear();
      for (const QString& clientMessageId : pendingIds)
      {
        emit messageRejected(clientMessageId);
      }
    }
    if (Protocol::stringValue(object, "action") == "message_rejected")
    {
      const QString clientMessageId =
          Protocol::stringValue(object, "client_message_id");
      pendingMessages_.remove(clientMessageId);
      emit messageRejected(clientMessageId);
    }
    if (registrationPending_)
    {
      registrationPending_ = false;
      emit registrationFailed(message);
    }
    if (!pendingLoginUsername_.isEmpty() && !loggedIn_)
    {
      pendingLoginUsername_.clear();
      emit loginFailed(message);
    }
    emit errorMessage(message);
    return;
  }

  if (type == "users")
  {
    handleUsers(Protocol::stringValue(object, "users"));
    return;
  }

  if (type == "private")
  {
    const QString from = Protocol::stringValue(object, "from");
    const QString message = Protocol::stringValue(object, "message");
    const qint64 id = Protocol::int64Value(object, "id");
    const qint64 createdAt = Protocol::int64Value(object, "created_at");
    if (id > 0 && from != currentUsername_)
    {
      sendLine(Protocol::buildMessageReceipt(id, false));
    }
    qDebug() << "ChatClient received private event from:" << from;
    emit privateMessageReceived(from, message, id, createdAt, object);
    return;
  }

  if (type == "room")
  {
    const QString from = Protocol::stringValue(object, "from");
    const qint64 id = Protocol::int64Value(object, "id");
    if (id > 0 && from != currentUsername_)
    {
      sendLine(Protocol::buildMessageReceipt(id, false));
    }
    emit roomMessageReceived(Protocol::stringValue(object, "room"),
                             from,
                             Protocol::stringValue(object, "message"),
                             id,
                             Protocol::int64Value(object, "created_at"),
                             object);
    return;
  }

  if (type == "message_receipt")
  {
    emit messageReceiptReceived(
        Protocol::int64Value(object, "message_id"),
        static_cast<int>(Protocol::int64Value(object,
                                              "delivered_device_count")),
        Protocol::boolValue(object, "read"));
    return;
  }

  if (type == "message_recalled")
  {
    emit messageRecalled(Protocol::int64Value(object, "message_id"),
                         Protocol::int64Value(object, "recalled_at"));
    return;
  }

  if (type == "history_private_result")
  {
    const QJsonValue messages = object.value("messages");
    if (!messages.isArray())
    {
      emit errorMessage("Invalid private history response");
      return;
    }
    emit privateHistoryReceived(Protocol::stringValue(object, "peer"),
                                messages.toArray());
    return;
  }

  if (type == "history_room_result")
  {
    const QJsonValue messages = object.value("messages");
    if (!messages.isArray())
    {
      emit errorMessage("Invalid room history response");
      return;
    }
    emit roomHistoryReceived(Protocol::stringValue(object, "room"),
                             messages.toArray());
    return;
  }

  if (type == "search_history_result")
  {
    const QJsonValue messages = object.value("messages");
    if (!messages.isArray())
    {
      emit errorMessage("Invalid history search response");
      return;
    }
    emit historySearchReceived(
        Protocol::stringValue(object, "conversation_type"),
        Protocol::stringValue(object, "conversation_id"),
        Protocol::stringValue(object, "query"),
        messages.toArray(),
        Protocol::boolValue(object, "has_more"),
        Protocol::int64Value(object, "next_before_message_id"));
    return;
  }

  emit errorMessage("Unknown server message type: " + type);
}

void ChatClient::handleUsers(const QString& users)
{
  QStringList result;
  const QStringList parts = users.split(',', Qt::SkipEmptyParts);
  for (const QString& part : parts)
  {
    const QString user = part.trimmed();
    if (!user.isEmpty() && user != currentUsername_)
    {
      result.append(user);
    }
  }

  emit usersUpdated(result);
}

void ChatClient::resetLoginState()
{
  pendingLoginUsername_.clear();
  registrationPending_ = false;
  currentUsername_.clear();
  loggedIn_ = false;
}

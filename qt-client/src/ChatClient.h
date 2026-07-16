#ifndef CHAT_GUI_CLIENT_CHATCLIENT_H
#define CHAT_GUI_CLIENT_CHATCLIENT_H

#include <QAbstractSocket>
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSslError>
#include <QSslSocket>
#include <QString>
#include <QStringList>

class ChatClient : public QObject
{
  Q_OBJECT

 public:
  explicit ChatClient(QObject* parent = nullptr);

  QString username() const;
  bool isLoggedIn() const;

 public slots:
  void connectToServer(const QString& host,
                       quint16 port,
                       const QString& caCertificatePath = QString());
  void disconnectFromServer();
  void registerUser(const QString& username,
                    const QString& displayName,
                    const QString& password);
  void login(const QString& username, const QString& password);
  void logout();
  void requestUsers();
  void sendPrivateMessage(const QString& target, const QString& message);
  void createRoom(const QString& room);
  void joinRoom(const QString& room);
  void leaveRoom(const QString& room);
  void sendRoomMessage(const QString& room, const QString& message);
  void requestPrivateHistory(const QString& peer, int limit);
  void requestRoomHistory(const QString& room, int limit);

 signals:
  void connected();
  void disconnected();
  void connectionError(const QString& message);
  void loginSucceeded(const QString& username);
  void loginFailed(const QString& message);
  void registrationSucceeded();
  void registrationFailed(const QString& message);
  void infoMessage(const QString& message);
  void errorMessage(const QString& message);
  void usersUpdated(const QStringList& users);
  void privateMessageReceived(const QString& from, const QString& message, qint64 id, qint64 createdAt);
  void roomMessageReceived(const QString& room, const QString& from, const QString& message, qint64 id, qint64 createdAt);
  void privateHistoryReceived(const QString& peer, const QJsonArray& messages);
  void roomHistoryReceived(const QString& room, const QJsonArray& messages);

 private slots:
  void onEncrypted();
  void onDisconnected();
  void onReadyRead();
  void onSocketError(QAbstractSocket::SocketError error);
  void onSslErrors(const QList<QSslError>& errors);

 private:
  void sendLine(const QByteArray& line);
  void handleLine(const QByteArray& line);
  void handleObject(const QJsonObject& object);
  void handleUsers(const QString& users);
  void resetLoginState();

  QSslSocket* socket_;
  QByteArray buffer_;
  QString pendingLoginUsername_;
  bool registrationPending_;
  QString currentUsername_;
  bool loggedIn_;
  bool tlsFailureReported_;
};

#endif  // CHAT_GUI_CLIENT_CHATCLIENT_H

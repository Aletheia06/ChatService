#ifndef CHATSERVICE_SERVER_CHATSERVER_H
#define CHATSERVICE_SERVER_CHATSERVER_H

#include "server/CallManager.h"
#include "server/ChatSession.h"
#include "server/ServerMetrics.h"
#include "server/ChatStorage.h"
#include "server/UserManager.h"
#include "server/services/AuthService.h"
#include "server/services/FriendService.h"

#include "muduo/net/TcpServer.h"

#include <mutex>
#include <string>

namespace chatservice
{

class ChatServer
{
 public:
  ChatServer(muduo::net::EventLoop* loop,
             const muduo::net::InetAddress& listenAddr);

  bool initStorage(const std::string& dbPath);
  void start();

  void registerUser(const ChatSessionPtr& session,
                    const std::string& username,
                    const std::string& displayName,
                    const std::string& password);
  void login(const ChatSessionPtr& session,
             const std::string& username,
             const std::string& password);
  void authenticate(const ChatSessionPtr& session,
                    const std::string& token,
                    bool validationOnly);
  void logout(const ChatSessionPtr& session, bool notifyClient);
  void sendSessions(const ChatSessionPtr& session);
  void revokeSession(const ChatSessionPtr& session,
                     const std::string& sessionId);
  void revokeOtherSessions(const ChatSessionPtr& session);
  void changePassword(const ChatSessionPtr& session,
                      const std::string& oldPassword,
                      const std::string& newPassword);
  void sendOnlineUsers(const ChatSessionPtr& session);
  void sendFriends(const ChatSessionPtr& session);
  void searchUsers(const ChatSessionPtr& session, const std::string& query);
  void sendFriendRequests(const ChatSessionPtr& session);
  void sendFriendRequest(const ChatSessionPtr& session,
                         const std::string& target);
  void respondToFriendRequest(const ChatSessionPtr& session,
                              const std::string& requestId,
                              bool accept);
  void removeFriend(const ChatSessionPtr& session,
                    const std::string& target);
  void sendBlockedUsers(const ChatSessionPtr& session);
  void blockUser(const ChatSessionPtr& session,
                 const std::string& target);
  void unblockUser(const ChatSessionPtr& session,
                   const std::string& target);
  void sendPrivate(const ChatSessionPtr& session,
                   const std::string& target,
                   const std::string& message,
                   const std::string& clientMessageId,
                   const std::string& replyToMessageId);
  void registerFile(const ChatSessionPtr& session,
                    const JsonObject& request);
  void authorizeFileDownload(const ChatSessionPtr& session,
                             const JsonObject& request);
  void sendFileMessage(const ChatSessionPtr& session,
                       const std::string& target,
                       const std::string& fileId,
                       const std::string& clientMessageId);
  void createRoom(const ChatSessionPtr& session, const std::string& room);
  void joinRoom(const ChatSessionPtr& session, const std::string& room);
  void leaveRoom(const ChatSessionPtr& session, const std::string& room);
  void sendRoomMessage(const ChatSessionPtr& session,
                       const std::string& room,
                       const std::string& message,
                       const std::string& clientMessageId,
                       const std::string& replyToMessageId);
  void updateMessageReceipt(const ChatSessionPtr& session,
                            const std::string& messageId,
                            bool read);
  void recallMessage(const ChatSessionPtr& session,
                     const std::string& messageId);
  void sendPrivateHistory(const ChatSessionPtr& session,
                          const std::string& peer,
                          const std::string& limitText,
                          const std::string& beforeText);
  void sendRoomHistory(const ChatSessionPtr& session,
                       const std::string& room,
                       const std::string& limitText,
                       const std::string& beforeText);
  void searchHistory(const ChatSessionPtr& session,
                     const std::string& conversationType,
                     const std::string& conversationId,
                     const std::string& query,
                     const std::string& limitText,
                     const std::string& beforeMessageIdText);
  void handleCallRequest(const ChatSessionPtr& session,
                         const JsonObject& request);

 private:
  void onConnection(const muduo::net::TcpConnectionPtr& connection);
  void onMessage(const muduo::net::TcpConnectionPtr& connection,
                 muduo::net::Buffer* buffer,
                 muduo::Timestamp receiveTime);

  ChatSessionPtr findSession(const muduo::net::TcpConnectionPtr& connection);
  bool requireLoggedIn(const ChatSessionPtr& session, std::string* username);
  bool bindAuthenticatedSession(const ChatSessionPtr& session,
                                const User& user,
                                const std::string& token,
                                std::string* error);
  void clearAuthenticatedSessionLocked(const ChatSessionPtr& session);
  void disconnectSessionIdLocked(const std::string& username,
                                 const std::string& sessionId,
                                 const std::string& reason);
  void disconnectOtherSessionsLocked(const std::string& username,
                                     const std::string& currentSessionId,
                                     const std::string& reason);
  void notifyFriendPresence(const std::string& username, bool online);
  void sendToUser(const std::string& username, const JsonObject& event);
  int64_t requestLatencyMicros(const JsonObject& request,
                               muduo::Timestamp receiveTime) const;
  void printPerformanceStats();

  muduo::net::EventLoop* loop_;
  muduo::net::TcpServer server_;
  UserManager userManager_;
  CallManager callManager_;
  ChatStorage storage_;
  AuthService authService_;
  FriendService friendService_;
  std::mutex authStateMutex_;
  std::recursive_mutex accessControlMutex_;
  std::string internalSecret_;
  ServerMetrics metrics_;
};

}  // namespace chatservice

#endif  // CHATSERVICE_SERVER_CHATSERVER_H

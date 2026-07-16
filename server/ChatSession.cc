#include "server/ChatSession.h"

#include "common/Protocol.h"
#include "server/ChatServer.h"

namespace chatservice
{
namespace
{

std::string fieldOrEmpty(const JsonObject& object, const std::string& key)
{
  const JsonObject::const_iterator it = object.find(key);
  if (it == object.end())
  {
    return std::string();
  }
  return it->second;
}

}  // namespace

ChatSession::ChatSession(ChatServer* server,
                         const muduo::net::TcpConnectionPtr& connection)
  : server_(server),
    connection_(connection)
{
}

void ChatSession::handleRequest(const JsonObject& request)
{
  const std::string type = fieldOrEmpty(request, "type");

  if (type == "register")
  {
    server_->registerUser(shared_from_this(),
                          fieldOrEmpty(request, "username"),
                          fieldOrEmpty(request, "display_name"),
                          fieldOrEmpty(request, "password"));
  }
  else if (type == "login")
  {
    server_->login(shared_from_this(),
                   fieldOrEmpty(request, "username"),
                   fieldOrEmpty(request, "password"));
  }
  else if (type == "authenticate" || type == "validate_session")
  {
    server_->authenticate(shared_from_this(),
                          fieldOrEmpty(request, "token"),
                          type == "validate_session");
  }
  else if (type == "logout")
  {
    server_->logout(shared_from_this(), true);
  }
  else if (type == "list_sessions")
  {
    server_->sendSessions(shared_from_this());
  }
  else if (type == "revoke_session")
  {
    server_->revokeSession(shared_from_this(),
                           fieldOrEmpty(request, "session_id"));
  }
  else if (type == "revoke_other_sessions")
  {
    server_->revokeOtherSessions(shared_from_this());
  }
  else if (type == "change_password")
  {
    server_->changePassword(shared_from_this(),
                            fieldOrEmpty(request, "old_password"),
                            fieldOrEmpty(request, "new_password"));
  }
  else if (type == "users")
  {
    server_->sendOnlineUsers(shared_from_this());
  }
  else if (type == "friends")
  {
    server_->sendFriends(shared_from_this());
  }
  else if (type == "search_user")
  {
    server_->searchUsers(shared_from_this(), fieldOrEmpty(request, "query"));
  }
  else if (type == "friend_requests")
  {
    server_->sendFriendRequests(shared_from_this());
  }
  else if (type == "send_friend_request")
  {
    server_->sendFriendRequest(shared_from_this(),
                               fieldOrEmpty(request, "target"));
  }
  else if (type == "accept_friend_request" ||
           type == "reject_friend_request")
  {
    server_->respondToFriendRequest(
        shared_from_this(),
        fieldOrEmpty(request, "request_id"),
        type == "accept_friend_request");
  }
  else if (type == "remove_friend")
  {
    server_->removeFriend(shared_from_this(),
                          fieldOrEmpty(request, "target"));
  }
  else if (type == "blocked_users")
  {
    server_->sendBlockedUsers(shared_from_this());
  }
  else if (type == "block_user")
  {
    server_->blockUser(shared_from_this(), fieldOrEmpty(request, "target"));
  }
  else if (type == "unblock_user")
  {
    server_->unblockUser(shared_from_this(), fieldOrEmpty(request, "target"));
  }
  else if (type == "private")
  {
    server_->sendPrivate(shared_from_this(),
                         fieldOrEmpty(request, "target"),
                         fieldOrEmpty(request, "message"),
                         fieldOrEmpty(request, "client_message_id"),
                         fieldOrEmpty(request, "reply_to_message_id"));
  }
  else if (type == "create_room")
  {
    server_->createRoom(shared_from_this(), fieldOrEmpty(request, "room"));
  }
  else if (type == "join")
  {
    server_->joinRoom(shared_from_this(), fieldOrEmpty(request, "room"));
  }
  else if (type == "leave")
  {
    server_->leaveRoom(shared_from_this(), fieldOrEmpty(request, "room"));
  }
  else if (type == "room_msg")
  {
    server_->sendRoomMessage(shared_from_this(),
                             fieldOrEmpty(request, "room"),
                             fieldOrEmpty(request, "message"),
                             fieldOrEmpty(request, "client_message_id"),
                             fieldOrEmpty(request, "reply_to_message_id"));
  }
  else if (type == "register_file")
  {
    server_->registerFile(shared_from_this(), request);
  }
  else if (type == "authorize_file_download")
  {
    server_->authorizeFileDownload(shared_from_this(), request);
  }
  else if (type == "file_message" || type == "image_message")
  {
    server_->sendFileMessage(shared_from_this(),
                             fieldOrEmpty(request, "target"),
                             fieldOrEmpty(request, "file_id"),
                             fieldOrEmpty(request, "client_message_id"));
  }
  else if (type == "message_delivered" || type == "message_read")
  {
    server_->updateMessageReceipt(shared_from_this(),
                                  fieldOrEmpty(request, "message_id"),
                                  type == "message_read");
  }
  else if (type == "recall_message")
  {
    server_->recallMessage(shared_from_this(),
                           fieldOrEmpty(request, "message_id"));
  }
  else if (type == "history_private")
  {
    std::string before = fieldOrEmpty(request, "before");
    if (before.empty())
    {
      before = fieldOrEmpty(request, "before_timestamp");
    }
    if (before.empty())
    {
      before = fieldOrEmpty(request, "beforeTimestamp");
    }
    server_->sendPrivateHistory(shared_from_this(),
                                fieldOrEmpty(request, "peer"),
                                fieldOrEmpty(request, "limit"),
                                before);
  }
  else if (type == "history_room")
  {
    std::string before = fieldOrEmpty(request, "before");
    if (before.empty())
    {
      before = fieldOrEmpty(request, "before_timestamp");
    }
    if (before.empty())
    {
      before = fieldOrEmpty(request, "beforeTimestamp");
    }
    server_->sendRoomHistory(shared_from_this(),
                             fieldOrEmpty(request, "room"),
                             fieldOrEmpty(request, "limit"),
                             before);
  }
  else if (type == "search_history")
  {
    server_->searchHistory(shared_from_this(),
                           fieldOrEmpty(request, "conversation_type"),
                           fieldOrEmpty(request, "conversation_id"),
                           fieldOrEmpty(request, "query"),
                           fieldOrEmpty(request, "limit"),
                           fieldOrEmpty(request, "before_message_id"));
  }
  else if (type == "call_invite" ||
           type == "call_accept" ||
           type == "call_reject" ||
           type == "call_cancel" ||
           type == "call_hangup" ||
           type == "call_timeout" ||
           type == "webrtc_offer" ||
           type == "webrtc_answer" ||
           type == "ice_candidate")
  {
    server_->handleCallRequest(shared_from_this(), request);
  }
  else
  {
    sendJson(makeErrorResponse("unknown request type"));
  }
}

void ChatSession::sendJson(const JsonObject& object)
{
  connection_->send(makeJsonLine(object));
}

const muduo::net::TcpConnectionPtr& ChatSession::connection() const
{
  return connection_;
}

std::string ChatSession::username() const
{
  muduo::MutexLockGuard lock(mutex_);
  return username_;
}

std::string ChatSession::sessionToken() const
{
  muduo::MutexLockGuard lock(mutex_);
  return sessionToken_;
}

void ChatSession::setAuthenticated(const std::string& username,
                                   const std::string& sessionToken)
{
  muduo::MutexLockGuard lock(mutex_);
  username_ = username;
  sessionToken_ = sessionToken;
}

void ChatSession::clearAuthentication()
{
  muduo::MutexLockGuard lock(mutex_);
  username_.clear();
  sessionToken_.clear();
}

}  // namespace chatservice

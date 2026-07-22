#include "server/ChatServer.h"

#include "common/Config.h"
#include "common/Protocol.h"
#include "server/security/PasswordHasher.h"

#include "muduo/base/Logging.h"
#include "muduo/base/Timestamp.h"
#include "muduo/net/Buffer.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"

#include <boost/any.hpp>

#include <cctype>
#include <cstdlib>
#include <functional>
#include <limits>
#include <stdio.h>
#include <sstream>
#include <vector>

using std::placeholders::_1;
using std::placeholders::_2;
using std::placeholders::_3;

namespace chatservice
{
namespace
{

const int kDefaultHistoryLimit = 50;
const int kMaxHistoryLimit = 500;
const int kDefaultSearchLimit = 20;
const int kMaxSearchLimit = 100;
const std::size_t kMaxSearchQueryBytes = 200;

ChatSessionPtr sessionFromConnection(
    const muduo::net::TcpConnectionPtr& connection)
{
  const ChatSessionPtr* session =
      boost::any_cast<ChatSessionPtr>(&connection->getContext());
  if (session == NULL)
  {
    return ChatSessionPtr();
  }
  return *session;
}

std::string int64ToString(int64_t value)
{
  std::ostringstream stream;
  stream << value;
  return stream.str();
}

std::string fieldOrEmpty(const JsonObject& object, const std::string& key)
{
  const JsonObject::const_iterator it = object.find(key);
  return it == object.end() ? std::string() : it->second;
}

int64_t parsePositiveInt64(const std::string& value)
{
  if (value.empty())
  {
    return 0;
  }
  char* end = NULL;
  const int64_t parsed = strtoll(value.c_str(), &end, 10);
  return end == value.c_str() || *end != '\0' || parsed <= 0 ? 0 : parsed;
}

bool isValidCallId(const std::string& callId)
{
  if (callId.empty() || callId.size() > 128)
  {
    return false;
  }

  for (std::string::const_iterator it = callId.begin();
       it != callId.end();
       ++it)
  {
    const unsigned char ch = static_cast<unsigned char>(*it);
    if (isalnum(ch) == 0 && *it != '_' && *it != '-' && *it != '.')
    {
      return false;
    }
  }
  return true;
}

bool isHexString(const std::string& value)
{
  if (value.empty())
  {
    return false;
  }
  for (std::size_t i = 0; i < value.size(); ++i)
  {
    if (isxdigit(static_cast<unsigned char>(value[i])) == 0)
    {
      return false;
    }
  }
  return true;
}

bool isAllowedFileMime(const std::string& mimeType)
{
  static const char* allowed[] = {
      "image/jpeg",
      "image/png",
      "image/gif",
      "image/webp",
      "application/pdf",
      "text/plain",
      "application/zip",
      "application/x-zip-compressed",
      "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
      "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
      "application/vnd.openxmlformats-officedocument.presentationml.presentation"};
  for (std::size_t i = 0; i < sizeof allowed / sizeof allowed[0]; ++i)
  {
    if (mimeType == allowed[i])
    {
      return true;
    }
  }
  return false;
}

bool isSafeStoredFilename(const std::string& filename)
{
  const std::size_t dot = filename.find('.');
  if (dot == std::string::npos ||
      dot == 0 ||
      filename.find('.', dot + 1) != std::string::npos ||
      !isValidCallId(filename.substr(0, dot)))
  {
    return false;
  }
  const std::string extension = filename.substr(dot + 1);
  if (extension.empty() || extension.size() > 8)
  {
    return false;
  }
  for (std::size_t i = 0; i < extension.size(); ++i)
  {
    if (isalnum(static_cast<unsigned char>(extension[i])) == 0)
    {
      return false;
    }
  }
  return true;
}

bool isSafeFileUrl(const std::string& url)
{
  if (url.find("..") != std::string::npos ||
      url.find('\\') != std::string::npos ||
      url.find_first_of("\r\n\t ") != std::string::npos)
  {
    return false;
  }
  return url.find("/uploads/") == 0 || url.find("https://") == 0;
}

JsonObject makeCallError(const std::string& username,
                         const std::string& callId,
                         const std::string& reason)
{
  JsonObject response;
  response["type"] = "call_error";
  response["from"] = "server";
  response["to"] = username;
  response["call_id"] = callId;
  response["reason"] = reason;
  return response;
}

JsonObject makeCallBusy(const std::string& username,
                        const std::string& callId,
                        const std::string& reason)
{
  JsonObject response;
  response["type"] = "call_busy";
  response["from"] = "server";
  response["to"] = username;
  response["call_id"] = callId;
  response["reason"] = reason;
  return response;
}

JsonObject makeCallEvent(const std::string& type,
                         const std::string& from,
                         const std::string& to,
                         const std::string& callId,
                         const std::string& reason)
{
  JsonObject event;
  event["type"] = type;
  event["from"] = from;
  event["to"] = to;
  event["call_id"] = callId;
  if (!reason.empty())
  {
    event["reason"] = reason;
  }
  return event;
}

void appendJsonStringField(std::ostringstream* stream,
                           const std::string& key,
                           const std::string& value,
                           bool* first);

std::string buildSignalingEvent(const std::string& type,
                                const std::string& from,
                                const std::string& to,
                                const std::string& callId,
                                const std::string& payloadName,
                                const std::string& rawPayload)
{
  std::ostringstream stream;
  stream << "{";
  bool first = true;
  appendJsonStringField(&stream, "type", type, &first);
  appendJsonStringField(&stream, "from", from, &first);
  appendJsonStringField(&stream, "to", to, &first);
  appendJsonStringField(&stream, "call_id", callId, &first);
  stream << ",\"" << escapeJsonString(payloadName) << "\":" << rawPayload;
  stream << "}\n";
  return stream.str();
}

int64_t currentTimeSeconds()
{
  return muduo::Timestamp::now().microSecondsSinceEpoch() / 1000000;
}

std::string environmentValue(const char* name)
{
  const char* value = std::getenv(name);
  return value == NULL ? std::string() : std::string(value);
}

bool matchesInternalSecret(const std::string& expected,
                           const std::string& provided)
{
  return expected.size() >= 32 &&
      PasswordHasher::constantTimeEquals(expected, provided);
}

JsonObject makeMessageError(const std::string& message,
                            const std::string& clientMessageId)
{
  JsonObject response = makeErrorResponse(message);
  response["action"] = "message_rejected";
  response["client_message_id"] = clientMessageId;
  return response;
}

int parseHistoryLimit(const std::string& value)
{
  if (value.empty())
  {
    return kDefaultHistoryLimit;
  }

  char* end = NULL;
  const long parsed = strtol(value.c_str(), &end, 10);
  if (end == value.c_str() || parsed <= 0)
  {
    return kDefaultHistoryLimit;
  }
  if (parsed > kMaxHistoryLimit)
  {
    return kMaxHistoryLimit;
  }
  return static_cast<int>(parsed);
}

int parseSearchLimit(const std::string& value)
{
  if (value.empty())
  {
    return kDefaultSearchLimit;
  }

  char* end = NULL;
  const long parsed = strtol(value.c_str(), &end, 10);
  if (end == value.c_str() || *end != '\0' || parsed <= 0)
  {
    return kDefaultSearchLimit;
  }
  if (parsed > kMaxSearchLimit)
  {
    return kMaxSearchLimit;
  }
  return static_cast<int>(parsed);
}

int64_t parseBeforeTimestamp(const std::string& value)
{
  if (value.empty())
  {
    return 0;
  }

  char* end = NULL;
  const int64_t parsed = strtoll(value.c_str(), &end, 10);
  if (end == value.c_str() || parsed <= 0)
  {
    return 0;
  }
  return parsed;
}

void appendJsonStringField(std::ostringstream* stream,
                           const std::string& key,
                           const std::string& value,
                           bool* first)
{
  if (!*first)
  {
    *stream << ",";
  }
  *first = false;
  *stream << "\"" << escapeJsonString(key) << "\":"
          << "\"" << escapeJsonString(value) << "\"";
}

void appendJsonIntField(std::ostringstream* stream,
                        const std::string& key,
                        int64_t value,
                        bool* first)
{
  if (!*first)
  {
    *stream << ",";
  }
  *first = false;
  *stream << "\"" << escapeJsonString(key) << "\":" << value;
}

void appendJsonBoolField(std::ostringstream* stream,
                         const std::string& key,
                         bool value,
                         bool* first)
{
  if (!*first)
  {
    *stream << ",";
  }
  *first = false;
  *stream << "\"" << escapeJsonString(key) << "\":"
          << (value ? "true" : "false");
}

void appendFileFields(std::ostringstream* stream,
                      const FileRecord& file,
                      bool* first)
{
  appendJsonStringField(stream, "file_id", file.fileId, first);
  appendJsonStringField(stream,
                        "original_filename",
                        file.originalFilename,
                        first);
  appendJsonStringField(stream, "mime_type", file.mimeType, first);
  appendJsonIntField(stream, "size", file.size, first);
  appendJsonStringField(stream, "url", file.url, first);
  appendJsonStringField(stream, "checksum", file.checksum, first);
}

void appendMessageLifecycleFields(std::ostringstream* stream,
                                  const Message& message,
                                  bool* first)
{
  appendJsonStringField(stream,
                        "client_message_id",
                        message.clientMessageId,
                        first);
  appendJsonIntField(stream,
                     "reply_to_message_id",
                     message.replyToMessageId,
                     first);
  appendJsonStringField(stream, "reply_sender", message.replySender, first);
  appendJsonStringField(stream, "reply_preview", message.replyPreview, first);
  appendJsonBoolField(stream, "reply_recalled", message.replyRecalled, first);
  appendJsonIntField(stream, "recalled_at", message.recalledAt, first);
  appendJsonIntField(stream,
                     "delivered_device_count",
                     message.deliveredDeviceCount,
                     first);
  appendJsonBoolField(stream, "read", message.read, first);
}

void addMessageLifecycleFields(JsonObject* object, const Message& message)
{
  (*object)["client_message_id"] = message.clientMessageId;
  (*object)["reply_to_message_id"] =
      int64ToString(message.replyToMessageId);
  (*object)["reply_sender"] = message.replySender;
  (*object)["reply_preview"] = message.replyPreview;
  (*object)["reply_recalled"] = message.replyRecalled ? "true" : "false";
  (*object)["recalled_at"] = int64ToString(message.recalledAt);
  (*object)["delivered_device_count"] =
      int64ToString(message.deliveredDeviceCount);
  (*object)["read"] = message.read ? "true" : "false";
}

void appendPrivateMessageJson(std::ostringstream* stream,
                              const Message& message)
{
  *stream << "{";
  bool first = true;
  appendJsonIntField(stream, "id", message.id, &first);
  appendJsonStringField(stream, "sender", message.sender, &first);
  appendJsonStringField(stream, "receiver", message.receiver, &first);
  appendJsonStringField(stream, "content", message.content, &first);
  appendJsonIntField(stream, "created_at", message.createdAt, &first);
  appendJsonStringField(stream, "message_type", message.messageType, &first);
  appendMessageLifecycleFields(stream, message, &first);
  if (!message.fileId.empty())
  {
    appendFileFields(stream, message.file, &first);
  }
  *stream << "}";
}

void appendRoomMessageJson(std::ostringstream* stream,
                           const Message& message)
{
  *stream << "{";
  bool first = true;
  appendJsonIntField(stream, "id", message.id, &first);
  appendJsonStringField(stream, "sender", message.sender, &first);
  appendJsonStringField(stream, "room", message.roomId, &first);
  appendJsonStringField(stream, "content", message.content, &first);
  appendJsonIntField(stream, "created_at", message.createdAt, &first);
  appendJsonStringField(stream, "message_type", message.messageType, &first);
  appendMessageLifecycleFields(stream, message, &first);
  *stream << "}";
}

std::string buildPrivateHistoryResponse(
    const std::string& peer,
    const std::vector<Message>& messages)
{
  std::ostringstream stream;
  stream << "{";
  bool first = true;
  appendJsonStringField(&stream, "type", "history_private_result", &first);
  appendJsonStringField(&stream, "peer", peer, &first);
  stream << ",\"messages\":[";
  for (std::size_t i = 0; i < messages.size(); ++i)
  {
    if (i != 0)
    {
      stream << ",";
    }
    appendPrivateMessageJson(&stream, messages[i]);
  }
  stream << "]}\n";
  return stream.str();
}

std::string buildRoomHistoryResponse(const std::string& room,
                                     const std::vector<Message>& messages)
{
  std::ostringstream stream;
  stream << "{";
  bool first = true;
  appendJsonStringField(&stream, "type", "history_room_result", &first);
  appendJsonStringField(&stream, "room", room, &first);
  stream << ",\"messages\":[";
  for (std::size_t i = 0; i < messages.size(); ++i)
  {
    if (i != 0)
    {
      stream << ",";
    }
    appendRoomMessageJson(&stream, messages[i]);
  }
  stream << "]}\n";
  return stream.str();
}

std::string buildHistorySearchResponse(
    const std::string& conversationType,
    const std::string& conversationId,
    const std::string& query,
    const std::vector<Message>& messages,
    bool hasMore)
{
  std::ostringstream stream;
  stream << "{";
  bool first = true;
  appendJsonStringField(&stream, "type", "search_history_result", &first);
  appendJsonStringField(&stream,
                        "conversation_type",
                        conversationType,
                        &first);
  appendJsonStringField(&stream,
                        "conversation_id",
                        conversationId,
                        &first);
  appendJsonStringField(&stream, "query", query, &first);
  appendJsonBoolField(&stream, "has_more", hasMore, &first);
  appendJsonIntField(&stream,
                     "next_before_message_id",
                     messages.empty() ? 0 : messages.back().id,
                     &first);
  stream << ",\"messages\":[";
  for (std::size_t i = 0; i < messages.size(); ++i)
  {
    if (i != 0)
    {
      stream << ",";
    }
    if (conversationType == "private")
    {
      appendPrivateMessageJson(&stream, messages[i]);
    }
    else
    {
      appendRoomMessageJson(&stream, messages[i]);
    }
  }
  stream << "]}\n";
  return stream.str();
}

std::string buildFriendsResponse(
    const std::vector<UserSummary>& friends,
    const UserManager& userManager)
{
  std::ostringstream stream;
  stream << "{\"type\":\"friends\",\"friends\":[";
  for (std::size_t i = 0; i < friends.size(); ++i)
  {
    if (i != 0)
    {
      stream << ",";
    }
    stream << "{";
    bool first = true;
    appendJsonIntField(&stream, "user_id", friends[i].id, &first);
    appendJsonStringField(&stream, "username", friends[i].username, &first);
    appendJsonStringField(&stream,
                          "display_name",
                          friends[i].displayName,
                          &first);
    appendJsonStringField(&stream, "avatar_url", friends[i].avatarUrl, &first);
    appendJsonBoolField(&stream,
                        "online",
                        userManager.isOnline(friends[i].username),
                        &first);
    stream << "}";
  }
  stream << "]}\n";
  return stream.str();
}

std::string buildUserSearchResponse(
    const std::vector<UserSummary>& users,
    const FriendService& friendService,
    const UserManager& userManager,
    const std::string& requester)
{
  std::ostringstream stream;
  stream << "{\"type\":\"search_user_result\",\"users\":[";
  for (std::size_t i = 0; i < users.size(); ++i)
  {
    if (i != 0)
    {
      stream << ",";
    }
    stream << "{";
    bool first = true;
    appendJsonIntField(&stream, "user_id", users[i].id, &first);
    appendJsonStringField(&stream, "username", users[i].username, &first);
    appendJsonStringField(&stream,
                          "display_name",
                          users[i].displayName,
                          &first);
    appendJsonStringField(&stream, "avatar_url", users[i].avatarUrl, &first);
    const bool isFriend =
        friendService.areFriends(requester, users[i].username);
    appendJsonBoolField(&stream,
                        "online",
                        isFriend && userManager.isOnline(users[i].username),
                        &first);
    appendJsonBoolField(&stream,
                        "is_friend",
                        isFriend,
                        &first);
    stream << "}";
  }
  stream << "]}\n";
  return stream.str();
}

std::string buildBlockedUsersResponse(
    const std::vector<UserSummary>& blockedUsers)
{
  std::ostringstream stream;
  stream << "{\"type\":\"blocked_users\",\"users\":[";
  for (std::size_t i = 0; i < blockedUsers.size(); ++i)
  {
    if (i != 0)
    {
      stream << ",";
    }
    stream << "{";
    bool first = true;
    appendJsonIntField(&stream, "user_id", blockedUsers[i].id, &first);
    appendJsonStringField(&stream,
                          "username",
                          blockedUsers[i].username,
                          &first);
    appendJsonStringField(&stream,
                          "display_name",
                          blockedUsers[i].displayName,
                          &first);
    appendJsonStringField(&stream,
                          "avatar_url",
                          blockedUsers[i].avatarUrl,
                          &first);
    stream << "}";
  }
  stream << "]}\n";
  return stream.str();
}

std::string buildFriendRequestsResponse(
    const std::vector<FriendRequest>& requests,
    const std::string& username)
{
  std::ostringstream stream;
  stream << "{\"type\":\"friend_requests\",\"requests\":[";
  for (std::size_t i = 0; i < requests.size(); ++i)
  {
    if (i != 0)
    {
      stream << ",";
    }
    stream << "{";
    bool first = true;
    appendJsonIntField(&stream, "request_id", requests[i].id, &first);
    appendJsonStringField(&stream,
                          "from_username",
                          requests[i].fromUsername,
                          &first);
    appendJsonStringField(&stream,
                          "from_display_name",
                          requests[i].fromDisplayName,
                          &first);
    appendJsonStringField(&stream,
                          "to_username",
                          requests[i].toUsername,
                          &first);
    appendJsonIntField(&stream, "created_at", requests[i].createdAt, &first);
    appendJsonStringField(&stream,
                          "direction",
                          requests[i].toUsername == username
                              ? "incoming"
                              : "outgoing",
                          &first);
    stream << "}";
  }
  stream << "]}\n";
  return stream.str();
}

std::string buildSessionsResponse(const std::vector<SessionInfo>& sessions)
{
  std::ostringstream stream;
  stream << "{\"type\":\"sessions\",\"sessions\":[";
  for (std::size_t i = 0; i < sessions.size(); ++i)
  {
    if (i != 0)
    {
      stream << ",";
    }
    stream << "{";
    bool first = true;
    appendJsonStringField(&stream,
                          "session_id",
                          sessions[i].sessionId,
                          &first);
    appendJsonIntField(&stream, "created_at", sessions[i].createdAt, &first);
    appendJsonIntField(&stream,
                       "last_seen_at",
                       sessions[i].lastSeenAt,
                       &first);
    appendJsonIntField(&stream, "expires_at", sessions[i].expiresAt, &first);
    appendJsonBoolField(&stream, "current", sessions[i].current, &first);
    stream << "}";
  }
  stream << "]}\n";
  return stream.str();
}

std::string buildFileMessageEvent(const std::string& from,
                                  const std::string& target,
                                  const Message& message)
{
  std::ostringstream stream;
  stream << "{";
  bool first = true;
  appendJsonStringField(&stream,
                        "type",
                        message.file.mimeType.find("image/") == 0
                            ? "image_message"
                            : "file_message",
                        &first);
  appendJsonStringField(&stream, "from", from, &first);
  appendJsonStringField(&stream, "target", target, &first);
  appendJsonIntField(&stream, "id", message.id, &first);
  appendJsonIntField(&stream, "created_at", message.createdAt, &first);
  appendMessageLifecycleFields(&stream, message, &first);
  appendFileFields(&stream, message.file, &first);
  stream << "}\n";
  return stream.str();
}

}  // namespace

ChatServer::ChatServer(muduo::net::EventLoop* loop,
                       const muduo::net::InetAddress& listenAddr)
  : loop_(loop),
    server_(loop, listenAddr, kServerName),
    userManager_(),
    callManager_(),
    storage_(),
    authService_(&storage_),
    friendService_(&storage_),
    internalSecret_(environmentValue("CHATSERVICE_INTERNAL_SECRET")),
    metrics_()
{
  server_.setThreadNum(kWorkerThreadCount);
  server_.setConnectionCallback(
      std::bind(&ChatServer::onConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&ChatServer::onMessage, this, _1, _2, _3));
  loop_->runEvery(kMetricsIntervalSeconds,
                  std::bind(&ChatServer::printPerformanceStats, this));
}

bool ChatServer::initStorage(const std::string& dbPath)
{
  return storage_.init(dbPath);
}

void ChatServer::start()
{
  server_.start();
}

void ChatServer::registerUser(const ChatSessionPtr& session,
                              const std::string& username,
                              const std::string& displayName,
                              const std::string& password)
{
  if (!session->username().empty())
  {
    session->sendJson(makeErrorResponse("logout before registering"));
    return;
  }

  User user;
  std::string error;
  JsonObject response;
  response["type"] = "register_result";
  if (!authService_.registerUser(username,
                                 displayName,
                                 password,
                                 &user,
                                 &error))
  {
    response["success"] = "false";
    response["message"] = error;
    session->sendJson(response);
    return;
  }

  response["success"] = "true";
  response["message"] = "registration succeeded";
  response["username"] = user.username;
  response["display_name"] = user.displayName;
  session->sendJson(response);
}

void ChatServer::login(const ChatSessionPtr& session,
                       const std::string& username,
                       const std::string& password)
{
  std::lock_guard<std::mutex> authLock(authStateMutex_);
  if (!session->username().empty())
  {
    session->sendJson(makeErrorResponse("session is already logged in"));
    return;
  }

  User user;
  std::string error;
  if (!authService_.verifyCredentials(username, password, &user, &error))
  {
    JsonObject response;
    response["type"] = "login_result";
    response["success"] = "false";
    response["message"] = error;
    session->sendJson(response);
    return;
  }

  bool becameOnline = false;
  if (!userManager_.login(user.username,
                          session->connection(),
                          &becameOnline,
                          &error))
  {
    JsonObject response;
    response["type"] = "login_result";
    response["success"] = "false";
    response["message"] = error;
    session->sendJson(response);
    return;
  }

  AuthResult result;
  if (!authService_.createSession(user, &result, &error))
  {
    bool becameOffline = false;
    userManager_.logout(user.username,
                        session->connection(),
                        &becameOffline);
    JsonObject response;
    response["type"] = "login_result";
    response["success"] = "false";
    response["message"] = error;
    session->sendJson(response);
    return;
  }
  session->setAuthenticated(user.username, result.token);
  if (becameOnline)
  {
    notifyFriendPresence(user.username, true);
  }

  JsonObject response;
  response["type"] = "login_result";
  response["success"] = "true";
  response["message"] = "login succeeded";
  response["username"] = result.user.username;
  response["display_name"] = result.user.displayName;
  response["token"] = result.token;
  response["expires_at"] = int64ToString(result.expiresAt);
  response["duplicate_policy"] = "allow_multiple_devices";
  session->sendJson(response);
}

void ChatServer::authenticate(const ChatSessionPtr& session,
                              const std::string& token,
                              bool validationOnly)
{
  std::lock_guard<std::mutex> authLock(authStateMutex_);
  if (!validationOnly && !session->username().empty())
  {
    session->sendJson(makeErrorResponse("session is already logged in"));
    return;
  }

  User user;
  std::string error;
  if (!authService_.authenticate(token, &user, &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  if (validationOnly)
  {
    JsonObject response;
    response["type"] = "session_valid";
    response["username"] = user.username;
    response["user_id"] = int64ToString(user.id);
    session->sendJson(response);
    return;
  }

  if (!bindAuthenticatedSession(session, user, token, &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  JsonObject response;
  response["type"] = "login_result";
  response["success"] = "true";
  response["message"] = "session restored";
  response["username"] = user.username;
  response["display_name"] = user.displayName;
  response["token"] = token;
  response["duplicate_policy"] = "allow_multiple_devices";
  session->sendJson(response);
}

void ChatServer::logout(const ChatSessionPtr& session, bool notifyClient)
{
  std::lock_guard<std::mutex> authLock(authStateMutex_);
  const std::string username = session->username();
  if (username.empty())
  {
    if (notifyClient)
    {
      session->sendJson(makeErrorResponse("session is not logged in"));
    }
    return;
  }

  const std::string token = session->sessionToken();
  if (notifyClient && !authService_.logout(token))
  {
    session->sendJson(makeErrorResponse(
        "failed to revoke session; logout was not completed"));
    return;
  }

  clearAuthenticatedSessionLocked(session);

  if (notifyClient)
  {
    JsonObject response;
    response["type"] = "logout_result";
    response["success"] = "true";
    session->sendJson(response);
  }
}

void ChatServer::sendSessions(const ChatSessionPtr& session)
{
  std::lock_guard<std::mutex> authLock(authStateMutex_);
  const std::string username = session->username();
  if (username.empty())
  {
    session->sendJson(makeErrorResponse("login required"));
    return;
  }

  std::string error;
  const std::vector<SessionInfo> sessions = authService_.listSessions(
      username, session->sessionToken(), &error);
  if (!error.empty() && sessions.empty())
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }
  session->connection()->send(buildSessionsResponse(sessions));
}

void ChatServer::revokeSession(const ChatSessionPtr& session,
                               const std::string& sessionId)
{
  std::lock_guard<std::mutex> authLock(authStateMutex_);
  const std::string username = session->username();
  JsonObject response;
  response["type"] = "revoke_session_result";
  if (username.empty())
  {
    response["success"] = "false";
    response["message"] = "login required";
    session->sendJson(response);
    return;
  }

  std::string error;
  if (!authService_.revokeSession(username, sessionId, &error))
  {
    response["success"] = "false";
    response["message"] = error;
    session->sendJson(response);
    return;
  }

  response["success"] = "true";
  response["session_id"] = sessionId;
  session->sendJson(response);
  disconnectSessionIdLocked(username, sessionId, "revoked");
}

void ChatServer::revokeOtherSessions(const ChatSessionPtr& session)
{
  std::lock_guard<std::mutex> authLock(authStateMutex_);
  const std::string username = session->username();
  JsonObject response;
  response["type"] = "revoke_other_sessions_result";
  if (username.empty())
  {
    response["success"] = "false";
    response["message"] = "login required";
    session->sendJson(response);
    return;
  }

  const std::string token = session->sessionToken();
  std::string error;
  if (!authService_.revokeOtherSessions(username, token, &error))
  {
    response["success"] = "false";
    response["message"] = error;
    session->sendJson(response);
    return;
  }

  response["success"] = "true";
  session->sendJson(response);
  disconnectOtherSessionsLocked(username,
                                PasswordHasher::tokenDigest(token),
                                "revoked_other_sessions");
}

void ChatServer::changePassword(const ChatSessionPtr& session,
                                const std::string& oldPassword,
                                const std::string& newPassword)
{
  std::lock_guard<std::mutex> authLock(authStateMutex_);
  const std::string username = session->username();
  JsonObject response;
  response["type"] = "change_password_result";
  if (username.empty())
  {
    response["success"] = "false";
    response["message"] = "login required";
    session->sendJson(response);
    return;
  }

  const std::string token = session->sessionToken();
  std::string error;
  if (!authService_.changePassword(username,
                                   token,
                                   oldPassword,
                                   newPassword,
                                   &error))
  {
    response["success"] = "false";
    response["message"] = error;
    session->sendJson(response);
    return;
  }

  response["success"] = "true";
  response["message"] = "password changed";
  session->sendJson(response);
  disconnectOtherSessionsLocked(username,
                                PasswordHasher::tokenDigest(token),
                                "password_changed");
}

void ChatServer::sendOnlineUsers(const ChatSessionPtr& session)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }

  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }
  const std::vector<UserSummary> friends = friendService_.friends(user.id);
  std::vector<std::string> onlineFriends;
  for (std::size_t i = 0; i < friends.size(); ++i)
  {
    if (userManager_.isOnline(friends[i].username))
    {
      onlineFriends.push_back(friends[i].username);
    }
  }

  JsonObject response;
  response["type"] = "users";
  response["users"] = joinList(onlineFriends);
  session->sendJson(response);
}

void ChatServer::sendFriends(const ChatSessionPtr& session)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }
  session->connection()->send(
      buildFriendsResponse(friendService_.friends(user.id), userManager_));
}

void ChatServer::searchUsers(const ChatSessionPtr& session,
                             const std::string& query)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  if (query.size() > 64)
  {
    session->sendJson(makeErrorResponse("search query is too long"));
    return;
  }
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }
  session->connection()->send(
      buildUserSearchResponse(friendService_.searchUsers(user.id, query),
                              friendService_,
                              userManager_,
                              username));
}

void ChatServer::sendFriendRequests(const ChatSessionPtr& session)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }
  session->connection()->send(buildFriendRequestsResponse(
      friendService_.pendingRequests(user.id), username));
}

void ChatServer::sendFriendRequest(const ChatSessionPtr& session,
                                   const std::string& target)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }

  FriendRequest request;
  std::string error;
  if (!friendService_.sendRequest(user.id, target, &request, &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }
  JsonObject response;
  response["type"] = "friend_request_result";
  response["success"] = "true";
  response["action"] = "sent";
  response["target"] = request.toUsername;
  response["request_id"] = int64ToString(request.id);
  session->sendJson(response);

  JsonObject event;
  event["type"] = "friend_request_received";
  event["request_id"] = int64ToString(request.id);
  event["from_username"] = request.fromUsername;
  event["from_display_name"] = request.fromDisplayName;
  event["created_at"] = int64ToString(request.createdAt);
  sendToUser(request.toUsername, event);
}

void ChatServer::respondToFriendRequest(const ChatSessionPtr& session,
                                        const std::string& requestIdText,
                                        bool accept)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  const int64_t requestId = parsePositiveInt64(requestIdText);
  if (requestId == 0)
  {
    session->sendJson(makeErrorResponse("invalid friend request id"));
    return;
  }
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }

  std::string peer;
  std::string error;
  if (!friendService_.respondToRequest(user.id,
                                       requestId,
                                       accept,
                                       &peer,
                                       &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  JsonObject response;
  response["type"] = "friend_request_result";
  response["success"] = "true";
  response["action"] = accept ? "accepted" : "rejected";
  response["peer"] = peer;
  response["request_id"] = requestIdText;
  session->sendJson(response);

  JsonObject event = response;
  event["peer"] = username;
  sendToUser(peer, event);
  if (accept)
  {
    sendFriends(session);
    const std::vector<muduo::net::TcpConnectionPtr> peerConnections =
        userManager_.findAll(peer);
    for (std::size_t i = 0; i < peerConnections.size(); ++i)
    {
      const ChatSessionPtr peerSession = findSession(peerConnections[i]);
      if (peerSession)
      {
        sendFriends(peerSession);
      }
    }
  }
}

void ChatServer::removeFriend(const ChatSessionPtr& session,
                              const std::string& target)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }
  User targetUser;
  if (!storage_.findUserByUsername(target, &targetUser))
  {
    session->sendJson(makeErrorResponse("friend not found"));
    return;
  }
  std::string error;
  if (!friendService_.removeFriend(user.id, targetUser.username, &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }
  JsonObject response;
  response["type"] = "friend_request_result";
  response["success"] = "true";
  response["action"] = "removed";
  response["peer"] = targetUser.username;
  session->sendJson(response);
  sendFriends(session);
  JsonObject event = response;
  event["peer"] = username;
  sendToUser(targetUser.username, event);
}

void ChatServer::sendBlockedUsers(const ChatSessionPtr& session)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }
  session->connection()->send(
      buildBlockedUsersResponse(friendService_.blockedUsers(user.id)));
}

void ChatServer::blockUser(const ChatSessionPtr& session,
                           const std::string& target)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }

  UserSummary blockedUser;
  std::string error;
  if (!friendService_.blockUser(user.id,
                                target,
                                &blockedUser,
                                &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  JsonObject response;
  response["type"] = "block_result";
  response["success"] = "true";
  response["action"] = "blocked";
  response["target"] = blockedUser.username;
  session->connection()->getLoop()->queueInLoop(
      [this, session, response]()
      {
        session->sendJson(response);
        sendFriends(session);
        sendBlockedUsers(session);
      });

  JsonObject event;
  event["type"] = "friend_request_result";
  event["success"] = "true";
  event["action"] = "removed";
  event["peer"] = username;
  sendToUser(blockedUser.username, event);
  const std::vector<muduo::net::TcpConnectionPtr> peerConnections =
      userManager_.findAll(blockedUser.username);
  for (std::size_t i = 0; i < peerConnections.size(); ++i)
  {
    const ChatSessionPtr peerSession = findSession(peerConnections[i]);
    if (peerSession)
    {
      sendFriends(peerSession);
      sendFriendRequests(peerSession);
    }
  }
}

void ChatServer::unblockUser(const ChatSessionPtr& session,
                             const std::string& target)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    session->sendJson(makeErrorResponse("user record not found"));
    return;
  }

  User targetUser;
  if (!storage_.findUserByUsername(target, &targetUser))
  {
    session->sendJson(makeErrorResponse("blocked user not found"));
    return;
  }
  std::string error;
  if (!friendService_.unblockUser(user.id, targetUser.username, &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  JsonObject response;
  response["type"] = "block_result";
  response["success"] = "true";
  response["action"] = "unblocked";
  response["target"] = targetUser.username;
  session->sendJson(response);
  sendBlockedUsers(session);
}

void ChatServer::sendPrivate(const ChatSessionPtr& session,
                             const std::string& target,
                             const std::string& message,
                             const std::string& clientMessageId,
                             const std::string& replyToMessageIdText)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string from;
  if (!requireLoggedIn(session, &from))
  {
    return;
  }
  if (!isValidName(target))
  {
    session->sendJson(makeMessageError("invalid target username",
                                       clientMessageId));
    return;
  }
  User targetUser;
  if (!storage_.findUserByUsername(target, &targetUser))
  {
    session->sendJson(makeMessageError("target user not found",
                                       clientMessageId));
    return;
  }
  const std::string canonicalTarget = targetUser.username;
  if (message.empty())
  {
    session->sendJson(makeMessageError("message cannot be empty",
                                       clientMessageId));
    return;
  }
  if (message.size() > kMaxRequestLineBytes / 2)
  {
    session->sendJson(makeMessageError("message is too large",
                                       clientMessageId));
    return;
  }
  if (!isValidCallId(clientMessageId))
  {
    session->sendJson(makeMessageError("invalid client_message_id",
                                       clientMessageId));
    return;
  }
  const int64_t replyToMessageId = parsePositiveInt64(replyToMessageIdText);
  if (!replyToMessageIdText.empty() && replyToMessageId <= 0)
  {
    session->sendJson(makeMessageError("invalid reply_to_message_id",
                                       clientMessageId));
    return;
  }
  if (!friendService_.areFriends(from, canonicalTarget))
  {
    session->sendJson(makeMessageError(
        "private messages are limited to accepted friends",
        clientMessageId));
    return;
  }

  const int64_t createdAt = currentTimeSeconds();
  Message savedMessage;
  bool inserted = false;
  std::string error;
  if (!storage_.savePrivateMessage(from,
                                   canonicalTarget,
                                   message,
                                   clientMessageId,
                                   replyToMessageId,
                                   createdAt,
                                   &savedMessage,
                                   &inserted,
                                   &error))
  {
    session->sendJson(makeMessageError(error, clientMessageId));
    return;
  }

  const std::vector<muduo::net::TcpConnectionPtr> targetConnections =
      userManager_.findAll(canonicalTarget);
  if (inserted)
  {
    JsonObject event;
    event["type"] = "private";
    event["from"] = from;
    event["target"] = canonicalTarget;
    event["message"] = message;
    event["id"] = int64ToString(savedMessage.id);
    event["created_at"] = int64ToString(savedMessage.createdAt);
    event["persistence_status"] = "stored";
    addMessageLifecycleFields(&event, savedMessage);
    const std::string eventLine = makeJsonLine(event);
    for (std::size_t i = 0; i < targetConnections.size(); ++i)
    {
      targetConnections[i]->send(eventLine);
    }
    const std::vector<muduo::net::TcpConnectionPtr> senderConnections =
        userManager_.findAll(from);
    for (std::size_t i = 0; i < senderConnections.size(); ++i)
    {
      if (senderConnections[i] != session->connection())
      {
        senderConnections[i]->send(eventLine);
      }
    }
  }
  JsonObject response = makeOkResponse(
      inserted ? "private message stored" : "private message already stored");
  response["action"] = "message_ack";
  response["persistence_status"] = "stored";
  response["fanout_status"] = !inserted
      ? "not_attempted_idempotent_replay"
      : targetConnections.empty()
      ? "not_attempted_no_connection"
      : "attempted";
  response["target"] = canonicalTarget;
  response["id"] = int64ToString(savedMessage.id);
  response["created_at"] = int64ToString(savedMessage.createdAt);
  response["idempotent_replay"] = inserted ? "false" : "true";
  addMessageLifecycleFields(&response, savedMessage);
  session->sendJson(response);
}

void ChatServer::registerFile(const ChatSessionPtr& session,
                              const JsonObject& request)
{
  if (!matchesInternalSecret(internalSecret_,
                             fieldOrEmpty(request, "internal_secret")))
  {
    session->sendJson(makeErrorResponse(
        "file registration is restricted to the upload gateway"));
    return;
  }

  User user;
  std::string error;
  if (!authService_.authenticate(fieldOrEmpty(request, "token"),
                                 &user,
                                 &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  FileRecord file;
  file.fileId = fieldOrEmpty(request, "file_id");
  file.userId = user.id;
  file.uploader = user.username;
  file.originalFilename = fieldOrEmpty(request, "original_filename");
  file.storedFilename = fieldOrEmpty(request, "stored_filename");
  file.mimeType = fieldOrEmpty(request, "mime_type");
  file.size = parsePositiveInt64(fieldOrEmpty(request, "size"));
  file.url = fieldOrEmpty(request, "url");
  file.checksum = fieldOrEmpty(request, "checksum");
  file.createdAt = currentTimeSeconds();

  if (!isValidCallId(file.fileId) ||
      !isSafeStoredFilename(file.storedFilename) ||
      file.originalFilename.empty() ||
      file.originalFilename.size() > 255 ||
      file.storedFilename.empty() ||
      file.storedFilename.size() > 160 ||
      !isAllowedFileMime(file.mimeType) ||
      file.size <= 0 ||
      file.size > 25LL * 1024LL * 1024LL ||
      !isSafeFileUrl(file.url) ||
      file.url.size() > 512 ||
      file.checksum.size() != 64 ||
      !isHexString(file.checksum))
  {
    session->sendJson(makeErrorResponse("invalid file metadata"));
    return;
  }

  if (!storage_.saveFile(file, &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  JsonObject response;
  response["type"] = "file_metadata";
  response["success"] = "true";
  response["file_id"] = file.fileId;
  response["original_filename"] = file.originalFilename;
  response["stored_filename"] = file.storedFilename;
  response["mime_type"] = file.mimeType;
  response["size"] = int64ToString(file.size);
  response["url"] = file.url;
  response["checksum"] = file.checksum;
  session->sendJson(response);
}

void ChatServer::authorizeFileDownload(const ChatSessionPtr& session,
                                       const JsonObject& request)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  if (!matchesInternalSecret(internalSecret_,
                             fieldOrEmpty(request, "internal_secret")))
  {
    session->sendJson(makeErrorResponse("file access denied"));
    return;
  }

  User user;
  std::string error;
  if (!authService_.authenticate(fieldOrEmpty(request, "token"),
                                 &user,
                                 &error))
  {
    session->sendJson(makeErrorResponse("file access denied"));
    return;
  }

  const std::string fileId = fieldOrEmpty(request, "file_id");
  FileRecord file;
  if (!isValidCallId(fileId) ||
      !storage_.findAccessibleFile(user.username, fileId, &file))
  {
    session->sendJson(makeErrorResponse("file access denied"));
    return;
  }

  JsonObject response;
  response["type"] = "file_download_authorized";
  response["success"] = "true";
  response["file_id"] = file.fileId;
  response["stored_filename"] = file.storedFilename;
  response["original_filename"] = file.originalFilename;
  response["mime_type"] = file.mimeType;
  response["size"] = int64ToString(file.size);
  session->sendJson(response);
}

void ChatServer::sendFileMessage(const ChatSessionPtr& session,
                                 const std::string& target,
                                 const std::string& fileId,
                                 const std::string& clientMessageId)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string from;
  if (!requireLoggedIn(session, &from))
  {
    return;
  }
  User targetUser;
  if (!isValidName(target) ||
      !storage_.findUserByUsername(target, &targetUser) ||
      !friendService_.areFriends(from, targetUser.username))
  {
    session->sendJson(makeMessageError(
        "file messages are limited to accepted friends",
        clientMessageId));
    return;
  }

  FileRecord file;
  if (!storage_.findFile(fileId, &file))
  {
    session->sendJson(makeMessageError("file metadata not found",
                                       clientMessageId));
    return;
  }
  if (file.uploader != from)
  {
    session->sendJson(makeMessageError("cannot send another user's upload",
                                       clientMessageId));
    return;
  }
  if (!isValidCallId(clientMessageId))
  {
    session->sendJson(makeMessageError("invalid client_message_id",
                                       clientMessageId));
    return;
  }

  const int64_t createdAt = currentTimeSeconds();
  Message savedMessage;
  bool inserted = false;
  std::string error;
  if (!storage_.savePrivateFileMessage(from,
                                       targetUser.username,
                                       fileId,
                                       clientMessageId,
                                       createdAt,
                                       &savedMessage,
                                       &inserted,
                                       &error))
  {
    session->sendJson(makeMessageError(error, clientMessageId));
    return;
  }

  const std::string eventLine =
      buildFileMessageEvent(from,
                            targetUser.username,
                            savedMessage);
  const std::vector<muduo::net::TcpConnectionPtr> targetConnections =
      userManager_.findAll(targetUser.username);
  if (inserted)
  {
    for (std::size_t i = 0; i < targetConnections.size(); ++i)
    {
      targetConnections[i]->send(eventLine);
    }
    const std::vector<muduo::net::TcpConnectionPtr> senderConnections =
        userManager_.findAll(from);
    for (std::size_t i = 0; i < senderConnections.size(); ++i)
    {
      if (senderConnections[i] != session->connection())
      {
        senderConnections[i]->send(eventLine);
      }
    }
  }

  JsonObject response = makeOkResponse(
      inserted ? "file message stored" : "file message already stored");
  response["action"] = "message_ack";
  response["persistence_status"] = "stored";
  response["fanout_status"] = !inserted
      ? "not_attempted_idempotent_replay"
      : targetConnections.empty()
      ? "not_attempted_no_connection"
      : "attempted";
  response["target"] = targetUser.username;
  response["id"] = int64ToString(savedMessage.id);
  response["created_at"] = int64ToString(savedMessage.createdAt);
  response["idempotent_replay"] = inserted ? "false" : "true";
  response["file_id"] = file.fileId;
  response["original_filename"] = file.originalFilename;
  response["mime_type"] = file.mimeType;
  response["size"] = int64ToString(file.size);
  response["checksum"] = file.checksum;
  addMessageLifecycleFields(&response, savedMessage);
  session->sendJson(response);
}

void ChatServer::createRoom(const ChatSessionPtr& session,
                            const std::string& room)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  if (!isValidName(room))
  {
    session->sendJson(makeErrorResponse("invalid room name"));
    return;
  }

  std::string error;
  if (!storage_.createRoom(room, username, currentTimeSeconds(), &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }
  session->sendJson(makeOkResponse("room created"));
}

void ChatServer::joinRoom(const ChatSessionPtr& session,
                          const std::string& room)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  if (!isValidName(room))
  {
    session->sendJson(makeErrorResponse("invalid room name"));
    return;
  }

  std::string error;
  if (!storage_.joinRoom(room,
                         username,
                         currentTimeSeconds(),
                         &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }
  session->sendJson(makeOkResponse("joined room"));
}

void ChatServer::leaveRoom(const ChatSessionPtr& session,
                           const std::string& room)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  if (!isValidName(room))
  {
    session->sendJson(makeErrorResponse("invalid room name"));
    return;
  }

  std::string error;
  if (!storage_.leaveRoom(room, username, &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }
  session->sendJson(makeOkResponse("left room"));
}

void ChatServer::sendRoomMessage(const ChatSessionPtr& session,
                                 const std::string& room,
                                 const std::string& message,
                                 const std::string& clientMessageId,
                                 const std::string& replyToMessageIdText)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  if (message.empty())
  {
    session->sendJson(makeMessageError("message cannot be empty",
                                       clientMessageId));
    return;
  }
  if (!isValidCallId(clientMessageId))
  {
    session->sendJson(makeMessageError("invalid client_message_id",
                                       clientMessageId));
    return;
  }
  const int64_t replyToMessageId = parsePositiveInt64(replyToMessageIdText);
  if (!replyToMessageIdText.empty() && replyToMessageId <= 0)
  {
    session->sendJson(makeMessageError("invalid reply_to_message_id",
                                       clientMessageId));
    return;
  }

  std::vector<std::string> members;
  std::string error;
  if (!storage_.roomMembersForUser(room, username, &members, &error))
  {
    session->sendJson(makeMessageError(error, clientMessageId));
    return;
  }

  const int64_t createdAt = currentTimeSeconds();
  Message savedMessage;
  bool inserted = false;
  if (!storage_.saveRoomMessage(room,
                                username,
                                message,
                                clientMessageId,
                                replyToMessageId,
                                createdAt,
                                &savedMessage,
                                &inserted,
                                &error))
  {
    session->sendJson(makeMessageError(error, clientMessageId));
    return;
  }

  JsonObject event;
  event["type"] = "room";
  event["room"] = room;
  event["from"] = username;
  event["message"] = message;
  event["id"] = int64ToString(savedMessage.id);
  event["created_at"] = int64ToString(savedMessage.createdAt);
  event["persistence_status"] = "stored";
  addMessageLifecycleFields(&event, savedMessage);

  if (inserted)
  {
    const std::string eventLine = makeJsonLine(event);
    const std::vector<muduo::net::TcpConnectionPtr> connections =
        userManager_.findMany(members);
    for (std::vector<muduo::net::TcpConnectionPtr>::const_iterator it =
             connections.begin();
         it != connections.end();
         ++it)
    {
      if (*it)
      {
        (*it)->send(eventLine);
      }
    }
  }

  JsonObject response = makeOkResponse(
      inserted ? "room message stored" : "room message already stored");
  response["action"] = "message_ack";
  response["room"] = room;
  response["id"] = int64ToString(savedMessage.id);
  response["created_at"] = int64ToString(savedMessage.createdAt);
  response["persistence_status"] = "stored";
  response["fanout_status"] = inserted ? "attempted"
                                        : "not_attempted_idempotent_replay";
  response["idempotent_replay"] = inserted ? "false" : "true";
  addMessageLifecycleFields(&response, savedMessage);
  session->sendJson(response);
}

void ChatServer::updateMessageReceipt(const ChatSessionPtr& session,
                                      const std::string& messageIdText,
                                      bool read)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  const int64_t messageId = parsePositiveInt64(messageIdText);
  User user;
  Message existing;
  if (messageId <= 0 || !storage_.findUserByUsername(username, &user) ||
      !storage_.findMessage(messageId, &existing))
  {
    session->sendJson(makeErrorResponse("message not found"));
    return;
  }

  std::vector<std::string> roomMembers;
  std::string error;
  if (existing.conversationType == "private")
  {
    if (existing.receiver != username ||
        !friendService_.areFriends(existing.sender, existing.receiver))
    {
      session->sendJson(makeErrorResponse("message receipt not allowed"));
      return;
    }
  }
  else if (!storage_.roomMembersForUser(existing.roomId,
                                        username,
                                        &roomMembers,
                                        &error))
  {
    session->sendJson(makeErrorResponse("message receipt not allowed"));
    return;
  }

  Message updated;
  if (!storage_.recordMessageReceipt(
          messageId,
          user.id,
          PasswordHasher::tokenDigest(session->sessionToken()),
          read,
          currentTimeSeconds(),
          &updated,
          &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  JsonObject event;
  event["type"] = "message_receipt";
  event["message_id"] = int64ToString(updated.id);
  event["status"] = read ? "read" : "delivered";
  event["delivered_device_count"] =
      int64ToString(updated.deliveredDeviceCount);
  event["read"] = updated.read ? "true" : "false";
  event["conversation_type"] = updated.conversationType;
  event["conversation_id"] = updated.conversationId;
  if (updated.conversationType == "private")
  {
    sendToUser(updated.sender, event);
    sendToUser(updated.receiver, event);
  }
  else
  {
    const std::string line = makeJsonLine(event);
    const std::vector<muduo::net::TcpConnectionPtr> connections =
        userManager_.findMany(roomMembers);
    for (std::size_t i = 0; i < connections.size(); ++i)
    {
      connections[i]->send(line);
    }
  }
}

void ChatServer::recallMessage(const ChatSessionPtr& session,
                               const std::string& messageIdText)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  const int64_t messageId = parsePositiveInt64(messageIdText);
  Message existing;
  if (messageId <= 0 || !storage_.findMessage(messageId, &existing))
  {
    session->sendJson(makeErrorResponse("message not found"));
    return;
  }

  std::vector<std::string> roomMembers;
  std::string error;
  if (existing.conversationType == "room" &&
      !storage_.roomMembersForUser(existing.roomId,
                                   username,
                                   &roomMembers,
                                   &error))
  {
    session->sendJson(makeErrorResponse("message recall not allowed"));
    return;
  }

  Message recalled;
  if (!storage_.recallMessage(username,
                              messageId,
                              currentTimeSeconds(),
                              &recalled,
                              &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  JsonObject event;
  event["type"] = "message_recalled";
  event["message_id"] = int64ToString(recalled.id);
  event["sender"] = recalled.sender;
  event["conversation_type"] = recalled.conversationType;
  event["conversation_id"] = recalled.conversationId;
  event["recalled_at"] = int64ToString(recalled.recalledAt);
  if (recalled.conversationType == "private")
  {
    sendToUser(recalled.sender, event);
    sendToUser(recalled.receiver, event);
  }
  else
  {
    const std::string line = makeJsonLine(event);
    const std::vector<muduo::net::TcpConnectionPtr> connections =
        userManager_.findMany(roomMembers);
    for (std::size_t i = 0; i < connections.size(); ++i)
    {
      connections[i]->send(line);
    }
  }
}

void ChatServer::sendPrivateHistory(const ChatSessionPtr& session,
                                    const std::string& peer,
                                    const std::string& limitText,
                                    const std::string& beforeText)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  if (!isValidName(peer))
  {
    session->sendJson(makeErrorResponse("invalid peer username"));
    return;
  }
  User peerUser;
  if (!storage_.findUserByUsername(peer, &peerUser) ||
      !friendService_.areFriends(username, peerUser.username))
  {
    session->sendJson(makeErrorResponse(
        "private history is limited to accepted friends"));
    return;
  }

  const std::vector<Message> messages =
      storage_.loadPrivateHistory(username,
                                  peerUser.username,
                                  parseHistoryLimit(limitText),
                                  parseBeforeTimestamp(beforeText));
  session->connection()->send(
      buildPrivateHistoryResponse(peerUser.username, messages));
}

void ChatServer::sendRoomHistory(const ChatSessionPtr& session,
                                 const std::string& room,
                                 const std::string& limitText,
                                 const std::string& beforeText)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }
  if (!isValidName(room))
  {
    session->sendJson(makeErrorResponse("invalid room name"));
    return;
  }

  std::vector<std::string> members;
  std::string error;
  if (!storage_.roomMembersForUser(room, username, &members, &error))
  {
    session->sendJson(makeErrorResponse(error));
    return;
  }

  const std::vector<Message> messages =
      storage_.loadRoomHistory(room,
                               parseHistoryLimit(limitText),
                               parseBeforeTimestamp(beforeText));
  session->connection()->send(buildRoomHistoryResponse(room, messages));
}

void ChatServer::searchHistory(const ChatSessionPtr& session,
                               const std::string& conversationType,
                               const std::string& conversationId,
                               const std::string& queryText,
                               const std::string& limitText,
                               const std::string& beforeMessageIdText)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }

  const std::string query = trimCopy(queryText);
  if (query.empty() || query.size() > kMaxSearchQueryBytes)
  {
    session->sendJson(makeErrorResponse(
        "search query must contain 1 to 200 bytes"));
    return;
  }
  if (conversationType != "private" && conversationType != "room")
  {
    session->sendJson(makeErrorResponse("invalid conversation type"));
    return;
  }
  if (!isValidName(conversationId))
  {
    session->sendJson(makeErrorResponse("invalid conversation id"));
    return;
  }

  const int64_t beforeMessageId = parsePositiveInt64(beforeMessageIdText);
  if (!beforeMessageIdText.empty() && beforeMessageId <= 0)
  {
    session->sendJson(makeErrorResponse("invalid before_message_id"));
    return;
  }

  std::string publicConversationId = conversationId;
  std::string storageConversationId;
  if (conversationType == "private")
  {
    User peer;
    if (!storage_.findUserByUsername(conversationId, &peer) ||
        !friendService_.areFriends(username, peer.username))
    {
      session->sendJson(makeErrorResponse(
          "private search is limited to accepted friends"));
      return;
    }
    publicConversationId = peer.username;
    storageConversationId =
        ChatStorage::privateConversationId(username, peer.username);
  }
  else
  {
    std::vector<std::string> members;
    std::string error;
    if (!storage_.roomMembersForUser(conversationId,
                                     username,
                                     &members,
                                     &error))
    {
      session->sendJson(makeErrorResponse(error));
      return;
    }
    storageConversationId = conversationId;
  }

  bool hasMore = false;
  const std::vector<Message> messages = storage_.searchMessages(
      conversationType,
      storageConversationId,
      query,
      parseSearchLimit(limitText),
      beforeMessageId,
      &hasMore);
  session->connection()->send(buildHistorySearchResponse(conversationType,
                                                         publicConversationId,
                                                         query,
                                                         messages,
                                                         hasMore));
}

void ChatServer::handleCallRequest(const ChatSessionPtr& session,
                                   const JsonObject& request)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  std::string username;
  if (!requireLoggedIn(session, &username))
  {
    return;
  }

  const std::string type = fieldOrEmpty(request, "type");
  std::string target = fieldOrEmpty(request, "to");
  const std::string callId = fieldOrEmpty(request, "call_id");

  if (!isValidName(target))
  {
    session->sendJson(makeCallError(username,
                                    callId,
                                    "invalid_target"));
    return;
  }
  User targetUser;
  if (!storage_.findUserByUsername(target, &targetUser))
  {
    session->sendJson(makeCallError(username,
                                    callId,
                                    "target_not_found"));
    return;
  }
  target = targetUser.username;
  if (!isValidCallId(callId))
  {
    session->sendJson(makeCallError(username,
                                    callId,
                                    "invalid_call_id"));
    return;
  }
  if (target == username)
  {
    session->sendJson(makeCallError(username,
                                    callId,
                                    "cannot_call_self"));
    return;
  }

  if (type == "call_invite")
  {
    if (!friendService_.areFriends(username, target))
    {
      session->sendJson(makeCallError(username,
                                      callId,
                                      "friendship_required"));
      return;
    }
    if (fieldOrEmpty(request, "media") != "video")
    {
      session->sendJson(makeCallError(username,
                                      callId,
                                      "unsupported_media"));
      return;
    }

    muduo::net::TcpConnectionPtr targetConnection =
        userManager_.find(target);
    if (!targetConnection)
    {
      session->sendJson(makeCallError(username,
                                      callId,
                                      "target_offline"));
      return;
    }

    std::string reason;
    if (!callManager_.startCall(username, target, callId, &reason))
    {
      if (reason == "caller_busy" || reason == "target_busy")
      {
        session->sendJson(makeCallBusy(username, callId, reason));
      }
      else
      {
        session->sendJson(makeCallError(username, callId, reason));
      }
      return;
    }

    targetConnection = userManager_.find(target);
    if (!targetConnection)
    {
      callManager_.cancelCall(username, target, callId, &reason);
      session->sendJson(makeCallError(username,
                                      callId,
                                      "target_offline"));
      return;
    }

    JsonObject event = makeCallEvent(type,
                                     username,
                                     target,
                                     callId,
                                     std::string());
    event["media"] = "video";
    targetConnection->send(makeJsonLine(event));
    return;
  }

  std::string reason;
  bool valid = false;
  if (type == "call_accept")
  {
    valid = callManager_.acceptCall(username, target, callId, &reason);
  }
  else if (type == "call_reject")
  {
    valid = callManager_.rejectCall(username, target, callId, &reason);
  }
  else if (type == "call_cancel")
  {
    valid = callManager_.cancelCall(username, target, callId, &reason);
  }
  else if (type == "call_timeout")
  {
    valid = callManager_.timeoutCall(username, target, callId, &reason);
  }
  else if (type == "call_hangup")
  {
    valid = callManager_.hangupCall(username, target, callId, &reason);
  }
  else if (type == "webrtc_offer" ||
           type == "webrtc_answer" ||
           type == "ice_candidate")
  {
    const std::string payloadName =
        type == "ice_candidate" ? "candidate" : "sdp";
    const std::string rawPayload = fieldOrEmpty(request, payloadName);
    if (rawPayload.empty() || rawPayload[0] != '{')
    {
      session->sendJson(makeCallError(username,
                                      callId,
                                      "invalid_signaling_payload"));
      return;
    }
    if (!callManager_.validateSignaling(username,
                                        target,
                                        callId,
                                        type,
                                        &reason))
    {
      session->sendJson(makeCallError(username, callId, reason));
      return;
    }

    const muduo::net::TcpConnectionPtr targetConnection =
        userManager_.find(target);
    if (!targetConnection)
    {
      callManager_.hangupCall(username, target, callId, &reason);
      session->sendJson(makeCallError(username,
                                      callId,
                                      "target_offline"));
      return;
    }

    targetConnection->send(buildSignalingEvent(type,
                                               username,
                                               target,
                                               callId,
                                               payloadName,
                                               rawPayload));
    return;
  }

  if (!valid)
  {
    session->sendJson(makeCallError(username, callId, reason));
    return;
  }

  const muduo::net::TcpConnectionPtr targetConnection =
      userManager_.find(target);
  if (targetConnection)
  {
    std::string eventReason;
    if (type == "call_reject")
    {
      eventReason = fieldOrEmpty(request, "reason");
      if (eventReason.empty())
      {
        eventReason = "rejected";
      }
    }
    else if (type == "call_timeout")
    {
      eventReason = "timeout";
    }
    targetConnection->send(makeJsonLine(
        makeCallEvent(type, username, target, callId, eventReason)));
  }
  else if (type == "call_accept")
  {
    callManager_.hangupCall(username, target, callId, &reason);
    session->sendJson(makeCallError(username,
                                    callId,
                                    "target_offline"));
  }
}

void ChatServer::onConnection(const muduo::net::TcpConnectionPtr& connection)
{
  LOG_INFO << connection->peerAddress().toIpPort() << " -> "
           << connection->localAddress().toIpPort() << " is "
           << (connection->connected() ? "connected" : "disconnected");

  if (connection->connected())
  {
    metrics_.recordConnectionOpened();
    ChatSessionPtr session(new ChatSession(this, connection));
    connection->setContext(session);
    session->sendJson(makeOkResponse("connected"));
  }
  else
  {
    const ChatSessionPtr session = findSession(connection);
    if (session)
    {
      logout(session, false);
    }
    connection->setContext(boost::any());
    metrics_.recordConnectionDropped();
  }
}

void ChatServer::onMessage(const muduo::net::TcpConnectionPtr& connection,
                           muduo::net::Buffer* buffer,
                           muduo::Timestamp receiveTime)
{
  const ChatSessionPtr session = findSession(connection);
  if (!session)
  {
    return;
  }

  while (true)
  {
    const char* eol = buffer->findEOL();
    if (eol == NULL)
    {
      break;
    }

    std::string line(buffer->peek(), eol);
    buffer->retrieveUntil(eol + 1);
    if (!line.empty() && line[line.size() - 1] == '\r')
    {
      line.resize(line.size() - 1);
    }
    if (line.empty())
    {
      continue;
    }

    JsonObject request;
    std::string error;
    if (!parseJsonObject(line, &request, &error))
    {
      session->sendJson(makeErrorResponse("invalid json: " + error));
      continue;
    }

    LOG_INFO << connection->name() << " request at "
             << receiveTime.toString();
    metrics_.recordMessage(requestLatencyMicros(request, receiveTime));
    session->handleRequest(request);
  }

  if (buffer->readableBytes() > kMaxRequestLineBytes)
  {
    session->sendJson(makeErrorResponse("request line is too large"));
    connection->forceClose();
  }
}

ChatSessionPtr ChatServer::findSession(
    const muduo::net::TcpConnectionPtr& connection)
{
  return sessionFromConnection(connection);
}

bool ChatServer::requireLoggedIn(const ChatSessionPtr& session,
                                 std::string* username)
{
  *username = session->username();
  if (username->empty())
  {
    session->sendJson(makeErrorResponse("login required"));
    return false;
  }
  return true;
}

bool ChatServer::bindAuthenticatedSession(const ChatSessionPtr& session,
                                          const User& user,
                                          const std::string& token,
                                          std::string* error)
{
  bool becameOnline = false;
  if (!userManager_.login(user.username,
                          session->connection(),
                          &becameOnline,
                          error))
  {
    return false;
  }
  session->setAuthenticated(user.username, token);
  if (becameOnline)
  {
    notifyFriendPresence(user.username, true);
  }
  return true;
}

void ChatServer::clearAuthenticatedSessionLocked(
    const ChatSessionPtr& session)
{
  const std::string username = session->username();
  if (username.empty())
  {
    return;
  }

  bool becameOffline = false;
  userManager_.logout(username, session->connection(), &becameOffline);
  if (becameOffline)
  {
    CallDisconnectEvent callEvent;
    if (callManager_.removeUser(username, &callEvent))
    {
      std::string type = "call_hangup";
      if (callEvent.disconnectedState == kCallCalling)
      {
        type = "call_cancel";
      }
      else if (callEvent.disconnectedState == kCallRinging)
      {
        type = "call_reject";
      }
      sendToUser(callEvent.peer,
                 makeCallEvent(type,
                               username,
                               callEvent.peer,
                               callEvent.callId,
                               "peer_disconnected"));
    }
    notifyFriendPresence(username, false);
  }
  session->clearAuthentication();
}

void ChatServer::disconnectSessionIdLocked(const std::string& username,
                                           const std::string& sessionId,
                                           const std::string& reason)
{
  const std::vector<muduo::net::TcpConnectionPtr> connections =
      userManager_.findAll(username);
  for (std::size_t i = 0; i < connections.size(); ++i)
  {
    const ChatSessionPtr target = sessionFromConnection(connections[i]);
    if (!target || target->sessionToken().empty() ||
        !PasswordHasher::constantTimeEquals(
            PasswordHasher::tokenDigest(target->sessionToken()), sessionId))
    {
      continue;
    }

    JsonObject event;
    event["type"] = "session_revoked";
    event["session_id"] = sessionId;
    event["reason"] = reason;
    target->sendJson(event);
    clearAuthenticatedSessionLocked(target);
    target->connection()->shutdown();
  }
}

void ChatServer::disconnectOtherSessionsLocked(
    const std::string& username,
    const std::string& currentSessionId,
    const std::string& reason)
{
  const std::vector<muduo::net::TcpConnectionPtr> connections =
      userManager_.findAll(username);
  for (std::size_t i = 0; i < connections.size(); ++i)
  {
    const ChatSessionPtr target = sessionFromConnection(connections[i]);
    if (!target || target->sessionToken().empty())
    {
      continue;
    }
    const std::string sessionId =
        PasswordHasher::tokenDigest(target->sessionToken());
    if (PasswordHasher::constantTimeEquals(sessionId, currentSessionId))
    {
      continue;
    }

    JsonObject event;
    event["type"] = "session_revoked";
    event["session_id"] = sessionId;
    event["reason"] = reason;
    target->sendJson(event);
    clearAuthenticatedSessionLocked(target);
    target->connection()->shutdown();
  }
}

void ChatServer::notifyFriendPresence(const std::string& username,
                                      bool online)
{
  std::lock_guard<std::recursive_mutex> accessLock(accessControlMutex_);
  User user;
  if (!storage_.findUserByUsername(username, &user))
  {
    return;
  }
  const std::vector<UserSummary> friends = friendService_.friends(user.id);
  JsonObject event;
  event["type"] = online ? "friend_online" : "friend_offline";
  event["username"] = username;
  event["online"] = online ? "true" : "false";
  for (std::size_t i = 0; i < friends.size(); ++i)
  {
    sendToUser(friends[i].username, event);
  }
}

void ChatServer::sendToUser(const std::string& username,
                            const JsonObject& event)
{
  const std::string line = makeJsonLine(event);
  const std::vector<muduo::net::TcpConnectionPtr> connections =
      userManager_.findAll(username);
  for (std::size_t i = 0; i < connections.size(); ++i)
  {
    connections[i]->send(line);
  }
}

int64_t ChatServer::requestLatencyMicros(
    const JsonObject& request,
    muduo::Timestamp receiveTime) const
{
  const int64_t nowMicros = muduo::Timestamp::now().microSecondsSinceEpoch();
  JsonObject::const_iterator it = request.find("sent_at_us");
  if (it != request.end())
  {
    char* end = NULL;
    const int64_t sentMicros = strtoll(it->second.c_str(), &end, 10);
    if (end != it->second.c_str() && sentMicros > 0 &&
        nowMicros >= sentMicros)
    {
      return nowMicros - sentMicros;
    }
  }

  return nowMicros - receiveTime.microSecondsSinceEpoch();
}

void ChatServer::printPerformanceStats()
{
  const MetricsSnapshot snapshot =
      metrics_.snapshotAndReset(userManager_.onlineCount(),
                                storage_.activeRoomCount(),
                                kMetricsIntervalSeconds);

  std::ostringstream stream;
  stream << "stats online_users=" << snapshot.onlineUsers
         << " active_rooms=" << snapshot.activeRooms
         << " messages_per_second=" << snapshot.messagesPerSecond
         << " average_latency_us=" << snapshot.averageLatencyMicros
         << " total_messages=" << snapshot.totalMessages
         << " total_connections=" << snapshot.totalConnections
         << " dropped_connections=" << snapshot.droppedConnections;

  const std::string line = stream.str();
  LOG_INFO << line;
  printf("%s\n", line.c_str());
  fflush(stdout);
}

}  // namespace chatservice

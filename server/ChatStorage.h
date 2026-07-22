#ifndef CHATSERVICE_SERVER_CHATSTORAGE_H
#define CHATSERVICE_SERVER_CHATSTORAGE_H

#include <stdint.h>

#include <cstddef>
#include <mutex>
#include <string>
#include <vector>

struct sqlite3;

namespace chatservice
{

struct User
{
  int64_t id;
  std::string username;
  std::string displayName;
  std::string passwordHash;
  std::string avatarUrl;
  int64_t createdAt;
  int64_t updatedAt;
  int64_t lastLoginAt;
  std::string status;
  std::string bio;
};

struct UserSummary
{
  int64_t id;
  std::string username;
  std::string displayName;
  std::string avatarUrl;
  std::string status;
};

struct SessionRecord
{
  std::string sessionId;
  int64_t createdAt;
  int64_t lastSeenAt;
  int64_t expiresAt;
};

struct FriendRequest
{
  int64_t id;
  int64_t fromUserId;
  std::string fromUsername;
  std::string fromDisplayName;
  int64_t toUserId;
  std::string toUsername;
  std::string status;
  int64_t createdAt;
};

struct FileRecord
{
  std::string fileId;
  int64_t userId;
  std::string uploader;
  std::string originalFilename;
  std::string storedFilename;
  std::string mimeType;
  int64_t size;
  std::string url;
  std::string checksum;
  int64_t createdAt;
};

struct Message
{
  int64_t id;
  std::string conversationType;
  std::string conversationId;
  std::string sender;
  std::string receiver;
  std::string roomId;
  std::string content;
  int64_t createdAt;
  std::string messageType;
  std::string fileId;
  FileRecord file;
  std::string clientMessageId;
  int64_t replyToMessageId;
  std::string replySender;
  std::string replyPreview;
  bool replyRecalled;
  int64_t recalledAt;
  int deliveredDeviceCount;
  bool read;
  std::string payloadDigest;
};

class ChatStorage
{
 public:
  ChatStorage();
  ~ChatStorage();

  bool init(const std::string& dbPath);

  bool createUser(const std::string& username,
                  const std::string& displayName,
                  const std::string& passwordHash,
                  int64_t timestamp,
                  User* user,
                  std::string* error);
  bool findUserByUsername(const std::string& username, User* user);
  bool findUserById(int64_t userId, User* user);
  bool updateLastLogin(int64_t userId, int64_t timestamp);

  bool createSession(int64_t userId,
                     const std::string& tokenHash,
                     int64_t createdAt,
                     int64_t expiresAt);
  bool validateSession(const std::string& tokenHash,
                       int64_t now,
                       User* user);
  bool revokeSession(const std::string& tokenHash, int64_t timestamp);
  std::vector<SessionRecord> listActiveSessions(int64_t userId,
                                                int64_t now);
  bool revokeSessionForUser(int64_t userId,
                            const std::string& sessionId,
                            int64_t timestamp);
  bool revokeOtherSessions(int64_t userId,
                           const std::string& currentTokenHash,
                           int64_t timestamp);
  bool updatePasswordAndRevokeOtherSessions(
      int64_t userId,
      const std::string& passwordHash,
      const std::string& currentTokenHash,
      int64_t timestamp);

  std::vector<UserSummary> searchUsers(int64_t requesterId,
                                       const std::string& query,
                                       int limit);
  std::vector<UserSummary> listFriends(int64_t userId);
  std::vector<FriendRequest> listIncomingFriendRequests(int64_t userId);
  std::vector<FriendRequest> listPendingFriendRequests(int64_t userId);
  bool createFriendRequest(int64_t requesterId,
                           const std::string& targetUsername,
                           int64_t timestamp,
                           FriendRequest* request,
                           std::string* error);
  bool respondToFriendRequest(int64_t userId,
                              int64_t requestId,
                              bool accept,
                              int64_t timestamp,
                              std::string* peerUsername,
                              std::string* error);
  bool removeFriend(int64_t userId,
                    const std::string& peerUsername,
                    std::string* error);
  bool areFriends(const std::string& userA, const std::string& userB);
  bool blockUser(int64_t blockerId,
                 const std::string& blockedUsername,
                 int64_t timestamp,
                 UserSummary* blockedUser,
                 std::string* error);
  bool unblockUser(int64_t blockerId,
                   const std::string& blockedUsername,
                   std::string* error);
  std::vector<UserSummary> listBlockedUsers(int64_t blockerId);
  bool blocksEitherDirection(const std::string& userA,
                             const std::string& userB);

  bool createRoom(const std::string& room,
                  const std::string& creatorUsername,
                  int64_t timestamp,
                  std::string* error);
  bool joinRoom(const std::string& room,
                const std::string& username,
                int64_t timestamp,
                std::string* error);
  bool leaveRoom(const std::string& room,
                 const std::string& username,
                 std::string* error);
  bool roomMembersForUser(const std::string& room,
                          const std::string& username,
                          std::vector<std::string>* members,
                          std::string* error);
  int64_t activeRoomCount();

  bool savePrivateMessage(const std::string& sender,
                          const std::string& receiver,
                          const std::string& content,
                          int64_t timestamp,
                          int64_t* insertedId = NULL);
  bool savePrivateMessage(const std::string& sender,
                          const std::string& receiver,
                          const std::string& content,
                          const std::string& clientMessageId,
                          int64_t replyToMessageId,
                          int64_t timestamp,
                          Message* message,
                          bool* inserted,
                          std::string* error);
  bool savePrivateFileMessage(const std::string& sender,
                              const std::string& receiver,
                              const std::string& fileId,
                              int64_t timestamp,
                              int64_t* insertedId = NULL);
  bool savePrivateFileMessage(const std::string& sender,
                              const std::string& receiver,
                              const std::string& fileId,
                              const std::string& clientMessageId,
                              int64_t timestamp,
                              Message* message,
                              bool* inserted,
                              std::string* error);

  bool saveRoomMessage(const std::string& roomId,
                       const std::string& sender,
                       const std::string& content,
                       int64_t timestamp,
                       int64_t* insertedId = NULL);
  bool saveRoomMessage(const std::string& roomId,
                       const std::string& sender,
                       const std::string& content,
                       const std::string& clientMessageId,
                       int64_t replyToMessageId,
                       int64_t timestamp,
                       Message* message,
                       bool* inserted,
                       std::string* error);

  bool findMessage(int64_t messageId, Message* message);
  bool recordMessageReceipt(int64_t messageId,
                            int64_t userId,
                            const std::string& sessionId,
                            bool read,
                            int64_t timestamp,
                            Message* message,
                            std::string* error);
  bool recallMessage(const std::string& sender,
                     int64_t messageId,
                     int64_t timestamp,
                     Message* message,
                     std::string* error);

  std::vector<Message> loadPrivateHistory(const std::string& userA,
                                          const std::string& userB,
                                          int limit,
                                          int64_t beforeTimestamp);

  std::vector<Message> loadRoomHistory(const std::string& roomId,
                                       int limit,
                                       int64_t beforeTimestamp);

  std::vector<Message> searchMessages(const std::string& conversationType,
                                      const std::string& conversationId,
                                      const std::string& query,
                                      int limit,
                                      int64_t beforeMessageId,
                                      bool* hasMore);

  bool dumpAllMessagesJson(const std::string& outputPath,
                           std::string* error);

  bool saveFile(const FileRecord& file, std::string* error);
  bool findFile(const std::string& fileId, FileRecord* file);
  bool findAccessibleFile(const std::string& username,
                          const std::string& fileId,
                          FileRecord* file);

  static std::string privateConversationId(const std::string& userA,
                                           const std::string& userB);

 private:
  bool exec(const char* sql);
  bool migrate();
  bool columnExists(const char* table, const char* column);
  void close();

  sqlite3* db_;
  std::mutex mutex_;
};

}  // namespace chatservice

#endif  // CHATSERVICE_SERVER_CHATSTORAGE_H

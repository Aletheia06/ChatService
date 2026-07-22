#ifndef CHATSERVICE_SERVER_SERVICES_FRIENDSERVICE_H
#define CHATSERVICE_SERVER_SERVICES_FRIENDSERVICE_H

#include "server/ChatStorage.h"

#include <string>
#include <vector>

namespace chatservice
{

class FriendService
{
 public:
  explicit FriendService(ChatStorage* storage);

  std::vector<UserSummary> searchUsers(int64_t requesterId,
                                       const std::string& query) const;
  std::vector<UserSummary> friends(int64_t userId) const;
  std::vector<FriendRequest> incomingRequests(int64_t userId) const;
  std::vector<FriendRequest> pendingRequests(int64_t userId) const;
  bool sendRequest(int64_t requesterId,
                   const std::string& targetUsername,
                   FriendRequest* request,
                   std::string* error);
  bool respondToRequest(int64_t userId,
                        int64_t requestId,
                        bool accept,
                        std::string* peerUsername,
                        std::string* error);
  bool removeFriend(int64_t userId,
                    const std::string& peerUsername,
                    std::string* error);
  bool areFriends(const std::string& userA,
                  const std::string& userB) const;
  bool blockUser(int64_t blockerId,
                 const std::string& blockedUsername,
                 UserSummary* blockedUser,
                 std::string* error);
  bool unblockUser(int64_t blockerId,
                   const std::string& blockedUsername,
                   std::string* error);
  std::vector<UserSummary> blockedUsers(int64_t blockerId) const;
  bool blocksEitherDirection(const std::string& userA,
                             const std::string& userB) const;

 private:
  ChatStorage* storage_;
};

}  // namespace chatservice

#endif  // CHATSERVICE_SERVER_SERVICES_FRIENDSERVICE_H

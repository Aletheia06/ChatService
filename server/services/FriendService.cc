#include "server/services/FriendService.h"

#include <ctime>

namespace chatservice
{

FriendService::FriendService(ChatStorage* storage)
  : storage_(storage)
{
}

std::vector<UserSummary> FriendService::searchUsers(
    int64_t requesterId,
    const std::string& query) const
{
  return storage_->searchUsers(requesterId, query, 20);
}

std::vector<UserSummary> FriendService::friends(int64_t userId) const
{
  return storage_->listFriends(userId);
}

std::vector<FriendRequest> FriendService::incomingRequests(
    int64_t userId) const
{
  return storage_->listIncomingFriendRequests(userId);
}

std::vector<FriendRequest> FriendService::pendingRequests(
    int64_t userId) const
{
  return storage_->listPendingFriendRequests(userId);
}

bool FriendService::sendRequest(int64_t requesterId,
                                const std::string& targetUsername,
                                FriendRequest* request,
                                std::string* error)
{
  return storage_->createFriendRequest(requesterId,
                                       targetUsername,
                                       static_cast<int64_t>(time(NULL)),
                                       request,
                                       error);
}

bool FriendService::respondToRequest(int64_t userId,
                                     int64_t requestId,
                                     bool accept,
                                     std::string* peerUsername,
                                     std::string* error)
{
  return storage_->respondToFriendRequest(userId,
                                          requestId,
                                          accept,
                                          static_cast<int64_t>(time(NULL)),
                                          peerUsername,
                                          error);
}

bool FriendService::removeFriend(int64_t userId,
                                 const std::string& peerUsername,
                                 std::string* error)
{
  return storage_->removeFriend(userId, peerUsername, error);
}

bool FriendService::areFriends(const std::string& userA,
                               const std::string& userB) const
{
  return storage_->areFriends(userA, userB);
}

bool FriendService::blockUser(int64_t blockerId,
                              const std::string& blockedUsername,
                              UserSummary* blockedUser,
                              std::string* error)
{
  return storage_->blockUser(blockerId,
                             blockedUsername,
                             static_cast<int64_t>(time(NULL)),
                             blockedUser,
                             error);
}

bool FriendService::unblockUser(int64_t blockerId,
                                const std::string& blockedUsername,
                                std::string* error)
{
  return storage_->unblockUser(blockerId, blockedUsername, error);
}

std::vector<UserSummary> FriendService::blockedUsers(int64_t blockerId) const
{
  return storage_->listBlockedUsers(blockerId);
}

bool FriendService::blocksEitherDirection(const std::string& userA,
                                          const std::string& userB) const
{
  return storage_->blocksEitherDirection(userA, userB);
}

}  // namespace chatservice

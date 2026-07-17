#include "server/ChatStorage.h"
#include "server/services/AuthService.h"
#include "server/services/FriendService.h"

#include <cstdio>
#include <string>
#include <vector>

namespace
{

void removeDatabase(const std::string& path)
{
  std::remove(path.c_str());
  std::remove((path + "-wal").c_str());
  std::remove((path + "-shm").c_str());
}

}  // namespace

int main()
{
  const std::string path = "chat_history_search_test.sqlite3";
  removeDatabase(path);

  chatservice::ChatStorage storage;
  if (!storage.init(path))
  {
    return 1;
  }

  chatservice::AuthService auth(&storage);
  chatservice::FriendService friends(&storage);
  chatservice::User alice;
  chatservice::User bob;
  std::string error;
  if (!auth.registerUser("search_alice",
                         "Search Alice",
                         "search-alice-password",
                         &alice,
                         &error) ||
      !auth.registerUser("search_bob",
                         "Search Bob",
                         "search-bob-password",
                         &bob,
                         &error))
  {
    return 2;
  }

  chatservice::FriendRequest request;
  std::string peer;
  if (!friends.sendRequest(alice.id, bob.username, &request, &error) ||
      !friends.respondToRequest(bob.id, request.id, true, &peer, &error))
  {
    return 3;
  }

  chatservice::Message first;
  chatservice::Message second;
  chatservice::Message third;
  bool inserted = false;
  if (!storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "Needle oldest",
                                  "search-private-1",
                                  0,
                                  1000,
                                  &first,
                                  &inserted,
                                  &error) ||
      !storage.savePrivateMessage(bob.username,
                                  alice.username,
                                  "middle without match",
                                  "search-private-2",
                                  0,
                                  1001,
                                  &second,
                                  &inserted,
                                  &error) ||
      !storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "needle newest",
                                  "search-private-3",
                                  0,
                                  1002,
                                  &third,
                                  &inserted,
                                  &error))
  {
    return 4;
  }

  bool hasMore = false;
  std::vector<chatservice::Message> page = storage.searchMessages(
      "private",
      chatservice::ChatStorage::privateConversationId(alice.username,
                                                      bob.username),
      "NEEDLE",
      1,
      0,
      &hasMore);
  if (page.size() != 1 || page[0].id != third.id || !hasMore)
  {
    return 5;
  }

  page = storage.searchMessages(
      "private",
      chatservice::ChatStorage::privateConversationId(alice.username,
                                                      bob.username),
      "needle",
      1,
      page.back().id,
      &hasMore);
  if (page.size() != 1 || page[0].id != first.id || hasMore)
  {
    return 6;
  }

  chatservice::Message percent;
  chatservice::Message wildcardDecoy;
  if (!storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "literal 100% done",
                                  "search-private-4",
                                  0,
                                  1003,
                                  &percent,
                                  &inserted,
                                  &error) ||
      !storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "literal 100X done",
                                  "search-private-5",
                                  0,
                                  1004,
                                  &wildcardDecoy,
                                  &inserted,
                                  &error))
  {
    return 7;
  }
  page = storage.searchMessages(
      "private",
      chatservice::ChatStorage::privateConversationId(alice.username,
                                                      bob.username),
      "100%",
      20,
      0,
      &hasMore);
  if (page.size() != 1 || page[0].id != percent.id)
  {
    return 8;
  }

  chatservice::Message underscore;
  chatservice::Message underscoreDecoy;
  chatservice::Message backslash;
  if (!storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "literal a_b value",
                                  "search-private-underscore",
                                  0,
                                  1005,
                                  &underscore,
                                  &inserted,
                                  &error) ||
      !storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "literal acb value",
                                  "search-private-underscore-decoy",
                                  0,
                                  1006,
                                  &underscoreDecoy,
                                  &inserted,
                                  &error) ||
      !storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "literal C:\\temp value",
                                  "search-private-backslash",
                                  0,
                                  1007,
                                  &backslash,
                                  &inserted,
                                  &error))
  {
    return 15;
  }
  page = storage.searchMessages(
      "private",
      chatservice::ChatStorage::privateConversationId(alice.username,
                                                      bob.username),
      "a_b",
      20,
      0,
      &hasMore);
  if (page.size() != 1 || page[0].id != underscore.id)
  {
    return 16;
  }
  page = storage.searchMessages(
      "private",
      chatservice::ChatStorage::privateConversationId(alice.username,
                                                      bob.username),
      "C:\\t",
      20,
      0,
      &hasMore);
  if (page.size() != 1 || page[0].id != backslash.id)
  {
    return 17;
  }

  chatservice::FileRecord file;
  file.fileId = "search-file";
  file.userId = alice.id;
  file.uploader = alice.username;
  file.originalFilename = "needle.txt";
  file.storedFilename = "search-file.txt";
  file.mimeType = "text/plain";
  file.size = 6;
  file.url = "/uploads/search-file.txt";
  file.checksum = std::string(64, '1');
  file.createdAt = 1008;
  int64_t fileMessageId = 0;
  if (!storage.saveFile(file, &error) ||
      !storage.savePrivateFileMessage(alice.username,
                                      bob.username,
                                      file.fileId,
                                      1008,
                                      &fileMessageId))
  {
    return 9;
  }
  page = storage.searchMessages(
      "private",
      chatservice::ChatStorage::privateConversationId(alice.username,
                                                      bob.username),
      "needle.txt",
      20,
      0,
      &hasMore);
  if (!page.empty())
  {
    return 10;
  }

  if (!storage.recallMessage(alice.username,
                             third.id,
                             1100,
                             &third,
                             &error))
  {
    return 11;
  }
  page = storage.searchMessages(
      "private",
      chatservice::ChatStorage::privateConversationId(alice.username,
                                                      bob.username),
      "needle",
      20,
      0,
      &hasMore);
  if (page.size() != 1 || page[0].id != first.id)
  {
    return 12;
  }

  if (!storage.createRoom("search-room", alice.username, 1100, &error) ||
      !storage.joinRoom("search-room", alice.username, 1101, &error) ||
      !storage.saveRoomMessage("search-room",
                               alice.username,
                               "room needle",
                               "search-room-1",
                               0,
                               1102,
                               &first,
                               &inserted,
                               &error))
  {
    return 13;
  }
  page = storage.searchMessages("room",
                                "search-room",
                                "needle",
                                20,
                                0,
                                &hasMore);
  if (page.size() != 1 || page[0].roomId != "search-room" || hasMore)
  {
    return 14;
  }

  removeDatabase(path);
  return 0;
}

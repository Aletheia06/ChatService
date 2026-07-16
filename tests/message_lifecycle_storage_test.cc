#include "server/ChatStorage.h"
#include "server/services/AuthService.h"
#include "server/services/FriendService.h"

#include <cstdio>
#include <string>
#include <vector>

int main()
{
  const std::string path = "chat_message_lifecycle_test.sqlite3";
  std::remove(path.c_str());
  std::remove((path + "-wal").c_str());
  std::remove((path + "-shm").c_str());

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
  if (!auth.registerUser("lifecycle_alice",
                         "Lifecycle Alice",
                         "lifecycle-alice-password",
                         &alice,
                         &error) ||
      !auth.registerUser("lifecycle_bob",
                         "Lifecycle Bob",
                         "lifecycle-bob-password",
                         &bob,
                         &error))
  {
    return 2;
  }
  chatservice::FriendRequest request;
  std::string peer;
  if (!friends.sendRequest(alice.id, bob.username, &request, &error) ||
      !friends.respondToRequest(bob.id,
                                request.id,
                                true,
                                &peer,
                                &error))
  {
    return 3;
  }
  chatservice::FileRecord firstFile;
  firstFile.fileId = "phase6-file-one";
  firstFile.userId = alice.id;
  firstFile.uploader = alice.username;
  firstFile.originalFilename = "one.txt";
  firstFile.storedFilename = "phase6-file-one.txt";
  firstFile.mimeType = "text/plain";
  firstFile.size = 3;
  firstFile.url = "/uploads/phase6-file-one.txt";
  firstFile.checksum = std::string(64, '1');
  firstFile.createdAt = 900;
  chatservice::FileRecord secondFile = firstFile;
  secondFile.fileId = "phase6-file-two";
  secondFile.originalFilename = "two.txt";
  secondFile.storedFilename = "phase6-file-two.txt";
  secondFile.url = "/uploads/phase6-file-two.txt";
  secondFile.checksum = std::string(64, '2');
  if (!storage.saveFile(firstFile, &error) ||
      !storage.saveFile(secondFile, &error))
  {
    return 16;
  }

  const std::string firstClientId =
      "11111111-1111-4111-8111-111111111111";
  chatservice::Message first;
  bool inserted = false;
  if (!storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "first message",
                                  firstClientId,
                                  0,
                                  1000,
                                  &first,
                                  &inserted,
                                  &error) ||
      !inserted || first.id <= 0 || first.clientMessageId != firstClientId)
  {
    return 4;
  }

  chatservice::Message duplicate;
  if (!storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "first message",
                                  firstClientId,
                                  0,
                                  1005,
                                  &duplicate,
                                  &inserted,
                                  &error) ||
      inserted || duplicate.id != first.id || duplicate.createdAt != 1000)
  {
    return 5;
  }
  if (storage.savePrivateMessage(alice.username,
                                 bob.username,
                                 "changed payload",
                                 firstClientId,
                                 0,
                                 1006,
                                 &duplicate,
                                 &inserted,
                                 &error))
  {
    return 6;
  }

  chatservice::Message sameIdDifferentSender;
  if (!storage.savePrivateMessage(bob.username,
                                  alice.username,
                                  "same id, other sender",
                                  firstClientId,
                                  0,
                                  1007,
                                  &sameIdDifferentSender,
                                  &inserted,
                                  &error) ||
      !inserted || sameIdDifferentSender.id == first.id)
  {
    return 7;
  }

  chatservice::Message reply;
  if (!storage.savePrivateMessage(bob.username,
                                  alice.username,
                                  "reply message",
                                  "22222222-2222-4222-8222-222222222222",
                                  first.id,
                                  1008,
                                  &reply,
                                  &inserted,
                                  &error) ||
      !inserted || reply.replyToMessageId != first.id ||
      reply.replySender != alice.username ||
      reply.replyPreview != "first message" || reply.replyRecalled)
  {
    return 8;
  }

  chatservice::Message roomMessage;
  if (!storage.createRoom("lifecycle-room",
                          alice.username,
                          1008,
                          &error) ||
      !storage.joinRoom("lifecycle-room",
                        alice.username,
                        1008,
                        &error) ||
      !storage.saveRoomMessage("lifecycle-room",
                               alice.username,
                               "room message",
                               "33333333-3333-4333-8333-333333333333",
                               0,
                               1009,
                               &roomMessage,
                               &inserted,
                               &error) ||
      storage.savePrivateMessage(bob.username,
                                 alice.username,
                                 "cross conversation reply",
                                 "44444444-4444-4444-8444-444444444444",
                                 roomMessage.id,
                                 1010,
                                 &duplicate,
                                 &inserted,
                                 &error))
  {
    return 9;
  }

  chatservice::Message receipt;
  if (!storage.recordMessageReceipt(first.id,
                                    bob.id,
                                    std::string(64, 'a'),
                                    false,
                                    1011,
                                    &receipt,
                                    &error) ||
      receipt.deliveredDeviceCount != 1 || receipt.read)
  {
    return 10;
  }
  if (!storage.recordMessageReceipt(first.id,
                                    bob.id,
                                    std::string(64, 'b'),
                                    false,
                                    1012,
                                    &receipt,
                                    &error) ||
      receipt.deliveredDeviceCount != 2 || receipt.read ||
      !storage.recordMessageReceipt(first.id,
                                    bob.id,
                                    std::string(64, 'a'),
                                    true,
                                    1013,
                                    &receipt,
                                    &error) ||
      receipt.deliveredDeviceCount != 2 || !receipt.read)
  {
    return 11;
  }
  if (storage.recordMessageReceipt(first.id,
                                   alice.id,
                                   std::string(64, 'c'),
                                   true,
                                   1014,
                                   &receipt,
                                   &error))
  {
    return 12;
  }

  chatservice::Message late;
  if (!storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "too late to recall",
                                  "55555555-5555-4555-8555-555555555555",
                                  0,
                                  1020,
                                  &late,
                                  &inserted,
                                  &error) ||
      storage.recallMessage(alice.username,
                            late.id,
                            1141,
                            &duplicate,
                            &error) ||
      storage.recallMessage(bob.username,
                            first.id,
                            1100,
                            &duplicate,
                            &error) ||
      !storage.recallMessage(alice.username,
                             first.id,
                             1100,
                             &duplicate,
                             &error) ||
      duplicate.recalledAt != 1100 || !duplicate.content.empty())
  {
    return 13;
  }

  chatservice::Message recalledReplay;
  if (!storage.savePrivateMessage(alice.username,
                                  bob.username,
                                  "first message",
                                  firstClientId,
                                  0,
                                  1200,
                                  &recalledReplay,
                                  &inserted,
                                  &error) ||
      inserted || recalledReplay.id != first.id ||
      recalledReplay.recalledAt != 1100)
  {
    return 15;
  }
  if (storage.savePrivateMessage(alice.username,
                                 bob.username,
                                 "changed after recall",
                                 firstClientId,
                                 0,
                                 1201,
                                 &recalledReplay,
                                 &inserted,
                                 &error))
  {
    return 17;
  }

  const std::string fileClientId =
      "66666666-6666-4666-8666-666666666666";
  chatservice::Message fileMessage;
  if (!storage.savePrivateFileMessage(alice.username,
                                      bob.username,
                                      firstFile.fileId,
                                      fileClientId,
                                      1300,
                                      &fileMessage,
                                      &inserted,
                                      &error) ||
      !inserted ||
      !storage.recallMessage(alice.username,
                             fileMessage.id,
                             1310,
                             &recalledReplay,
                             &error) ||
      !storage.savePrivateFileMessage(alice.username,
                                      bob.username,
                                      firstFile.fileId,
                                      fileClientId,
                                      1311,
                                      &recalledReplay,
                                      &inserted,
                                      &error) ||
      inserted || recalledReplay.id != fileMessage.id ||
      storage.savePrivateFileMessage(alice.username,
                                     bob.username,
                                     secondFile.fileId,
                                     fileClientId,
                                     1312,
                                     &recalledReplay,
                                     &inserted,
                                     &error))
  {
    return 18;
  }

  const std::vector<chatservice::Message> history =
      storage.loadPrivateHistory(alice.username, bob.username, 50, 0);
  bool foundReply = false;
  for (std::size_t i = 0; i < history.size(); ++i)
  {
    if (history[i].id == reply.id)
    {
      foundReply = history[i].replyToMessageId == first.id &&
          history[i].replyRecalled && history[i].replyPreview.empty();
    }
  }
  if (!foundReply)
  {
    return 14;
  }

  return 0;
}

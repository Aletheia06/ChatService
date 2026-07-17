#include "server/ChatStorage.h"
#include "server/services/AuthService.h"

#include <cstdio>
#include <string>
#include <vector>

int main()
{
  const std::string path = "chat_room_persistence_test.sqlite3";
  std::remove(path.c_str());
  std::remove((path + "-wal").c_str());
  std::remove((path + "-shm").c_str());

  const std::string room = "persistent-room";
  std::string error;
  chatservice::User alice;
  chatservice::User bob;
  chatservice::User charlie;

  {
    chatservice::ChatStorage storage;
    if (!storage.init(path))
    {
      return 1;
    }
    chatservice::AuthService auth(&storage);
    if (!auth.registerUser("room_alice",
                           "Room Alice",
                           "room-alice-password",
                           &alice,
                           &error) ||
        !auth.registerUser("room_bob",
                           "Room Bob",
                           "room-bob-password",
                           &bob,
                           &error) ||
        !auth.registerUser("room_charlie",
                           "Room Charlie",
                           "room-charlie-password",
                           &charlie,
                           &error))
    {
      return 2;
    }

    if (!storage.createRoom(room, alice.username, 1000, &error) ||
        storage.createRoom(room, bob.username, 1001, &error) ||
        storage.createRoom("ghost-room", "missing-user", 1002, &error))
    {
      return 3;
    }

    std::vector<std::string> members;
    if (storage.roomMembersForUser(room, alice.username, &members, &error) ||
        !storage.joinRoom(room, alice.username, 1010, &error) ||
        !storage.joinRoom(room, bob.username, 1020, &error) ||
        !storage.joinRoom(room, alice.username, 1030, &error) ||
        !storage.roomMembersForUser(room,
                                    alice.username,
                                    &members,
                                    &error) ||
        members.size() != 2 || members[0] != alice.username ||
        members[1] != bob.username || storage.activeRoomCount() != 1)
    {
      return 4;
    }
    if (storage.roomMembersForUser(room,
                                   charlie.username,
                                   &members,
                                   &error))
    {
      return 5;
    }

    chatservice::Message first;
    bool inserted = false;
    if (!storage.saveRoomMessage(room,
                                 alice.username,
                                 "before restart",
                                 "phase7-room-message-1",
                                 0,
                                 1040,
                                 &first,
                                 &inserted,
                                 &error) ||
        !inserted || first.id <= 0 ||
        storage.saveRoomMessage(room,
                                charlie.username,
                                "not a member",
                                "phase7-room-message-denied",
                                0,
                                1041,
                                &first,
                                &inserted,
                                &error) ||
        !storage.leaveRoom(room, alice.username, &error) ||
        storage.leaveRoom(room, alice.username, &error))
    {
      return 6;
    }

    chatservice::Message equalMemberMessage;
    if (!storage.saveRoomMessage(room,
                                 bob.username,
                                 "creator left; member remains equal",
                                 "phase7-room-message-2",
                                 0,
                                 1050,
                                 &equalMemberMessage,
                                 &inserted,
                                 &error) ||
        !inserted)
    {
      return 7;
    }
  }

  {
    chatservice::ChatStorage reopened;
    if (!reopened.init(path))
    {
      return 8;
    }
    std::vector<std::string> members;
    if (!reopened.roomMembersForUser(room,
                                     bob.username,
                                     &members,
                                     &error) ||
        members.size() != 1 || members[0] != bob.username ||
        reopened.activeRoomCount() != 1)
    {
      return 9;
    }

    const std::vector<chatservice::Message> history =
        reopened.loadRoomHistory(room, 50, 0);
    if (history.size() != 2 || history[0].content != "before restart" ||
        history[1].sender != bob.username)
    {
      return 10;
    }

    if (!reopened.leaveRoom(room, bob.username, &error) ||
        reopened.activeRoomCount() != 0 ||
        !reopened.joinRoom(room, charlie.username, 1100, &error) ||
        !reopened.roomMembersForUser(room,
                                     charlie.username,
                                     &members,
                                     &error) ||
        members.size() != 1 || members[0] != charlie.username ||
        reopened.activeRoomCount() != 1)
    {
      return 11;
    }
  }

  std::remove(path.c_str());
  std::remove((path + "-wal").c_str());
  std::remove((path + "-shm").c_str());
  return 0;
}

#include "server/ChatStorage.h"
#include "server/services/AuthService.h"
#include "server/services/FriendService.h"

#include <sqlite3.h>

#include <cstdio>
#include <string>
#include <vector>

int main()
{
  const std::string path = "chat_auth_storage_test.sqlite3";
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
  if (!auth.registerUser("alice", "Alice", "correct horse", &alice, &error) ||
      !auth.registerUser("bob", "Bob", "battery staple", &bob, &error))
  {
    return 2;
  }

  chatservice::AuthResult login;
  if (!auth.login("alice", "correct horse", &login, &error) ||
      login.token.size() != 64)
  {
    return 3;
  }

  sqlite3* inspectionDb = NULL;
  sqlite3_stmt* inspection = NULL;
  if (sqlite3_open(path.c_str(), &inspectionDb) != SQLITE_OK ||
      sqlite3_prepare_v2(inspectionDb,
                         "SELECT password_hash FROM users "
                         "WHERE username = 'alice';",
                         -1,
                         &inspection,
                         NULL) != SQLITE_OK ||
      sqlite3_step(inspection) != SQLITE_ROW)
  {
    if (inspection != NULL)
    {
      sqlite3_finalize(inspection);
    }
    if (inspectionDb != NULL)
    {
      sqlite3_close(inspectionDb);
    }
    return 17;
  }
  const std::string storedPassword = reinterpret_cast<const char*>(
      sqlite3_column_text(inspection, 0));
  sqlite3_finalize(inspection);
  inspection = NULL;
  if (storedPassword == "correct horse" ||
      storedPassword.find("pbkdf2_sha256$210000$") != 0)
  {
    sqlite3_close(inspectionDb);
    return 18;
  }

  if (sqlite3_prepare_v2(inspectionDb,
                         "SELECT token_hash FROM sessions LIMIT 1;",
                         -1,
                         &inspection,
                         NULL) != SQLITE_OK ||
      sqlite3_step(inspection) != SQLITE_ROW)
  {
    if (inspection != NULL)
    {
      sqlite3_finalize(inspection);
    }
    sqlite3_close(inspectionDb);
    return 19;
  }
  const std::string storedToken = reinterpret_cast<const char*>(
      sqlite3_column_text(inspection, 0));
  sqlite3_finalize(inspection);
  sqlite3_close(inspectionDb);
  if (storedToken == login.token || storedToken.size() != 64)
  {
    return 20;
  }

  chatservice::AuthResult rejected;
  if (auth.login("alice", "wrong password", &rejected, &error))
  {
    return 4;
  }

  chatservice::User restored;
  if (!auth.authenticate(login.token, &restored, &error) ||
      restored.username != "alice")
  {
    return 5;
  }

  chatservice::FriendRequest request;
  if (!friends.sendRequest(alice.id, "bob", &request, &error))
  {
    return 6;
  }
  const std::vector<chatservice::FriendRequest> incoming =
      friends.incomingRequests(bob.id);
  if (incoming.size() != 1 || incoming[0].fromUsername != "alice")
  {
    return 7;
  }

  std::string peer;
  if (!friends.respondToRequest(bob.id,
                                request.id,
                                true,
                                &peer,
                                &error) ||
      peer != "alice" ||
      !friends.areFriends("alice", "bob"))
  {
    return 8;
  }

  int64_t messageId = 0;
  if (!storage.savePrivateMessage("alice",
                                  "bob",
                                  "hello",
                                  123,
                                  &messageId) ||
      messageId <= 0)
  {
    return 9;
  }
  const std::vector<chatservice::Message> history =
      storage.loadPrivateHistory("alice", "bob", 50, 0);
  if (history.size() != 1 || history[0].content != "hello" ||
      history[0].messageType != "text")
  {
    return 10;
  }

  if (!auth.logout(login.token) ||
      auth.authenticate(login.token, &restored, &error))
  {
    return 11;
  }

  chatservice::AuthResult failedLogout;
  if (!auth.login("alice", "correct horse", &failedLogout, &error))
  {
    return 27;
  }
  sqlite3* failureDb = NULL;
  if (sqlite3_open(path.c_str(), &failureDb) != SQLITE_OK ||
      sqlite3_exec(failureDb,
                   "CREATE TRIGGER fail_session_revoke "
                   "BEFORE UPDATE OF revoked_at ON sessions "
                   "BEGIN SELECT RAISE(ABORT, 'forced revoke failure'); END;",
                   NULL,
                   NULL,
                   NULL) != SQLITE_OK)
  {
    if (failureDb != NULL)
    {
      sqlite3_close(failureDb);
    }
    return 28;
  }
  sqlite3_close(failureDb);
  if (auth.logout(failedLogout.token) ||
      !auth.authenticate(failedLogout.token, &restored, &error))
  {
    return 29;
  }
  failureDb = NULL;
  if (sqlite3_open(path.c_str(), &failureDb) != SQLITE_OK ||
      sqlite3_exec(failureDb,
                   "DROP TRIGGER fail_session_revoke;",
                   NULL,
                   NULL,
                   NULL) != SQLITE_OK)
  {
    if (failureDb != NULL)
    {
      sqlite3_close(failureDb);
    }
    return 30;
  }
  sqlite3_close(failureDb);
  if (!auth.logout(failedLogout.token) ||
      auth.authenticate(failedLogout.token, &restored, &error))
  {
    return 31;
  }

  chatservice::AuthResult currentSession;
  chatservice::AuthResult otherSession;
  if (!auth.login("alice", "correct horse", &currentSession, &error) ||
      !auth.login("alice", "correct horse", &otherSession, &error))
  {
    return 32;
  }
  std::vector<chatservice::SessionInfo> sessions =
      auth.listSessions("alice", currentSession.token, &error);
  if (sessions.size() != 2)
  {
    return 33;
  }
  std::string otherSessionId;
  for (std::size_t i = 0; i < sessions.size(); ++i)
  {
    if (sessions[i].current)
    {
      if (sessions[i].sessionId.size() != 64)
      {
        return 34;
      }
    }
    else
    {
      otherSessionId = sessions[i].sessionId;
    }
  }
  if (otherSessionId.empty() ||
      !auth.revokeSession("alice", otherSessionId, &error) ||
      auth.authenticate(otherSession.token, &restored, &error) ||
      !auth.authenticate(currentSession.token, &restored, &error))
  {
    return 35;
  }

  chatservice::AuthResult bobSession;
  if (!auth.login("bob", "battery staple", &bobSession, &error))
  {
    return 36;
  }
  const std::vector<chatservice::SessionInfo> bobSessions =
      auth.listSessions("bob", bobSession.token, &error);
  if (bobSessions.size() != 1 ||
      auth.revokeSession("alice", bobSessions[0].sessionId, &error) ||
      !auth.authenticate(bobSession.token, &restored, &error))
  {
    return 37;
  }

  chatservice::AuthResult otherToRevoke;
  if (!auth.login("alice", "correct horse", &otherToRevoke, &error) ||
      !auth.revokeOtherSessions("alice", currentSession.token, &error) ||
      auth.authenticate(otherToRevoke.token, &restored, &error) ||
      !auth.authenticate(currentSession.token, &restored, &error))
  {
    return 38;
  }

  chatservice::AuthResult passwordOther;
  if (!auth.login("alice", "correct horse", &passwordOther, &error) ||
      auth.changePassword("alice",
                          currentSession.token,
                          "wrong password",
                          "new correct horse",
                          &error) ||
      !auth.authenticate(passwordOther.token, &restored, &error))
  {
    return 39;
  }

  sqlite3* passwordFailureDb = NULL;
  if (sqlite3_open(path.c_str(), &passwordFailureDb) != SQLITE_OK ||
      sqlite3_exec(passwordFailureDb,
                   "CREATE TRIGGER fail_password_session_revoke "
                   "BEFORE UPDATE OF revoked_at ON sessions "
                   "BEGIN SELECT RAISE(ABORT, 'forced password failure'); END;",
                   NULL,
                   NULL,
                   NULL) != SQLITE_OK)
  {
    if (passwordFailureDb != NULL)
    {
      sqlite3_close(passwordFailureDb);
    }
    return 42;
  }
  sqlite3_close(passwordFailureDb);
  if (auth.changePassword("alice",
                          currentSession.token,
                          "correct horse",
                          "new correct horse",
                          &error))
  {
    return 43;
  }
  passwordFailureDb = NULL;
  if (sqlite3_open(path.c_str(), &passwordFailureDb) != SQLITE_OK ||
      sqlite3_exec(passwordFailureDb,
                   "DROP TRIGGER fail_password_session_revoke;",
                   NULL,
                   NULL,
                   NULL) != SQLITE_OK)
  {
    if (passwordFailureDb != NULL)
    {
      sqlite3_close(passwordFailureDb);
    }
    return 44;
  }
  sqlite3_close(passwordFailureDb);
  chatservice::User passwordCheck;
  if (!auth.verifyCredentials("alice",
                              "correct horse",
                              &passwordCheck,
                              &error) ||
      auth.verifyCredentials("alice",
                             "new correct horse",
                             &passwordCheck,
                             &error) ||
      !auth.authenticate(passwordOther.token, &restored, &error))
  {
    return 45;
  }
  if (!auth.changePassword("alice",
                           currentSession.token,
                           "correct horse",
                           "new correct horse",
                           &error) ||
      !auth.authenticate(currentSession.token, &restored, &error) ||
      auth.authenticate(passwordOther.token, &restored, &error))
  {
    return 40;
  }
  chatservice::AuthResult oldPasswordLogin;
  chatservice::AuthResult newPasswordLogin;
  if (auth.login("alice", "correct horse", &oldPasswordLogin, &error) ||
      !auth.login("alice", "new correct horse", &newPasswordLogin, &error))
  {
    return 41;
  }

  chatservice::FileRecord file;
  file.fileId = "11111111-1111-4111-8111-111111111111";
  file.userId = alice.id;
  file.uploader = "alice";
  file.originalFilename = "photo.png";
  file.storedFilename = "11111111-1111-4111-8111-111111111111.png";
  file.mimeType = "image/png";
  file.size = 128;
  file.url = "/uploads/11111111-1111-4111-8111-111111111111.png";
  file.checksum =
      "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
  file.createdAt = 124;
  chatservice::User charlie;
  if (!auth.registerUser("charlie",
                         "Charlie",
                         "charlie password",
                         &charlie,
                         &error))
  {
    return 63;
  }
  chatservice::FileRecord accessibleFile;
  if (!storage.saveFile(file, &error) ||
      storage.findAccessibleFile("alice", file.fileId, &accessibleFile))
  {
    return 64;
  }
  if (
      !storage.savePrivateFileMessage("alice", "bob", file.fileId, 125))
  {
    return 12;
  }
  if (!storage.findAccessibleFile("alice", file.fileId, &accessibleFile) ||
      accessibleFile.storedFilename != file.storedFilename ||
      !storage.findAccessibleFile("bob", file.fileId, &accessibleFile) ||
      storage.findAccessibleFile("charlie", file.fileId, &accessibleFile))
  {
    return 65;
  }
  const std::vector<chatservice::Message> fileHistory =
      storage.loadPrivateHistory("alice", "bob", 50, 0);
  if (fileHistory.size() != 2 ||
      fileHistory[1].messageType != "file" ||
      fileHistory[1].file.originalFilename != "photo.png")
  {
    return 13;
  }

  chatservice::UserSummary blockedUser;
  if (!friends.blockUser(alice.id, "bob", &blockedUser, &error) ||
      blockedUser.username != "bob" ||
      friends.areFriends("alice", "bob") ||
      storage.findAccessibleFile("alice", file.fileId, &accessibleFile) ||
      storage.findAccessibleFile("bob", file.fileId, &accessibleFile))
  {
    return 46;
  }
  const std::vector<chatservice::UserSummary> aliceBlocks =
      friends.blockedUsers(alice.id);
  if (aliceBlocks.size() != 1 || aliceBlocks[0].username != "bob" ||
      !friends.blockedUsers(bob.id).empty() ||
      !friends.blocksEitherDirection("alice", "bob"))
  {
    return 47;
  }
  chatservice::FriendRequest blockedRequest;
  if (friends.sendRequest(alice.id, "bob", &blockedRequest, &error) ||
      friends.sendRequest(bob.id, "alice", &blockedRequest, &error))
  {
    return 48;
  }
  if (!friends.unblockUser(alice.id, "bob", &error) ||
      friends.areFriends("alice", "bob") ||
      friends.blocksEitherDirection("alice", "bob"))
  {
    return 49;
  }
  chatservice::FriendRequest pendingAfterUnblock;
  if (!friends.sendRequest(bob.id,
                           "alice",
                           &pendingAfterUnblock,
                           &error) ||
      !friends.blockUser(alice.id, "bob", &blockedUser, &error))
  {
    return 50;
  }
  std::string blockedPeer;
  if (friends.respondToRequest(alice.id,
                               pendingAfterUnblock.id,
                               true,
                               &blockedPeer,
                               &error) ||
      !friends.unblockUser(alice.id, "bob", &error))
  {
    return 51;
  }
  chatservice::FriendRequest restoredRequest;
  if (!friends.sendRequest(bob.id, "alice", &restoredRequest, &error) ||
      !friends.respondToRequest(alice.id,
                                restoredRequest.id,
                                true,
                                &blockedPeer,
                                &error) ||
      !friends.areFriends("alice", "bob"))
  {
    return 52;
  }
  if (!storage.findAccessibleFile("alice", file.fileId, &accessibleFile) ||
      !storage.findAccessibleFile("bob", file.fileId, &accessibleFile))
  {
    return 66;
  }
  if (!friends.removeFriend(alice.id, "bob", &error) ||
      storage.findAccessibleFile("alice", file.fileId, &accessibleFile) ||
      storage.findAccessibleFile("bob", file.fileId, &accessibleFile))
  {
    return 67;
  }

  const std::string blockPersistencePath =
      "chat_block_persistence_test.sqlite3";
  std::remove(blockPersistencePath.c_str());
  std::remove((blockPersistencePath + "-wal").c_str());
  std::remove((blockPersistencePath + "-shm").c_str());
  {
    chatservice::ChatStorage blockStorage;
    if (!blockStorage.init(blockPersistencePath))
    {
      return 53;
    }
    chatservice::AuthService blockAuth(&blockStorage);
    chatservice::FriendService blockFriends(&blockStorage);
    chatservice::User owner;
    chatservice::User target;
    if (!blockAuth.registerUser("block_owner",
                                "Block Owner",
                                "block-owner-password",
                                &owner,
                                &error) ||
        !blockAuth.registerUser("block_target",
                                "Block Target",
                                "block-target-password",
                                &target,
                                &error) ||
        !blockFriends.blockUser(owner.id,
                                target.username,
                                &blockedUser,
                                &error))
    {
      return 54;
    }
  }
  {
    chatservice::ChatStorage reopenedBlockStorage;
    if (!reopenedBlockStorage.init(blockPersistencePath))
    {
      return 55;
    }
    chatservice::FriendService reopenedBlockFriends(&reopenedBlockStorage);
    chatservice::User owner;
    if (!reopenedBlockStorage.findUserByUsername("block_owner", &owner) ||
        reopenedBlockFriends.blockedUsers(owner.id).size() != 1 ||
        !reopenedBlockFriends.blocksEitherDirection("block_owner",
                                                    "block_target"))
    {
      return 56;
    }
  }

  sqlite3* statusDb = NULL;
  if (sqlite3_open(path.c_str(), &statusDb) != SQLITE_OK ||
      sqlite3_exec(statusDb,
                   "UPDATE users SET status = 'disabled' "
                   "WHERE username = 'bob';",
                   NULL,
                   NULL,
                   NULL) != SQLITE_OK)
  {
    if (statusDb != NULL)
    {
      sqlite3_close(statusDb);
    }
    return 21;
  }
  sqlite3_close(statusDb);
  chatservice::AuthResult disabled;
  if (auth.login("bob", "battery staple", &disabled, &error))
  {
    return 22;
  }

  const char* v1SchemaSql = R"SQL(
      CREATE TABLE schema_migrations (
        version INTEGER PRIMARY KEY,
        applied_at INTEGER NOT NULL
      );
      INSERT INTO schema_migrations(version, applied_at) VALUES (1, 1);
      CREATE TABLE users (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        username TEXT NOT NULL COLLATE NOCASE UNIQUE,
        display_name TEXT NOT NULL,
        password_hash TEXT NOT NULL,
        avatar_url TEXT NOT NULL DEFAULT '',
        created_at INTEGER NOT NULL,
        updated_at INTEGER NOT NULL,
        last_login_at INTEGER,
        status TEXT NOT NULL DEFAULT 'active',
        bio TEXT
      );
      CREATE TABLE sessions (
        token_hash TEXT PRIMARY KEY,
        user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        created_at INTEGER NOT NULL,
        expires_at INTEGER NOT NULL,
        revoked_at INTEGER,
        last_seen_at INTEGER NOT NULL
      );
      CREATE INDEX idx_sessions_user ON sessions(user_id, expires_at);
      CREATE TABLE friendships (
        user_low INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        user_high INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        created_at INTEGER NOT NULL,
        PRIMARY KEY(user_low, user_high),
        CHECK(user_low < user_high)
      );
      CREATE INDEX idx_friendships_high ON friendships(user_high);
      CREATE TABLE friend_requests (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        from_user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        to_user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        status TEXT NOT NULL DEFAULT 'pending',
        created_at INTEGER NOT NULL,
        responded_at INTEGER,
        CHECK(from_user_id <> to_user_id)
      );
      CREATE UNIQUE INDEX idx_friend_requests_pending
        ON friend_requests(from_user_id, to_user_id)
        WHERE status = 'pending';
      CREATE INDEX idx_friend_requests_recipient
        ON friend_requests(to_user_id, status, created_at);
      CREATE TABLE rooms (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        name TEXT NOT NULL UNIQUE,
        created_by INTEGER REFERENCES users(id) ON DELETE SET NULL,
        created_at INTEGER NOT NULL
      );
      CREATE TABLE room_members (
        room_id INTEGER NOT NULL REFERENCES rooms(id) ON DELETE CASCADE,
        user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        joined_at INTEGER NOT NULL,
        PRIMARY KEY(room_id, user_id)
      );
      CREATE TABLE files (
        file_id TEXT PRIMARY KEY,
        user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        original_filename TEXT NOT NULL,
        stored_filename TEXT NOT NULL UNIQUE,
        mime_type TEXT NOT NULL,
        size INTEGER NOT NULL,
        url TEXT NOT NULL,
        checksum TEXT NOT NULL,
        created_at INTEGER NOT NULL
      );
      CREATE INDEX idx_files_user ON files(user_id, created_at);
      CREATE TABLE messages (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        conversation_type TEXT NOT NULL,
        conversation_id TEXT NOT NULL,
        sender TEXT NOT NULL,
        receiver TEXT,
        room_id TEXT,
        content TEXT NOT NULL,
        created_at INTEGER NOT NULL,
        message_type TEXT NOT NULL DEFAULT 'text',
        file_id TEXT REFERENCES files(file_id)
      );
      CREATE INDEX idx_messages_conversation_time
        ON messages(conversation_type, conversation_id, created_at);
      CREATE INDEX idx_messages_file ON messages(file_id);
      PRAGMA user_version = 1;
  )SQL";

  const std::string v1UpgradePath = "chat_auth_v1_upgrade_test.sqlite3";
  std::remove(v1UpgradePath.c_str());
  sqlite3* migrationDb = NULL;
  if (sqlite3_open(v1UpgradePath.c_str(), &migrationDb) != SQLITE_OK ||
      sqlite3_exec(migrationDb,
                   v1SchemaSql,
                   NULL,
                   NULL,
                   NULL) != SQLITE_OK)
  {
    if (migrationDb != NULL)
    {
      sqlite3_close(migrationDb);
    }
    return 57;
  }
  sqlite3_close(migrationDb);
  {
    chatservice::ChatStorage v1Upgrade;
    if (!v1Upgrade.init(v1UpgradePath))
    {
      return 58;
    }
  }
  sqlite3_stmt* migrationCheck = NULL;
  if (sqlite3_open(v1UpgradePath.c_str(), &migrationDb) != SQLITE_OK ||
      sqlite3_prepare_v2(
          migrationDb,
          "SELECT (SELECT user_version FROM pragma_user_version), "
          "EXISTS(SELECT 1 FROM sqlite_master WHERE type = 'table' "
          "AND name = 'blocks'), "
          "EXISTS(SELECT 1 FROM schema_migrations WHERE version = 2), "
          "EXISTS(SELECT 1 FROM schema_migrations WHERE version = 3), "
          "EXISTS(SELECT 1 FROM sqlite_master WHERE type = 'table' "
          "AND name = 'message_receipts');",
          -1,
          &migrationCheck,
          NULL) != SQLITE_OK ||
      sqlite3_step(migrationCheck) != SQLITE_ROW ||
      sqlite3_column_int(migrationCheck, 0) != 3 ||
      sqlite3_column_int(migrationCheck, 1) != 1 ||
      sqlite3_column_int(migrationCheck, 2) != 1 ||
      sqlite3_column_int(migrationCheck, 3) != 1 ||
      sqlite3_column_int(migrationCheck, 4) != 1)
  {
    if (migrationCheck != NULL)
    {
      sqlite3_finalize(migrationCheck);
    }
    if (migrationDb != NULL)
    {
      sqlite3_close(migrationDb);
    }
    return 59;
  }
  sqlite3_finalize(migrationCheck);
  sqlite3_close(migrationDb);

  const std::string v1FailurePath =
      "chat_auth_v1_migration_failure_test.sqlite3";
  std::remove(v1FailurePath.c_str());
  migrationDb = NULL;
  if (sqlite3_open(v1FailurePath.c_str(), &migrationDb) != SQLITE_OK ||
      sqlite3_exec(
          migrationDb,
          (std::string(v1SchemaSql) +
           "CREATE TRIGGER fail_v2_migration BEFORE INSERT "
           "ON schema_migrations WHEN NEW.version = 2 "
           "BEGIN SELECT RAISE(ABORT, 'forced v2 failure'); END;").c_str(),
          NULL,
          NULL,
          NULL) != SQLITE_OK)
  {
    if (migrationDb != NULL)
    {
      sqlite3_close(migrationDb);
    }
    return 60;
  }
  sqlite3_close(migrationDb);
  chatservice::ChatStorage failedV1Upgrade;
  if (failedV1Upgrade.init(v1FailurePath))
  {
    return 61;
  }
  migrationDb = NULL;
  migrationCheck = NULL;
  if (sqlite3_open(v1FailurePath.c_str(), &migrationDb) != SQLITE_OK ||
      sqlite3_prepare_v2(
          migrationDb,
          "SELECT (SELECT user_version FROM pragma_user_version), "
          "EXISTS(SELECT 1 FROM sqlite_master WHERE type = 'table' "
          "AND name = 'blocks');",
          -1,
          &migrationCheck,
          NULL) != SQLITE_OK ||
      sqlite3_step(migrationCheck) != SQLITE_ROW ||
      sqlite3_column_int(migrationCheck, 0) != 1 ||
      sqlite3_column_int(migrationCheck, 1) != 0)
  {
    if (migrationCheck != NULL)
    {
      sqlite3_finalize(migrationCheck);
    }
    if (migrationDb != NULL)
    {
      sqlite3_close(migrationDb);
    }
    return 62;
  }
  sqlite3_finalize(migrationCheck);
  sqlite3_close(migrationDb);

  const std::string v2FailurePath =
      "chat_auth_v2_migration_failure_test.sqlite3";
  std::remove(v2FailurePath.c_str());
  migrationDb = NULL;
  if (sqlite3_open(v2FailurePath.c_str(), &migrationDb) != SQLITE_OK ||
      sqlite3_exec(
          migrationDb,
          "CREATE TABLE schema_migrations ("
          "version INTEGER PRIMARY KEY, applied_at INTEGER NOT NULL);"
          "INSERT INTO schema_migrations VALUES (1, 1), (2, 2);"
          "CREATE TABLE messages ("
          "id INTEGER PRIMARY KEY AUTOINCREMENT,"
          "conversation_type TEXT NOT NULL,"
          "conversation_id TEXT NOT NULL,"
          "sender TEXT NOT NULL, receiver TEXT, room_id TEXT,"
          "content TEXT NOT NULL, created_at INTEGER NOT NULL,"
          "message_type TEXT NOT NULL DEFAULT 'text', file_id TEXT);"
          "CREATE TRIGGER fail_v3_migration BEFORE INSERT "
          "ON schema_migrations WHEN NEW.version = 3 "
          "BEGIN SELECT RAISE(ABORT, 'forced v3 failure'); END;"
          "PRAGMA user_version = 2;",
          NULL,
          NULL,
          NULL) != SQLITE_OK)
  {
    if (migrationDb != NULL)
    {
      sqlite3_close(migrationDb);
    }
    return 68;
  }
  sqlite3_close(migrationDb);
  chatservice::ChatStorage failedV2Upgrade;
  if (failedV2Upgrade.init(v2FailurePath))
  {
    return 69;
  }
  migrationDb = NULL;
  migrationCheck = NULL;
  if (sqlite3_open(v2FailurePath.c_str(), &migrationDb) != SQLITE_OK ||
      sqlite3_prepare_v2(
          migrationDb,
          "SELECT (SELECT user_version FROM pragma_user_version), "
          "EXISTS(SELECT 1 FROM sqlite_master WHERE type = 'table' "
          "AND name = 'message_receipts'), "
          "EXISTS(SELECT 1 FROM pragma_table_info('messages') "
          "WHERE name = 'client_message_id'), "
          "EXISTS(SELECT 1 FROM pragma_table_info('messages') "
          "WHERE name = 'payload_digest');",
          -1,
          &migrationCheck,
          NULL) != SQLITE_OK ||
      sqlite3_step(migrationCheck) != SQLITE_ROW ||
      sqlite3_column_int(migrationCheck, 0) != 2 ||
      sqlite3_column_int(migrationCheck, 1) != 0 ||
      sqlite3_column_int(migrationCheck, 2) != 0 ||
      sqlite3_column_int(migrationCheck, 3) != 0)
  {
    if (migrationCheck != NULL)
    {
      sqlite3_finalize(migrationCheck);
    }
    if (migrationDb != NULL)
    {
      sqlite3_close(migrationDb);
    }
    return 70;
  }
  sqlite3_finalize(migrationCheck);
  sqlite3_close(migrationDb);

  const std::string newerUserVersionPath =
      "chat_auth_newer_user_version_test.sqlite3";
  std::remove(newerUserVersionPath.c_str());
  sqlite3* newerDb = NULL;
  if (sqlite3_open(newerUserVersionPath.c_str(), &newerDb) != SQLITE_OK ||
      sqlite3_exec(newerDb,
                   "PRAGMA user_version = 4;",
                   NULL,
                   NULL,
                   NULL) != SQLITE_OK)
  {
    if (newerDb != NULL)
    {
      sqlite3_close(newerDb);
    }
    return 23;
  }
  sqlite3_close(newerDb);
  chatservice::ChatStorage newerUserVersion;
  if (newerUserVersion.init(newerUserVersionPath))
  {
    return 24;
  }

  const std::string newerMigrationPath =
      "chat_auth_newer_migration_test.sqlite3";
  std::remove(newerMigrationPath.c_str());
  newerDb = NULL;
  if (sqlite3_open(newerMigrationPath.c_str(), &newerDb) != SQLITE_OK ||
      sqlite3_exec(newerDb,
                   "CREATE TABLE schema_migrations ("
                   "version INTEGER PRIMARY KEY, applied_at INTEGER NOT NULL);"
                   "INSERT INTO schema_migrations(version, applied_at) "
                   "VALUES (4, 1);",
                   NULL,
                   NULL,
                   NULL) != SQLITE_OK)
  {
    if (newerDb != NULL)
    {
      sqlite3_close(newerDb);
    }
    return 25;
  }
  sqlite3_close(newerDb);
  chatservice::ChatStorage newerMigration;
  if (newerMigration.init(newerMigrationPath))
  {
    return 26;
  }

  const std::string legacyPath = "chat_auth_legacy_test.sqlite3";
  std::remove(legacyPath.c_str());
  sqlite3* legacyDb = NULL;
  if (sqlite3_open(legacyPath.c_str(), &legacyDb) != SQLITE_OK ||
      sqlite3_exec(
          legacyDb,
          "CREATE TABLE messages ("
          "id INTEGER PRIMARY KEY AUTOINCREMENT,"
          "conversation_type TEXT NOT NULL,"
          "conversation_id TEXT NOT NULL,"
          "sender TEXT NOT NULL,"
          "receiver TEXT,"
          "room_id TEXT,"
          "content TEXT NOT NULL,"
          "created_at INTEGER NOT NULL"
          ");"
          "INSERT INTO messages(conversation_type, conversation_id, sender, "
          "receiver, content, created_at) VALUES "
          "('private', 'private:alice:bob', 'alice', 'bob', 'legacy', 1);",
          NULL,
          NULL,
          NULL) != SQLITE_OK)
  {
    if (legacyDb != NULL)
    {
      sqlite3_close(legacyDb);
    }
    return 14;
  }
  sqlite3_close(legacyDb);

  chatservice::ChatStorage migrated;
  if (!migrated.init(legacyPath))
  {
    return 15;
  }
  const std::vector<chatservice::Message> legacyHistory =
      migrated.loadPrivateHistory("alice", "bob", 50, 0);
  if (legacyHistory.size() != 1 ||
      legacyHistory[0].content != "legacy" ||
      legacyHistory[0].messageType != "text")
  {
    return 16;
  }

  return 0;
}

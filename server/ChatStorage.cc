#include "server/ChatStorage.h"

#include "common/Json.h"
#include "server/security/PasswordHasher.h"

#include <sqlite3.h>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace chatservice
{
namespace
{

const int kDefaultHistoryLimit = 50;
const int kMaxHistoryLimit = 500;
const int kSchemaVersion = 3;
const int64_t kRecallWindowSeconds = 120;

int sanitizeLimit(int limit)
{
  if (limit <= 0)
  {
    return kDefaultHistoryLimit;
  }
  return std::min(limit, kMaxHistoryLimit);
}

std::string escapeLikePattern(const std::string& value)
{
  std::string escaped;
  escaped.reserve(value.size());
  for (std::size_t i = 0; i < value.size(); ++i)
  {
    if (value[i] == '\\' || value[i] == '%' || value[i] == '_')
    {
      escaped.push_back('\\');
    }
    escaped.push_back(value[i]);
  }
  return escaped;
}

std::string columnText(sqlite3_stmt* statement, int column)
{
  const unsigned char* text = sqlite3_column_text(statement, column);
  return text == NULL ? std::string()
                      : reinterpret_cast<const char*>(text);
}

void bindText(sqlite3_stmt* statement, int index, const std::string& value)
{
  sqlite3_bind_text(statement,
                    index,
                    value.c_str(),
                    static_cast<int>(value.size()),
                    SQLITE_TRANSIENT);
}

User userFromStatement(sqlite3_stmt* statement, int offset = 0)
{
  User user;
  user.id = sqlite3_column_int64(statement, offset + 0);
  user.username = columnText(statement, offset + 1);
  user.displayName = columnText(statement, offset + 2);
  user.passwordHash = columnText(statement, offset + 3);
  user.avatarUrl = columnText(statement, offset + 4);
  user.createdAt = sqlite3_column_int64(statement, offset + 5);
  user.updatedAt = sqlite3_column_int64(statement, offset + 6);
  user.lastLoginAt = sqlite3_column_int64(statement, offset + 7);
  user.status = columnText(statement, offset + 8);
  user.bio = columnText(statement, offset + 9);
  return user;
}

UserSummary userSummaryFromStatement(sqlite3_stmt* statement)
{
  UserSummary user;
  user.id = sqlite3_column_int64(statement, 0);
  user.username = columnText(statement, 1);
  user.displayName = columnText(statement, 2);
  user.avatarUrl = columnText(statement, 3);
  user.status = columnText(statement, 4);
  return user;
}

FileRecord fileFromStatement(sqlite3_stmt* statement, int offset = 0)
{
  FileRecord file;
  file.fileId = columnText(statement, offset + 0);
  file.userId = sqlite3_column_int64(statement, offset + 1);
  file.uploader = columnText(statement, offset + 2);
  file.originalFilename = columnText(statement, offset + 3);
  file.storedFilename = columnText(statement, offset + 4);
  file.mimeType = columnText(statement, offset + 5);
  file.size = sqlite3_column_int64(statement, offset + 6);
  file.url = columnText(statement, offset + 7);
  file.checksum = columnText(statement, offset + 8);
  file.createdAt = sqlite3_column_int64(statement, offset + 9);
  return file;
}

Message messageFromStatement(sqlite3_stmt* statement)
{
  Message message;
  message.id = sqlite3_column_int64(statement, 0);
  message.conversationType = columnText(statement, 1);
  message.conversationId = columnText(statement, 2);
  message.sender = columnText(statement, 3);
  message.receiver = columnText(statement, 4);
  message.roomId = columnText(statement, 5);
  message.content = columnText(statement, 6);
  message.createdAt = sqlite3_column_int64(statement, 7);
  message.messageType = columnText(statement, 8);
  message.fileId = columnText(statement, 9);
  message.file = fileFromStatement(statement, 10);
  message.clientMessageId = columnText(statement, 20);
  message.replyToMessageId = sqlite3_column_int64(statement, 21);
  message.recalledAt = sqlite3_column_int64(statement, 22);
  message.replySender = columnText(statement, 23);
  message.replyPreview = columnText(statement, 24);
  message.replyRecalled = sqlite3_column_int(statement, 25) != 0;
  message.deliveredDeviceCount = sqlite3_column_int(statement, 26);
  message.read = sqlite3_column_int(statement, 27) != 0;
  message.payloadDigest = columnText(statement, 28);
  return message;
}

const char* kUserSelect =
    "SELECT users.id, users.username, users.display_name, "
    "users.password_hash, users.avatar_url, users.created_at, "
    "users.updated_at, COALESCE(users.last_login_at, 0), users.status, "
    "COALESCE(users.bio, '') FROM users ";

const char* kMessageSelect =
    "SELECT m.id, m.conversation_type, m.conversation_id, m.sender, "
    "m.receiver, m.room_id, m.content, m.created_at, "
    "COALESCE(m.message_type, 'text'), COALESCE(m.file_id, ''), "
    "COALESCE(f.file_id, ''), COALESCE(f.user_id, 0), "
    "COALESCE(u.username, ''), COALESCE(f.original_filename, ''), "
    "COALESCE(f.stored_filename, ''), COALESCE(f.mime_type, ''), "
    "COALESCE(f.size, 0), COALESCE(f.url, ''), "
    "COALESCE(f.checksum, ''), COALESCE(f.created_at, 0), "
    "COALESCE(m.client_message_id, ''), "
    "COALESCE(m.reply_to_message_id, 0), COALESCE(m.recalled_at, 0), "
    "COALESCE(reply.sender, ''), "
    "CASE WHEN reply.recalled_at IS NOT NULL THEN '' "
    "WHEN reply.message_type = 'file' THEN '[File]' "
    "ELSE substr(COALESCE(reply.content, ''), 1, 120) END, "
    "CASE WHEN reply.recalled_at IS NOT NULL THEN 1 ELSE 0 END, "
    "(SELECT COUNT(*) FROM message_receipts receipt "
    "WHERE receipt.message_id = m.id AND receipt.delivered_at IS NOT NULL), "
    "EXISTS(SELECT 1 FROM message_receipts receipt "
    "WHERE receipt.message_id = m.id AND receipt.read_at IS NOT NULL), "
    "COALESCE(m.payload_digest, '') "
    "FROM messages m "
    "LEFT JOIN files f ON f.file_id = m.file_id "
    "LEFT JOIN users u ON u.id = f.user_id "
    "LEFT JOIN messages reply ON reply.id = m.reply_to_message_id ";

void setError(std::string* error, const std::string& value)
{
  if (error != NULL)
  {
    *error = value;
  }
}

void appendDigestPart(std::ostringstream* stream, const std::string& value)
{
  *stream << value.size() << ":" << value;
}

std::string messagePayloadDigest(const std::string& conversationType,
                                 const std::string& conversationId,
                                 const std::string& sender,
                                 const std::string& receiver,
                                 const std::string& roomId,
                                 const std::string& content,
                                 const std::string& messageType,
                                 const std::string& fileId,
                                 int64_t replyToMessageId)
{
  std::ostringstream payload;
  appendDigestPart(&payload, conversationType);
  appendDigestPart(&payload, conversationId);
  appendDigestPart(&payload, sender);
  appendDigestPart(&payload, receiver);
  appendDigestPart(&payload, roomId);
  appendDigestPart(&payload, content);
  appendDigestPart(&payload, messageType);
  appendDigestPart(&payload, fileId);
  payload << replyToMessageId;
  return PasswordHasher::tokenDigest(payload.str());
}

bool loadMessageById(sqlite3* db, int64_t messageId, Message* message)
{
  const std::string sql = std::string(kMessageSelect) + "WHERE m.id = ?;";
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  sqlite3_bind_int64(statement, 1, messageId);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  if (found && message != NULL)
  {
    *message = messageFromStatement(statement);
  }
  sqlite3_finalize(statement);
  return found;
}

bool validateReply(sqlite3* db,
                   int64_t replyToMessageId,
                   const std::string& conversationType,
                   const std::string& conversationId,
                   std::string* error)
{
  if (replyToMessageId <= 0)
  {
    return true;
  }
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT conversation_type, conversation_id FROM messages WHERE id = ?;";
  if (sqlite3_prepare_v2(db, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    setError(error, "failed to validate reply target");
    return false;
  }
  sqlite3_bind_int64(statement, 1, replyToMessageId);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  const bool sameConversation =
      found && columnText(statement, 0) == conversationType &&
      columnText(statement, 1) == conversationId;
  sqlite3_finalize(statement);
  if (!sameConversation)
  {
    setError(error, found ? "reply target belongs to another conversation"
                          : "reply target not found");
  }
  return sameConversation;
}

bool saveLifecycleMessage(sqlite3* db,
                          const std::string& conversationType,
                          const std::string& conversationId,
                          const std::string& sender,
                          const std::string& receiver,
                          const std::string& roomId,
                          const std::string& content,
                          const std::string& messageType,
                          const std::string& fileId,
                          const std::string& clientMessageId,
                          int64_t replyToMessageId,
                          int64_t timestamp,
                          Message* message,
                          bool* inserted,
                          std::string* error)
{
  if (clientMessageId.empty())
  {
    setError(error, "client_message_id is required");
    return false;
  }
  if (!validateReply(db,
                     replyToMessageId,
                     conversationType,
                     conversationId,
                     error))
  {
    return false;
  }
  const std::string payloadDigest = messagePayloadDigest(conversationType,
                                                         conversationId,
                                                         sender,
                                                         receiver,
                                                         roomId,
                                                         content,
                                                         messageType,
                                                         fileId,
                                                         replyToMessageId);

  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT OR IGNORE INTO messages "
      "(conversation_type, conversation_id, sender, receiver, room_id, "
      "content, created_at, message_type, file_id, client_message_id, "
      "reply_to_message_id, recalled_at, payload_digest) "
      "VALUES (?, ?, ?, NULLIF(?, ''), NULLIF(?, ''), ?, ?, ?, "
      "NULLIF(?, ''), ?, NULLIF(?, 0), NULL, ?);";
  if (sqlite3_prepare_v2(db, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    setError(error, "failed to prepare message storage");
    return false;
  }
  bindText(statement, 1, conversationType);
  bindText(statement, 2, conversationId);
  bindText(statement, 3, sender);
  bindText(statement, 4, receiver);
  bindText(statement, 5, roomId);
  bindText(statement, 6, content);
  sqlite3_bind_int64(statement, 7, timestamp);
  bindText(statement, 8, messageType);
  bindText(statement, 9, fileId);
  bindText(statement, 10, clientMessageId);
  sqlite3_bind_int64(statement, 11, replyToMessageId);
  bindText(statement, 12, payloadDigest);
  const bool stepped = sqlite3_step(statement) == SQLITE_DONE;
  sqlite3_finalize(statement);
  if (!stepped)
  {
    setError(error, "failed to save message");
    return false;
  }

  const bool wasInserted = sqlite3_changes(db) == 1;
  int64_t messageId = wasInserted ? sqlite3_last_insert_rowid(db) : 0;
  if (!wasInserted)
  {
    const char* findSql =
        "SELECT id FROM messages WHERE sender = ? AND client_message_id = ?;";
    if (sqlite3_prepare_v2(db, findSql, -1, &statement, NULL) != SQLITE_OK)
    {
      setError(error, "failed to inspect idempotent message");
      return false;
    }
    bindText(statement, 1, sender);
    bindText(statement, 2, clientMessageId);
    if (sqlite3_step(statement) == SQLITE_ROW)
    {
      messageId = sqlite3_column_int64(statement, 0);
    }
    sqlite3_finalize(statement);
  }

  Message stored;
  if (messageId <= 0 || !loadMessageById(db, messageId, &stored))
  {
    setError(error, "failed to load stored message");
    return false;
  }
  if (!wasInserted &&
      (stored.conversationType != conversationType ||
       stored.conversationId != conversationId || stored.sender != sender ||
       stored.receiver != receiver || stored.roomId != roomId ||
       stored.payloadDigest != payloadDigest ||
       stored.messageType != messageType ||
       stored.replyToMessageId != replyToMessageId))
  {
    setError(error, "client_message_id reused with different message");
    return false;
  }
  if (message != NULL)
  {
    *message = stored;
  }
  if (inserted != NULL)
  {
    *inserted = wasInserted;
  }
  return true;
}

bool userIdsAreFriends(sqlite3* db, int64_t userA, int64_t userB)
{
  const int64_t low = std::min(userA, userB);
  const int64_t high = std::max(userA, userB);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT 1 FROM friendships WHERE user_low = ? AND user_high = ?;";
  if (sqlite3_prepare_v2(db, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  sqlite3_bind_int64(statement, 1, low);
  sqlite3_bind_int64(statement, 2, high);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  sqlite3_finalize(statement);
  return found;
}

bool roomExists(sqlite3* db, const std::string& room)
{
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db,
                        "SELECT 1 FROM rooms WHERE name = ?;",
                        -1,
                        &statement,
                        NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, room);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  sqlite3_finalize(statement);
  return found;
}

bool activeUserExists(sqlite3* db, const std::string& username)
{
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db,
                        "SELECT 1 FROM users WHERE username = ? "
                        "AND status = 'active';",
                        -1,
                        &statement,
                        NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, username);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  sqlite3_finalize(statement);
  return found;
}

bool roomMembershipExists(sqlite3* db,
                          const std::string& room,
                          const std::string& username)
{
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT 1 FROM room_members member "
      "JOIN rooms room ON room.id = member.room_id "
      "JOIN users user ON user.id = member.user_id "
      "WHERE room.name = ? AND user.username = ? "
      "AND user.status = 'active';";
  if (sqlite3_prepare_v2(db, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, room);
  bindText(statement, 2, username);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  sqlite3_finalize(statement);
  return found;
}

bool userIdsAreBlocked(sqlite3* db, int64_t userA, int64_t userB)
{
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT 1 FROM blocks WHERE "
      "(blocker_id = ? AND blocked_id = ?) OR "
      "(blocker_id = ? AND blocked_id = ?);";
  if (sqlite3_prepare_v2(db, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return true;
  }
  sqlite3_bind_int64(statement, 1, userA);
  sqlite3_bind_int64(statement, 2, userB);
  sqlite3_bind_int64(statement, 3, userB);
  sqlite3_bind_int64(statement, 4, userA);
  const int stepStatus = sqlite3_step(statement);
  const bool blocked = stepStatus != SQLITE_DONE;
  sqlite3_finalize(statement);
  return blocked;
}

void writeJsonField(std::ostream& stream,
                    const std::string& name,
                    const std::string& value,
                    bool* first)
{
  if (!*first)
  {
    stream << ",";
  }
  *first = false;
  stream << "\"" << escapeJsonString(name) << "\":"
         << "\"" << escapeJsonString(value) << "\"";
}

void writeJsonIntField(std::ostream& stream,
                       const std::string& name,
                       int64_t value,
                       bool* first)
{
  if (!*first)
  {
    stream << ",";
  }
  *first = false;
  stream << "\"" << escapeJsonString(name) << "\":" << value;
}

}  // namespace

ChatStorage::ChatStorage()
  : db_(NULL)
{
}

ChatStorage::~ChatStorage()
{
  close();
}

bool ChatStorage::init(const std::string& dbPath)
{
  std::lock_guard<std::mutex> lock(mutex_);
  close();

  if (sqlite3_open(dbPath.c_str(), &db_) != SQLITE_OK)
  {
    close();
    return false;
  }

  sqlite3_busy_timeout(db_, 5000);
  if (!exec("PRAGMA foreign_keys=ON;") ||
      !exec("PRAGMA journal_mode=WAL;") ||
      !exec("PRAGMA synchronous=NORMAL;") ||
      !migrate())
  {
    close();
    return false;
  }
  return true;
}

bool ChatStorage::migrate()
{
  sqlite3_stmt* userVersionStatement = NULL;
  if (sqlite3_prepare_v2(db_,
                        "PRAGMA user_version;",
                        -1,
                        &userVersionStatement,
                        NULL) != SQLITE_OK ||
      sqlite3_step(userVersionStatement) != SQLITE_ROW)
  {
    if (userVersionStatement != NULL)
    {
      sqlite3_finalize(userVersionStatement);
    }
    return false;
  }
  const int userVersion = sqlite3_column_int(userVersionStatement, 0);
  sqlite3_finalize(userVersionStatement);
  if (userVersion > kSchemaVersion)
  {
    return false;
  }

  if (!exec("BEGIN IMMEDIATE;"))
  {
    return false;
  }

  if (!exec("CREATE TABLE IF NOT EXISTS schema_migrations ("
            "version INTEGER PRIMARY KEY,"
            "applied_at INTEGER NOT NULL"
            ");"))
  {
    exec("ROLLBACK;");
    return false;
  }

  sqlite3_stmt* migrationVersionStatement = NULL;
  if (sqlite3_prepare_v2(db_,
                        "SELECT COALESCE(MAX(version), 0) "
                        "FROM schema_migrations;",
                        -1,
                        &migrationVersionStatement,
                        NULL) != SQLITE_OK ||
      sqlite3_step(migrationVersionStatement) != SQLITE_ROW)
  {
    if (migrationVersionStatement != NULL)
    {
      sqlite3_finalize(migrationVersionStatement);
    }
    exec("ROLLBACK;");
    return false;
  }
  const int migrationVersion =
      sqlite3_column_int(migrationVersionStatement, 0);
  sqlite3_finalize(migrationVersionStatement);
  if (migrationVersion > kSchemaVersion)
  {
    exec("ROLLBACK;");
    return false;
  }

  const bool ok =
      exec("CREATE TABLE IF NOT EXISTS users ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "username TEXT NOT NULL COLLATE NOCASE UNIQUE,"
           "display_name TEXT NOT NULL,"
           "password_hash TEXT NOT NULL,"
           "avatar_url TEXT NOT NULL DEFAULT '',"
           "created_at INTEGER NOT NULL,"
           "updated_at INTEGER NOT NULL,"
           "last_login_at INTEGER,"
           "status TEXT NOT NULL DEFAULT 'active',"
           "bio TEXT"
           ");") &&
      exec("CREATE TABLE IF NOT EXISTS sessions ("
           "token_hash TEXT PRIMARY KEY,"
           "user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "created_at INTEGER NOT NULL,"
           "expires_at INTEGER NOT NULL,"
           "revoked_at INTEGER,"
           "last_seen_at INTEGER NOT NULL"
           ");") &&
      exec("CREATE INDEX IF NOT EXISTS idx_sessions_user "
           "ON sessions(user_id, expires_at);") &&
      exec("CREATE TABLE IF NOT EXISTS friendships ("
           "user_low INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "user_high INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "created_at INTEGER NOT NULL,"
           "PRIMARY KEY(user_low, user_high),"
           "CHECK(user_low < user_high)"
           ");") &&
      exec("CREATE INDEX IF NOT EXISTS idx_friendships_high "
           "ON friendships(user_high);") &&
      exec("CREATE TABLE IF NOT EXISTS friend_requests ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "from_user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "to_user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "status TEXT NOT NULL DEFAULT 'pending',"
           "created_at INTEGER NOT NULL,"
           "responded_at INTEGER,"
           "CHECK(from_user_id <> to_user_id)"
           ");") &&
      exec("CREATE UNIQUE INDEX IF NOT EXISTS idx_friend_requests_pending "
           "ON friend_requests(from_user_id, to_user_id) "
           "WHERE status = 'pending';") &&
      exec("CREATE INDEX IF NOT EXISTS idx_friend_requests_recipient "
           "ON friend_requests(to_user_id, status, created_at);") &&
      exec("CREATE TABLE IF NOT EXISTS blocks ("
           "blocker_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "blocked_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "created_at INTEGER NOT NULL,"
           "PRIMARY KEY(blocker_id, blocked_id),"
           "CHECK(blocker_id <> blocked_id)"
           ");") &&
      exec("CREATE INDEX IF NOT EXISTS idx_blocks_blocked "
           "ON blocks(blocked_id, blocker_id);") &&
      exec("CREATE TABLE IF NOT EXISTS rooms ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "name TEXT NOT NULL UNIQUE,"
           "created_by INTEGER REFERENCES users(id) ON DELETE SET NULL,"
           "created_at INTEGER NOT NULL"
           ");") &&
      exec("CREATE TABLE IF NOT EXISTS room_members ("
           "room_id INTEGER NOT NULL REFERENCES rooms(id) ON DELETE CASCADE,"
           "user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "joined_at INTEGER NOT NULL,"
           "PRIMARY KEY(room_id, user_id)"
           ");") &&
      exec("CREATE TABLE IF NOT EXISTS files ("
           "file_id TEXT PRIMARY KEY,"
           "user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "original_filename TEXT NOT NULL,"
           "stored_filename TEXT NOT NULL UNIQUE,"
           "mime_type TEXT NOT NULL,"
           "size INTEGER NOT NULL,"
           "url TEXT NOT NULL,"
           "checksum TEXT NOT NULL,"
           "created_at INTEGER NOT NULL"
           ");") &&
      exec("CREATE INDEX IF NOT EXISTS idx_files_user "
           "ON files(user_id, created_at);") &&
      exec("CREATE TABLE IF NOT EXISTS messages ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "conversation_type TEXT NOT NULL,"
           "conversation_id TEXT NOT NULL,"
           "sender TEXT NOT NULL,"
           "receiver TEXT,"
           "room_id TEXT,"
           "content TEXT NOT NULL,"
           "created_at INTEGER NOT NULL,"
           "message_type TEXT NOT NULL DEFAULT 'text',"
           "file_id TEXT REFERENCES files(file_id),"
           "client_message_id TEXT,"
           "reply_to_message_id INTEGER REFERENCES messages(id),"
           "recalled_at INTEGER,"
           "payload_digest TEXT NOT NULL DEFAULT ''"
           ");");

  bool columnsOk = ok;
  if (columnsOk && !columnExists("messages", "message_type"))
  {
    columnsOk = exec("ALTER TABLE messages ADD COLUMN "
                     "message_type TEXT NOT NULL DEFAULT 'text';");
  }
  if (columnsOk && !columnExists("messages", "file_id"))
  {
    columnsOk = exec("ALTER TABLE messages ADD COLUMN "
                     "file_id TEXT REFERENCES files(file_id);");
  }
  if (columnsOk && !columnExists("messages", "client_message_id"))
  {
    columnsOk = exec("ALTER TABLE messages ADD COLUMN "
                     "client_message_id TEXT;");
  }
  if (columnsOk && !columnExists("messages", "reply_to_message_id"))
  {
    columnsOk = exec("ALTER TABLE messages ADD COLUMN "
                     "reply_to_message_id INTEGER REFERENCES messages(id);");
  }
  if (columnsOk && !columnExists("messages", "recalled_at"))
  {
    columnsOk = exec("ALTER TABLE messages ADD COLUMN recalled_at INTEGER;");
  }
  if (columnsOk && !columnExists("messages", "payload_digest"))
  {
    columnsOk = exec("ALTER TABLE messages ADD COLUMN "
                     "payload_digest TEXT NOT NULL DEFAULT '';");
  }

  const bool indexesOk =
      columnsOk &&
      exec("CREATE INDEX IF NOT EXISTS idx_messages_conversation_time "
           "ON messages(conversation_type, conversation_id, created_at);") &&
      exec("CREATE INDEX IF NOT EXISTS idx_messages_file "
           "ON messages(file_id);") &&
      exec("CREATE UNIQUE INDEX IF NOT EXISTS idx_messages_sender_client "
           "ON messages(sender, client_message_id) "
           "WHERE client_message_id IS NOT NULL "
           "AND client_message_id <> '';") &&
      exec("CREATE INDEX IF NOT EXISTS idx_messages_reply "
           "ON messages(reply_to_message_id);") &&
      exec("CREATE TABLE IF NOT EXISTS message_receipts ("
           "message_id INTEGER NOT NULL REFERENCES messages(id) "
           "ON DELETE CASCADE,"
           "user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
           "session_id TEXT NOT NULL,"
           "delivered_at INTEGER NOT NULL,"
           "read_at INTEGER,"
           "PRIMARY KEY(message_id, user_id, session_id)"
           ");") &&
      exec("CREATE INDEX IF NOT EXISTS idx_message_receipts_user "
           "ON message_receipts(user_id, message_id);") &&
      exec("INSERT OR IGNORE INTO schema_migrations(version, applied_at) "
           "VALUES (1, CAST(strftime('%s','now') AS INTEGER));") &&
      exec("INSERT OR IGNORE INTO schema_migrations(version, applied_at) "
           "VALUES (2, CAST(strftime('%s','now') AS INTEGER));") &&
      exec("INSERT OR IGNORE INTO schema_migrations(version, applied_at) "
           "VALUES (3, CAST(strftime('%s','now') AS INTEGER));") &&
      exec("PRAGMA user_version=3;");

  if (!indexesOk)
  {
    exec("ROLLBACK;");
    return false;
  }
  return exec("COMMIT;");
}

bool ChatStorage::columnExists(const char* table, const char* column)
{
  std::string sql = "PRAGMA table_info(" + std::string(table) + ");";
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bool found = false;
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    if (columnText(statement, 1) == column)
    {
      found = true;
      break;
    }
  }
  sqlite3_finalize(statement);
  return found;
}

bool ChatStorage::createUser(const std::string& username,
                             const std::string& displayName,
                             const std::string& passwordHash,
                             int64_t timestamp,
                             User* user,
                             std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT INTO users(username, display_name, password_hash, created_at, "
      "updated_at) VALUES (?, ?, ?, ?, ?);";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    *error = "failed to prepare user registration";
    return false;
  }
  bindText(statement, 1, username);
  bindText(statement, 2, displayName);
  bindText(statement, 3, passwordHash);
  sqlite3_bind_int64(statement, 4, timestamp);
  sqlite3_bind_int64(statement, 5, timestamp);
  const bool inserted = sqlite3_step(statement) == SQLITE_DONE;
  const int status = sqlite3_extended_errcode(db_);
  sqlite3_finalize(statement);
  if (!inserted)
  {
    *error = status == SQLITE_CONSTRAINT_UNIQUE ||
                     status == SQLITE_CONSTRAINT_PRIMARYKEY
                 ? "username is already registered"
                 : "failed to create user";
    return false;
  }

  user->id = sqlite3_last_insert_rowid(db_);
  user->username = username;
  user->displayName = displayName;
  user->passwordHash = passwordHash;
  user->avatarUrl.clear();
  user->createdAt = timestamp;
  user->updatedAt = timestamp;
  user->lastLoginAt = 0;
  user->status = "active";
  user->bio.clear();
  return true;
}

bool ChatStorage::findUserByUsername(const std::string& username, User* user)
{
  std::lock_guard<std::mutex> lock(mutex_);
  const std::string sql = std::string(kUserSelect) + "WHERE username = ?;";
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, username);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  if (found)
  {
    *user = userFromStatement(statement);
  }
  sqlite3_finalize(statement);
  return found;
}

bool ChatStorage::findUserById(int64_t userId, User* user)
{
  std::lock_guard<std::mutex> lock(mutex_);
  const std::string sql = std::string(kUserSelect) + "WHERE id = ?;";
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  sqlite3_bind_int64(statement, 1, userId);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  if (found)
  {
    *user = userFromStatement(statement);
  }
  sqlite3_finalize(statement);
  return found;
}

bool ChatStorage::updateLastLogin(int64_t userId, int64_t timestamp)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_,
                        "UPDATE users SET last_login_at = ?, updated_at = ? "
                        "WHERE id = ?;",
                        -1,
                        &statement,
                        NULL) != SQLITE_OK)
  {
    return false;
  }
  sqlite3_bind_int64(statement, 1, timestamp);
  sqlite3_bind_int64(statement, 2, timestamp);
  sqlite3_bind_int64(statement, 3, userId);
  const bool ok = sqlite3_step(statement) == SQLITE_DONE;
  sqlite3_finalize(statement);
  return ok;
}

bool ChatStorage::createSession(int64_t userId,
                                const std::string& tokenHash,
                                int64_t createdAt,
                                int64_t expiresAt)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT INTO sessions(token_hash, user_id, created_at, expires_at, "
      "last_seen_at) VALUES (?, ?, ?, ?, ?);";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, tokenHash);
  sqlite3_bind_int64(statement, 2, userId);
  sqlite3_bind_int64(statement, 3, createdAt);
  sqlite3_bind_int64(statement, 4, expiresAt);
  sqlite3_bind_int64(statement, 5, createdAt);
  const bool ok = sqlite3_step(statement) == SQLITE_DONE;
  sqlite3_finalize(statement);
  return ok;
}

bool ChatStorage::validateSession(const std::string& tokenHash,
                                  int64_t now,
                                  User* user)
{
  std::lock_guard<std::mutex> lock(mutex_);
  const std::string sql =
      std::string(kUserSelect) +
      "JOIN sessions s ON s.user_id = users.id "
      "WHERE s.token_hash = ? AND s.revoked_at IS NULL "
      "AND s.expires_at > ? AND users.status = 'active';";
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, tokenHash);
  sqlite3_bind_int64(statement, 2, now);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  if (found)
  {
    *user = userFromStatement(statement);
  }
  sqlite3_finalize(statement);

  if (found)
  {
    sqlite3_stmt* update = NULL;
    if (sqlite3_prepare_v2(db_,
                          "UPDATE sessions SET last_seen_at = ? "
                          "WHERE token_hash = ?;",
                          -1,
                          &update,
                          NULL) == SQLITE_OK)
    {
      sqlite3_bind_int64(update, 1, now);
      bindText(update, 2, tokenHash);
      sqlite3_step(update);
      sqlite3_finalize(update);
    }
  }
  return found;
}

bool ChatStorage::revokeSession(const std::string& tokenHash,
                                int64_t timestamp)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_,
                        "UPDATE sessions SET revoked_at = ? "
                        "WHERE token_hash = ? AND revoked_at IS NULL;",
                        -1,
                        &statement,
                        NULL) != SQLITE_OK)
  {
    return false;
  }
  sqlite3_bind_int64(statement, 1, timestamp);
  bindText(statement, 2, tokenHash);
  const bool ok = sqlite3_step(statement) == SQLITE_DONE;
  sqlite3_finalize(statement);
  return ok;
}

std::vector<SessionRecord> ChatStorage::listActiveSessions(int64_t userId,
                                                           int64_t now)
{
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<SessionRecord> sessions;
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT token_hash, created_at, last_seen_at, expires_at "
      "FROM sessions WHERE user_id = ? AND revoked_at IS NULL "
      "AND expires_at > ? ORDER BY created_at DESC, token_hash;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return sessions;
  }
  sqlite3_bind_int64(statement, 1, userId);
  sqlite3_bind_int64(statement, 2, now);
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    SessionRecord session;
    session.sessionId = columnText(statement, 0);
    session.createdAt = sqlite3_column_int64(statement, 1);
    session.lastSeenAt = sqlite3_column_int64(statement, 2);
    session.expiresAt = sqlite3_column_int64(statement, 3);
    sessions.push_back(session);
  }
  sqlite3_finalize(statement);
  return sessions;
}

bool ChatStorage::revokeSessionForUser(int64_t userId,
                                       const std::string& sessionId,
                                       int64_t timestamp)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "UPDATE sessions SET revoked_at = ? WHERE token_hash = ? "
      "AND user_id = ? AND revoked_at IS NULL AND expires_at > ?;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  sqlite3_bind_int64(statement, 1, timestamp);
  bindText(statement, 2, sessionId);
  sqlite3_bind_int64(statement, 3, userId);
  sqlite3_bind_int64(statement, 4, timestamp);
  const bool ok = sqlite3_step(statement) == SQLITE_DONE &&
                  sqlite3_changes(db_) == 1;
  sqlite3_finalize(statement);
  return ok;
}

bool ChatStorage::revokeOtherSessions(int64_t userId,
                                      const std::string& currentTokenHash,
                                      int64_t timestamp)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "UPDATE sessions SET revoked_at = ? WHERE user_id = ? "
      "AND token_hash <> ? AND revoked_at IS NULL;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  sqlite3_bind_int64(statement, 1, timestamp);
  sqlite3_bind_int64(statement, 2, userId);
  bindText(statement, 3, currentTokenHash);
  const bool ok = sqlite3_step(statement) == SQLITE_DONE;
  sqlite3_finalize(statement);
  return ok;
}

bool ChatStorage::updatePasswordAndRevokeOtherSessions(
    int64_t userId,
    const std::string& passwordHash,
    const std::string& currentTokenHash,
    int64_t timestamp)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (!exec("BEGIN IMMEDIATE;"))
  {
    return false;
  }

  sqlite3_stmt* passwordUpdate = NULL;
  const char* passwordSql =
      "UPDATE users SET password_hash = ?, updated_at = ? WHERE id = ? "
      "AND EXISTS (SELECT 1 FROM sessions WHERE token_hash = ? "
      "AND user_id = ? AND revoked_at IS NULL AND expires_at > ?);";
  if (sqlite3_prepare_v2(db_,
                        passwordSql,
                        -1,
                        &passwordUpdate,
                        NULL) != SQLITE_OK)
  {
    exec("ROLLBACK;");
    return false;
  }
  bindText(passwordUpdate, 1, passwordHash);
  sqlite3_bind_int64(passwordUpdate, 2, timestamp);
  sqlite3_bind_int64(passwordUpdate, 3, userId);
  bindText(passwordUpdate, 4, currentTokenHash);
  sqlite3_bind_int64(passwordUpdate, 5, userId);
  sqlite3_bind_int64(passwordUpdate, 6, timestamp);
  const bool passwordUpdated = sqlite3_step(passwordUpdate) == SQLITE_DONE &&
                               sqlite3_changes(db_) == 1;
  sqlite3_finalize(passwordUpdate);
  if (!passwordUpdated)
  {
    exec("ROLLBACK;");
    return false;
  }

  sqlite3_stmt* sessionUpdate = NULL;
  const char* sessionSql =
      "UPDATE sessions SET revoked_at = ? WHERE user_id = ? "
      "AND token_hash <> ? AND revoked_at IS NULL;";
  if (sqlite3_prepare_v2(db_, sessionSql, -1, &sessionUpdate, NULL) !=
      SQLITE_OK)
  {
    exec("ROLLBACK;");
    return false;
  }
  sqlite3_bind_int64(sessionUpdate, 1, timestamp);
  sqlite3_bind_int64(sessionUpdate, 2, userId);
  bindText(sessionUpdate, 3, currentTokenHash);
  const bool sessionsUpdated = sqlite3_step(sessionUpdate) == SQLITE_DONE;
  sqlite3_finalize(sessionUpdate);
  if (!sessionsUpdated || !exec("COMMIT;"))
  {
    exec("ROLLBACK;");
    return false;
  }
  return true;
}

std::vector<UserSummary> ChatStorage::searchUsers(int64_t requesterId,
                                                  const std::string& query,
                                                  int limit)
{
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<UserSummary> users;
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT id, username, display_name, avatar_url, status "
      "FROM users WHERE id <> ? AND status = 'active' "
      "AND (username LIKE ? ESCAPE '\\' OR display_name LIKE ? ESCAPE '\\') "
      "ORDER BY username COLLATE NOCASE LIMIT ?;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return users;
  }
  const std::string pattern = "%" + query + "%";
  sqlite3_bind_int64(statement, 1, requesterId);
  bindText(statement, 2, pattern);
  bindText(statement, 3, pattern);
  sqlite3_bind_int(statement, 4, std::max(1, std::min(limit, 50)));
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    users.push_back(userSummaryFromStatement(statement));
  }
  sqlite3_finalize(statement);
  return users;
}

std::vector<UserSummary> ChatStorage::listFriends(int64_t userId)
{
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<UserSummary> users;
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT u.id, u.username, u.display_name, u.avatar_url, u.status "
      "FROM friendships f JOIN users u ON u.id = "
      "CASE WHEN f.user_low = ? THEN f.user_high ELSE f.user_low END "
      "WHERE f.user_low = ? OR f.user_high = ? "
      "ORDER BY u.username COLLATE NOCASE;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return users;
  }
  sqlite3_bind_int64(statement, 1, userId);
  sqlite3_bind_int64(statement, 2, userId);
  sqlite3_bind_int64(statement, 3, userId);
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    users.push_back(userSummaryFromStatement(statement));
  }
  sqlite3_finalize(statement);
  return users;
}

std::vector<FriendRequest> ChatStorage::listIncomingFriendRequests(
    int64_t userId)
{
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<FriendRequest> requests;
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT r.id, r.from_user_id, u.username, u.display_name, "
      "r.to_user_id, recipient.username, r.status, r.created_at "
      "FROM friend_requests r "
      "JOIN users u ON u.id = r.from_user_id "
      "JOIN users recipient ON recipient.id = r.to_user_id "
      "WHERE r.to_user_id = ? AND r.status = 'pending' "
      "ORDER BY r.created_at ASC;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return requests;
  }
  sqlite3_bind_int64(statement, 1, userId);
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    FriendRequest request;
    request.id = sqlite3_column_int64(statement, 0);
    request.fromUserId = sqlite3_column_int64(statement, 1);
    request.fromUsername = columnText(statement, 2);
    request.fromDisplayName = columnText(statement, 3);
    request.toUserId = sqlite3_column_int64(statement, 4);
    request.toUsername = columnText(statement, 5);
    request.status = columnText(statement, 6);
    request.createdAt = sqlite3_column_int64(statement, 7);
    requests.push_back(request);
  }
  sqlite3_finalize(statement);
  return requests;
}

std::vector<FriendRequest> ChatStorage::listPendingFriendRequests(
    int64_t userId)
{
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<FriendRequest> requests;
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT r.id, r.from_user_id, u.username, u.display_name, "
      "r.to_user_id, recipient.username, r.status, r.created_at "
      "FROM friend_requests r "
      "JOIN users u ON u.id = r.from_user_id "
      "JOIN users recipient ON recipient.id = r.to_user_id "
      "WHERE (r.to_user_id = ? OR r.from_user_id = ?) "
      "AND r.status = 'pending' "
      "ORDER BY r.created_at ASC;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return requests;
  }
  sqlite3_bind_int64(statement, 1, userId);
  sqlite3_bind_int64(statement, 2, userId);
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    FriendRequest request;
    request.id = sqlite3_column_int64(statement, 0);
    request.fromUserId = sqlite3_column_int64(statement, 1);
    request.fromUsername = columnText(statement, 2);
    request.fromDisplayName = columnText(statement, 3);
    request.toUserId = sqlite3_column_int64(statement, 4);
    request.toUsername = columnText(statement, 5);
    request.status = columnText(statement, 6);
    request.createdAt = sqlite3_column_int64(statement, 7);
    requests.push_back(request);
  }
  sqlite3_finalize(statement);
  return requests;
}

bool ChatStorage::createFriendRequest(int64_t requesterId,
                                      const std::string& targetUsername,
                                      int64_t timestamp,
                                      FriendRequest* request,
                                      std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* targetStatement = NULL;
  if (sqlite3_prepare_v2(db_,
                        "SELECT id, username, display_name FROM users "
                        "WHERE username = ? AND status = 'active';",
                        -1,
                        &targetStatement,
                        NULL) != SQLITE_OK)
  {
    *error = "failed to search target user";
    return false;
  }
  bindText(targetStatement, 1, targetUsername);
  if (sqlite3_step(targetStatement) != SQLITE_ROW)
  {
    sqlite3_finalize(targetStatement);
    *error = "user not found";
    return false;
  }
  const int64_t targetId = sqlite3_column_int64(targetStatement, 0);
  const std::string canonicalTarget = columnText(targetStatement, 1);
  sqlite3_finalize(targetStatement);

  if (requesterId == targetId)
  {
    *error = "cannot add yourself";
    return false;
  }
  if (userIdsAreFriends(db_, requesterId, targetId))
  {
    *error = "users are already friends";
    return false;
  }
  if (userIdsAreBlocked(db_, requesterId, targetId))
  {
    *error = "friend request is not allowed";
    return false;
  }

  sqlite3_stmt* pending = NULL;
  const char* pendingSql =
      "SELECT 1 FROM friend_requests WHERE status = 'pending' AND "
      "((from_user_id = ? AND to_user_id = ?) OR "
      "(from_user_id = ? AND to_user_id = ?));";
  if (sqlite3_prepare_v2(db_, pendingSql, -1, &pending, NULL) != SQLITE_OK)
  {
    *error = "failed to check friend request";
    return false;
  }
  sqlite3_bind_int64(pending, 1, requesterId);
  sqlite3_bind_int64(pending, 2, targetId);
  sqlite3_bind_int64(pending, 3, targetId);
  sqlite3_bind_int64(pending, 4, requesterId);
  const bool exists = sqlite3_step(pending) == SQLITE_ROW;
  sqlite3_finalize(pending);
  if (exists)
  {
    *error = "a pending friend request already exists";
    return false;
  }

  sqlite3_stmt* insert = NULL;
  if (sqlite3_prepare_v2(db_,
                        "INSERT INTO friend_requests(from_user_id, to_user_id, "
                        "status, created_at) VALUES (?, ?, 'pending', ?);",
                        -1,
                        &insert,
                        NULL) != SQLITE_OK)
  {
    *error = "failed to prepare friend request";
    return false;
  }
  sqlite3_bind_int64(insert, 1, requesterId);
  sqlite3_bind_int64(insert, 2, targetId);
  sqlite3_bind_int64(insert, 3, timestamp);
  const bool ok = sqlite3_step(insert) == SQLITE_DONE;
  sqlite3_finalize(insert);
  if (!ok)
  {
    *error = "failed to create friend request";
    return false;
  }

  User requester;
  const std::string userSql = std::string(kUserSelect) + "WHERE id = ?;";
  sqlite3_stmt* requesterStatement = NULL;
  if (sqlite3_prepare_v2(db_,
                        userSql.c_str(),
                        -1,
                        &requesterStatement,
                        NULL) == SQLITE_OK)
  {
    sqlite3_bind_int64(requesterStatement, 1, requesterId);
    if (sqlite3_step(requesterStatement) == SQLITE_ROW)
    {
      requester = userFromStatement(requesterStatement);
    }
    sqlite3_finalize(requesterStatement);
  }

  request->id = sqlite3_last_insert_rowid(db_);
  request->fromUserId = requesterId;
  request->fromUsername = requester.username;
  request->fromDisplayName = requester.displayName;
  request->toUserId = targetId;
  request->toUsername = canonicalTarget;
  request->status = "pending";
  request->createdAt = timestamp;
  return true;
}

bool ChatStorage::respondToFriendRequest(int64_t userId,
                                         int64_t requestId,
                                         bool accept,
                                         int64_t timestamp,
                                         std::string* peerUsername,
                                         std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* select = NULL;
  const char* sql =
      "SELECT r.from_user_id, r.to_user_id, u.username "
      "FROM friend_requests r JOIN users u ON u.id = r.from_user_id "
      "WHERE r.id = ? AND r.to_user_id = ? AND r.status = 'pending';";
  if (sqlite3_prepare_v2(db_, sql, -1, &select, NULL) != SQLITE_OK)
  {
    *error = "failed to load friend request";
    return false;
  }
  sqlite3_bind_int64(select, 1, requestId);
  sqlite3_bind_int64(select, 2, userId);
  if (sqlite3_step(select) != SQLITE_ROW)
  {
    sqlite3_finalize(select);
    *error = "pending friend request not found";
    return false;
  }
  const int64_t fromId = sqlite3_column_int64(select, 0);
  const int64_t toId = sqlite3_column_int64(select, 1);
  *peerUsername = columnText(select, 2);
  sqlite3_finalize(select);

  if (!exec("BEGIN IMMEDIATE;"))
  {
    *error = "failed to start friend request transaction";
    return false;
  }

  if (userIdsAreBlocked(db_, fromId, toId))
  {
    exec("ROLLBACK;");
    *error = "friend request is not allowed";
    return false;
  }

  sqlite3_stmt* update = NULL;
  if (sqlite3_prepare_v2(db_,
                        "UPDATE friend_requests SET status = ?, "
                        "responded_at = ? WHERE id = ? AND status = 'pending';",
                        -1,
                        &update,
                        NULL) != SQLITE_OK)
  {
    exec("ROLLBACK;");
    *error = "failed to update friend request";
    return false;
  }
  bindText(update, 1, accept ? "accepted" : "rejected");
  sqlite3_bind_int64(update, 2, timestamp);
  sqlite3_bind_int64(update, 3, requestId);
  const bool updated = sqlite3_step(update) == SQLITE_DONE &&
                       sqlite3_changes(db_) == 1;
  sqlite3_finalize(update);
  if (!updated)
  {
    exec("ROLLBACK;");
    *error = "friend request changed before it could be updated";
    return false;
  }

  if (accept)
  {
    sqlite3_stmt* insert = NULL;
    if (sqlite3_prepare_v2(db_,
                          "INSERT OR IGNORE INTO friendships"
                          "(user_low, user_high, created_at) VALUES (?, ?, ?);",
                          -1,
                          &insert,
                          NULL) != SQLITE_OK)
    {
      exec("ROLLBACK;");
      *error = "failed to create friendship";
      return false;
    }
    sqlite3_bind_int64(insert, 1, std::min(fromId, toId));
    sqlite3_bind_int64(insert, 2, std::max(fromId, toId));
    sqlite3_bind_int64(insert, 3, timestamp);
    const bool inserted = sqlite3_step(insert) == SQLITE_DONE;
    sqlite3_finalize(insert);
    if (!inserted)
    {
      exec("ROLLBACK;");
      *error = "failed to create friendship";
      return false;
    }
  }

  if (!exec("COMMIT;"))
  {
    exec("ROLLBACK;");
    *error = "failed to commit friend request";
    return false;
  }
  return true;
}

bool ChatStorage::removeFriend(int64_t userId,
                               const std::string& peerUsername,
                               std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* select = NULL;
  if (sqlite3_prepare_v2(db_,
                        "SELECT id FROM users WHERE username = ?;",
                        -1,
                        &select,
                        NULL) != SQLITE_OK)
  {
    *error = "failed to find friend";
    return false;
  }
  bindText(select, 1, peerUsername);
  if (sqlite3_step(select) != SQLITE_ROW)
  {
    sqlite3_finalize(select);
    *error = "friend not found";
    return false;
  }
  const int64_t peerId = sqlite3_column_int64(select, 0);
  sqlite3_finalize(select);

  sqlite3_stmt* remove = NULL;
  if (sqlite3_prepare_v2(db_,
                        "DELETE FROM friendships "
                        "WHERE user_low = ? AND user_high = ?;",
                        -1,
                        &remove,
                        NULL) != SQLITE_OK)
  {
    *error = "failed to prepare friendship removal";
    return false;
  }
  sqlite3_bind_int64(remove, 1, std::min(userId, peerId));
  sqlite3_bind_int64(remove, 2, std::max(userId, peerId));
  const bool ok = sqlite3_step(remove) == SQLITE_DONE &&
                  sqlite3_changes(db_) == 1;
  sqlite3_finalize(remove);
  if (!ok)
  {
    *error = "friendship not found";
  }
  return ok;
}

bool ChatStorage::areFriends(const std::string& userA,
                             const std::string& userB)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT a.id, b.id FROM users a, users b "
      "WHERE a.username = ? AND b.username = ?;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, userA);
  bindText(statement, 2, userB);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  const int64_t userAId = found ? sqlite3_column_int64(statement, 0) : 0;
  const int64_t userBId = found ? sqlite3_column_int64(statement, 1) : 0;
  sqlite3_finalize(statement);
  return found && !userIdsAreBlocked(db_, userAId, userBId) &&
      userIdsAreFriends(db_, userAId, userBId);
}

bool ChatStorage::blockUser(int64_t blockerId,
                            const std::string& blockedUsername,
                            int64_t timestamp,
                            UserSummary* blockedUser,
                            std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (!exec("BEGIN IMMEDIATE;"))
  {
    *error = "failed to start block transaction";
    return false;
  }

  sqlite3_stmt* target = NULL;
  const char* targetSql =
      "SELECT id, username, display_name, avatar_url, status FROM users "
      "WHERE username = ? AND status = 'active';";
  if (sqlite3_prepare_v2(db_, targetSql, -1, &target, NULL) != SQLITE_OK)
  {
    exec("ROLLBACK;");
    *error = "failed to find user to block";
    return false;
  }
  bindText(target, 1, blockedUsername);
  if (sqlite3_step(target) != SQLITE_ROW)
  {
    sqlite3_finalize(target);
    exec("ROLLBACK;");
    *error = "user not found";
    return false;
  }
  *blockedUser = userSummaryFromStatement(target);
  sqlite3_finalize(target);
  if (blockedUser->id == blockerId)
  {
    exec("ROLLBACK;");
    *error = "cannot block yourself";
    return false;
  }

  sqlite3_stmt* insert = NULL;
  if (sqlite3_prepare_v2(db_,
                        "INSERT INTO blocks(blocker_id, blocked_id, created_at) "
                        "VALUES (?, ?, ?);",
                        -1,
                        &insert,
                        NULL) != SQLITE_OK)
  {
    exec("ROLLBACK;");
    *error = "failed to prepare block";
    return false;
  }
  sqlite3_bind_int64(insert, 1, blockerId);
  sqlite3_bind_int64(insert, 2, blockedUser->id);
  sqlite3_bind_int64(insert, 3, timestamp);
  const bool inserted = sqlite3_step(insert) == SQLITE_DONE;
  const int insertStatus = sqlite3_extended_errcode(db_);
  sqlite3_finalize(insert);
  if (!inserted)
  {
    exec("ROLLBACK;");
    *error = insertStatus == SQLITE_CONSTRAINT_PRIMARYKEY ||
                     insertStatus == SQLITE_CONSTRAINT_UNIQUE
                 ? "user is already blocked"
                 : "failed to block user";
    return false;
  }

  sqlite3_stmt* friendship = NULL;
  if (sqlite3_prepare_v2(db_,
                        "DELETE FROM friendships WHERE user_low = ? "
                        "AND user_high = ?;",
                        -1,
                        &friendship,
                        NULL) != SQLITE_OK)
  {
    exec("ROLLBACK;");
    *error = "failed to remove friendship while blocking";
    return false;
  }
  sqlite3_bind_int64(friendship, 1, std::min(blockerId, blockedUser->id));
  sqlite3_bind_int64(friendship, 2, std::max(blockerId, blockedUser->id));
  const bool friendshipRemoved = sqlite3_step(friendship) == SQLITE_DONE;
  sqlite3_finalize(friendship);
  if (!friendshipRemoved)
  {
    exec("ROLLBACK;");
    *error = "failed to remove friendship while blocking";
    return false;
  }

  sqlite3_stmt* requests = NULL;
  const char* requestSql =
      "UPDATE friend_requests SET status = 'rejected', responded_at = ? "
      "WHERE status = 'pending' AND ((from_user_id = ? AND to_user_id = ?) "
      "OR (from_user_id = ? AND to_user_id = ?));";
  if (sqlite3_prepare_v2(db_, requestSql, -1, &requests, NULL) != SQLITE_OK)
  {
    exec("ROLLBACK;");
    *error = "failed to reject friend requests while blocking";
    return false;
  }
  sqlite3_bind_int64(requests, 1, timestamp);
  sqlite3_bind_int64(requests, 2, blockerId);
  sqlite3_bind_int64(requests, 3, blockedUser->id);
  sqlite3_bind_int64(requests, 4, blockedUser->id);
  sqlite3_bind_int64(requests, 5, blockerId);
  const bool requestsRejected = sqlite3_step(requests) == SQLITE_DONE;
  sqlite3_finalize(requests);
  if (!requestsRejected || !exec("COMMIT;"))
  {
    exec("ROLLBACK;");
    *error = "failed to commit block";
    return false;
  }
  return true;
}

bool ChatStorage::unblockUser(int64_t blockerId,
                              const std::string& blockedUsername,
                              std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* remove = NULL;
  const char* sql =
      "DELETE FROM blocks WHERE blocker_id = ? AND blocked_id = "
      "(SELECT id FROM users WHERE username = ?);";
  if (sqlite3_prepare_v2(db_, sql, -1, &remove, NULL) != SQLITE_OK)
  {
    *error = "failed to prepare unblock";
    return false;
  }
  sqlite3_bind_int64(remove, 1, blockerId);
  bindText(remove, 2, blockedUsername);
  const bool removed = sqlite3_step(remove) == SQLITE_DONE &&
                       sqlite3_changes(db_) == 1;
  sqlite3_finalize(remove);
  if (!removed)
  {
    *error = "blocked user not found";
  }
  return removed;
}

std::vector<UserSummary> ChatStorage::listBlockedUsers(int64_t blockerId)
{
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<UserSummary> users;
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT u.id, u.username, u.display_name, u.avatar_url, u.status "
      "FROM blocks b JOIN users u ON u.id = b.blocked_id "
      "WHERE b.blocker_id = ? ORDER BY u.username COLLATE NOCASE;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return users;
  }
  sqlite3_bind_int64(statement, 1, blockerId);
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    users.push_back(userSummaryFromStatement(statement));
  }
  sqlite3_finalize(statement);
  return users;
}

bool ChatStorage::blocksEitherDirection(const std::string& userA,
                                        const std::string& userB)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* users = NULL;
  const char* sql =
      "SELECT a.id, b.id FROM users a, users b "
      "WHERE a.username = ? AND b.username = ?;";
  if (sqlite3_prepare_v2(db_, sql, -1, &users, NULL) != SQLITE_OK)
  {
    return true;
  }
  bindText(users, 1, userA);
  bindText(users, 2, userB);
  const bool found = sqlite3_step(users) == SQLITE_ROW;
  const int64_t userAId = found ? sqlite3_column_int64(users, 0) : 0;
  const int64_t userBId = found ? sqlite3_column_int64(users, 1) : 0;
  sqlite3_finalize(users);
  return !found || userIdsAreBlocked(db_, userAId, userBId);
}

bool ChatStorage::createRoom(const std::string& room,
                             const std::string& creatorUsername,
                             int64_t timestamp,
                             std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (!activeUserExists(db_, creatorUsername))
  {
    setError(error, "room creator not found");
    return false;
  }

  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT INTO rooms(name, created_by, created_at) "
      "SELECT ?, id, ? FROM users WHERE username = ? "
      "AND status = 'active';";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    setError(error, "failed to prepare room creation");
    return false;
  }
  bindText(statement, 1, room);
  sqlite3_bind_int64(statement, 2, timestamp);
  bindText(statement, 3, creatorUsername);
  const bool created = sqlite3_step(statement) == SQLITE_DONE;
  const int status = sqlite3_extended_errcode(db_);
  sqlite3_finalize(statement);
  if (!created)
  {
    setError(error,
             status == SQLITE_CONSTRAINT_UNIQUE
                     || status == SQLITE_CONSTRAINT_PRIMARYKEY
                 ? "room already exists"
                 : "failed to create room");
  }
  return created;
}

bool ChatStorage::joinRoom(const std::string& room,
                           const std::string& username,
                           int64_t timestamp,
                           std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (!roomExists(db_, room))
  {
    setError(error, "room does not exist");
    return false;
  }
  if (!activeUserExists(db_, username))
  {
    setError(error, "user does not exist");
    return false;
  }
  if (roomMembershipExists(db_, room, username))
  {
    return true;
  }

  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT INTO room_members(room_id, user_id, joined_at) "
      "SELECT room.id, user.id, ? FROM rooms room, users user "
      "WHERE room.name = ? AND user.username = ? "
      "AND user.status = 'active';";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    setError(error, "failed to prepare room membership");
    return false;
  }
  sqlite3_bind_int64(statement, 1, timestamp);
  bindText(statement, 2, room);
  bindText(statement, 3, username);
  const bool joined = sqlite3_step(statement) == SQLITE_DONE &&
      sqlite3_changes(db_) == 1;
  sqlite3_finalize(statement);
  if (!joined)
  {
    setError(error, "failed to join room");
  }
  return joined;
}

bool ChatStorage::leaveRoom(const std::string& room,
                            const std::string& username,
                            std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (!roomExists(db_, room))
  {
    setError(error, "room does not exist");
    return false;
  }
  if (!roomMembershipExists(db_, room, username))
  {
    setError(error, "user is not in room");
    return false;
  }

  sqlite3_stmt* statement = NULL;
  const char* sql =
      "DELETE FROM room_members WHERE room_id = "
      "(SELECT id FROM rooms WHERE name = ?) AND user_id = "
      "(SELECT id FROM users WHERE username = ?);";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    setError(error, "failed to prepare leaving room");
    return false;
  }
  bindText(statement, 1, room);
  bindText(statement, 2, username);
  const bool left = sqlite3_step(statement) == SQLITE_DONE &&
      sqlite3_changes(db_) == 1;
  sqlite3_finalize(statement);
  if (!left)
  {
    setError(error, "failed to leave room");
  }
  return left;
}

bool ChatStorage::roomMembersForUser(const std::string& room,
                                     const std::string& username,
                                     std::vector<std::string>* members,
                                     std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  members->clear();
  if (!roomExists(db_, room))
  {
    setError(error, "room does not exist");
    return false;
  }
  if (!roomMembershipExists(db_, room, username))
  {
    setError(error, "user is not in room");
    return false;
  }

  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT user.username FROM room_members member "
      "JOIN rooms room ON room.id = member.room_id "
      "JOIN users user ON user.id = member.user_id "
      "WHERE room.name = ? AND user.status = 'active' "
      "ORDER BY user.username COLLATE NOCASE;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    setError(error, "failed to load room members");
    return false;
  }
  bindText(statement, 1, room);
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    members->push_back(columnText(statement, 0));
  }
  sqlite3_finalize(statement);
  return true;
}

int64_t ChatStorage::activeRoomCount()
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT COUNT(*) FROM rooms room WHERE EXISTS ("
      "SELECT 1 FROM room_members member WHERE member.room_id = room.id);";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return 0;
  }
  const int64_t count = sqlite3_step(statement) == SQLITE_ROW
      ? sqlite3_column_int64(statement, 0)
      : 0;
  sqlite3_finalize(statement);
  return count;
}

bool ChatStorage::savePrivateMessage(const std::string& sender,
                                     const std::string& receiver,
                                     const std::string& content,
                                     int64_t timestamp,
                                     int64_t* insertedId)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT INTO messages "
      "(conversation_type, conversation_id, sender, receiver, room_id, "
      "content, created_at, message_type, file_id) "
      "VALUES ('private', ?, ?, ?, NULL, ?, ?, 'text', NULL);";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, privateConversationId(sender, receiver));
  bindText(statement, 2, sender);
  bindText(statement, 3, receiver);
  bindText(statement, 4, content);
  sqlite3_bind_int64(statement, 5, timestamp);
  const bool ok = sqlite3_step(statement) == SQLITE_DONE;
  if (ok && insertedId != NULL)
  {
    *insertedId = sqlite3_last_insert_rowid(db_);
  }
  sqlite3_finalize(statement);
  return ok;
}

bool ChatStorage::savePrivateMessage(const std::string& sender,
                                     const std::string& receiver,
                                     const std::string& content,
                                     const std::string& clientMessageId,
                                     int64_t replyToMessageId,
                                     int64_t timestamp,
                                     Message* message,
                                     bool* inserted,
                                     std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (!exec("BEGIN IMMEDIATE;"))
  {
    setError(error, "failed to begin message transaction");
    return false;
  }
  const bool saved = saveLifecycleMessage(
      db_,
      "private",
      privateConversationId(sender, receiver),
      sender,
      receiver,
      std::string(),
      content,
      "text",
      std::string(),
      clientMessageId,
      replyToMessageId,
      timestamp,
      message,
      inserted,
      error);
  if (!saved || !exec("COMMIT;"))
  {
    exec("ROLLBACK;");
    if (saved)
    {
      setError(error, "failed to commit message");
    }
    return false;
  }
  return true;
}

bool ChatStorage::savePrivateFileMessage(const std::string& sender,
                                         const std::string& receiver,
                                         const std::string& fileId,
                                         int64_t timestamp,
                                         int64_t* insertedId)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT INTO messages "
      "(conversation_type, conversation_id, sender, receiver, room_id, "
      "content, created_at, message_type, file_id) "
      "VALUES ('private', ?, ?, ?, NULL, '', ?, 'file', ?);";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, privateConversationId(sender, receiver));
  bindText(statement, 2, sender);
  bindText(statement, 3, receiver);
  sqlite3_bind_int64(statement, 4, timestamp);
  bindText(statement, 5, fileId);
  const bool ok = sqlite3_step(statement) == SQLITE_DONE;
  if (ok && insertedId != NULL)
  {
    *insertedId = sqlite3_last_insert_rowid(db_);
  }
  sqlite3_finalize(statement);
  return ok;
}

bool ChatStorage::savePrivateFileMessage(const std::string& sender,
                                         const std::string& receiver,
                                         const std::string& fileId,
                                         const std::string& clientMessageId,
                                         int64_t timestamp,
                                         Message* message,
                                         bool* inserted,
                                         std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (!exec("BEGIN IMMEDIATE;"))
  {
    setError(error, "failed to begin message transaction");
    return false;
  }
  const bool saved = saveLifecycleMessage(
      db_,
      "private",
      privateConversationId(sender, receiver),
      sender,
      receiver,
      std::string(),
      std::string(),
      "file",
      fileId,
      clientMessageId,
      0,
      timestamp,
      message,
      inserted,
      error);
  if (!saved || !exec("COMMIT;"))
  {
    exec("ROLLBACK;");
    if (saved)
    {
      setError(error, "failed to commit message");
    }
    return false;
  }
  return true;
}

bool ChatStorage::saveRoomMessage(const std::string& roomId,
                                  const std::string& sender,
                                  const std::string& content,
                                  int64_t timestamp,
                                  int64_t* insertedId)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (!roomMembershipExists(db_, roomId, sender))
  {
    return false;
  }
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT INTO messages "
      "(conversation_type, conversation_id, sender, receiver, room_id, "
      "content, created_at, message_type, file_id) "
      "VALUES ('room', ?, ?, NULL, ?, ?, ?, 'text', NULL);";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, roomId);
  bindText(statement, 2, sender);
  bindText(statement, 3, roomId);
  bindText(statement, 4, content);
  sqlite3_bind_int64(statement, 5, timestamp);
  const bool ok = sqlite3_step(statement) == SQLITE_DONE;
  if (ok && insertedId != NULL)
  {
    *insertedId = sqlite3_last_insert_rowid(db_);
  }
  sqlite3_finalize(statement);
  return ok;
}

bool ChatStorage::saveRoomMessage(const std::string& roomId,
                                  const std::string& sender,
                                  const std::string& content,
                                  const std::string& clientMessageId,
                                  int64_t replyToMessageId,
                                  int64_t timestamp,
                                  Message* message,
                                  bool* inserted,
                                  std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (!exec("BEGIN IMMEDIATE;"))
  {
    setError(error, "failed to begin message transaction");
    return false;
  }
  if (!roomExists(db_, roomId))
  {
    exec("ROLLBACK;");
    setError(error, "room does not exist");
    return false;
  }
  if (!roomMembershipExists(db_, roomId, sender))
  {
    exec("ROLLBACK;");
    setError(error, "user is not in room");
    return false;
  }
  const bool saved = saveLifecycleMessage(db_,
                                          "room",
                                          roomId,
                                          sender,
                                          std::string(),
                                          roomId,
                                          content,
                                          "text",
                                          std::string(),
                                          clientMessageId,
                                          replyToMessageId,
                                          timestamp,
                                          message,
                                          inserted,
                                          error);
  if (!saved || !exec("COMMIT;"))
  {
    exec("ROLLBACK;");
    if (saved)
    {
      setError(error, "failed to commit message");
    }
    return false;
  }
  return true;
}

bool ChatStorage::findMessage(int64_t messageId, Message* message)
{
  std::lock_guard<std::mutex> lock(mutex_);
  return loadMessageById(db_, messageId, message);
}

bool ChatStorage::recordMessageReceipt(int64_t messageId,
                                       int64_t userId,
                                       const std::string& sessionId,
                                       bool read,
                                       int64_t timestamp,
                                       Message* message,
                                       std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (sessionId.empty())
  {
    setError(error, "session id is required");
    return false;
  }

  Message existing;
  if (!loadMessageById(db_, messageId, &existing))
  {
    setError(error, "message not found");
    return false;
  }
  sqlite3_stmt* user = NULL;
  if (sqlite3_prepare_v2(db_,
                        "SELECT username FROM users WHERE id = ? "
                        "AND status = 'active';",
                        -1,
                        &user,
                        NULL) != SQLITE_OK)
  {
    setError(error, "failed to validate receipt user");
    return false;
  }
  sqlite3_bind_int64(user, 1, userId);
  const bool userFound = sqlite3_step(user) == SQLITE_ROW;
  const std::string username = userFound ? columnText(user, 0) : std::string();
  sqlite3_finalize(user);
  const bool allowed = userFound && username != existing.sender &&
      (existing.conversationType == "room" || username == existing.receiver);
  if (!allowed)
  {
    setError(error, "user cannot acknowledge this message");
    return false;
  }

  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT INTO message_receipts "
      "(message_id, user_id, session_id, delivered_at, read_at) "
      "VALUES (?, ?, ?, ?, CASE WHEN ? THEN ? ELSE NULL END) "
      "ON CONFLICT(message_id, user_id, session_id) DO UPDATE SET "
      "delivered_at = MIN(delivered_at, excluded.delivered_at), "
      "read_at = CASE "
      "WHEN excluded.read_at IS NULL THEN message_receipts.read_at "
      "WHEN message_receipts.read_at IS NULL THEN excluded.read_at "
      "ELSE MIN(message_receipts.read_at, excluded.read_at) END;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    setError(error, "failed to prepare message receipt");
    return false;
  }
  sqlite3_bind_int64(statement, 1, messageId);
  sqlite3_bind_int64(statement, 2, userId);
  bindText(statement, 3, sessionId);
  sqlite3_bind_int64(statement, 4, timestamp);
  sqlite3_bind_int(statement, 5, read ? 1 : 0);
  sqlite3_bind_int64(statement, 6, timestamp);
  const bool saved = sqlite3_step(statement) == SQLITE_DONE;
  sqlite3_finalize(statement);
  if (!saved || !loadMessageById(db_, messageId, message))
  {
    setError(error, "failed to save message receipt");
    return false;
  }
  return true;
}

bool ChatStorage::recallMessage(const std::string& sender,
                                int64_t messageId,
                                int64_t timestamp,
                                Message* message,
                                std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  Message existing;
  if (!loadMessageById(db_, messageId, &existing))
  {
    setError(error, "message not found");
    return false;
  }
  if (existing.sender != sender)
  {
    setError(error, "only the sender can recall this message");
    return false;
  }
  if (existing.recalledAt > 0)
  {
    if (message != NULL)
    {
      *message = existing;
    }
    return true;
  }
  if (timestamp < existing.createdAt ||
      timestamp > existing.createdAt + kRecallWindowSeconds)
  {
    setError(error, "message recall window has expired");
    return false;
  }

  sqlite3_stmt* statement = NULL;
  const char* sql =
      "UPDATE messages SET content = '', file_id = NULL, recalled_at = ? "
      "WHERE id = ? AND recalled_at IS NULL;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    setError(error, "failed to prepare message recall");
    return false;
  }
  sqlite3_bind_int64(statement, 1, timestamp);
  sqlite3_bind_int64(statement, 2, messageId);
  const bool recalled = sqlite3_step(statement) == SQLITE_DONE &&
      sqlite3_changes(db_) == 1;
  sqlite3_finalize(statement);
  if (!recalled || !loadMessageById(db_, messageId, message))
  {
    setError(error, "failed to recall message");
    return false;
  }
  return true;
}

std::vector<Message> ChatStorage::loadPrivateHistory(
    const std::string& userA,
    const std::string& userB,
    int limit,
    int64_t beforeTimestamp)
{
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<Message> messages;
  const std::string sql =
      std::string(kMessageSelect) +
      "WHERE m.conversation_type = 'private' AND m.conversation_id = ? "
      "AND (? <= 0 OR m.created_at < ?) "
      "ORDER BY m.created_at DESC, m.id DESC LIMIT ?;";
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &statement, NULL) != SQLITE_OK)
  {
    return messages;
  }
  bindText(statement, 1, privateConversationId(userA, userB));
  sqlite3_bind_int64(statement, 2, beforeTimestamp);
  sqlite3_bind_int64(statement, 3, beforeTimestamp);
  sqlite3_bind_int(statement, 4, sanitizeLimit(limit));
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    messages.push_back(messageFromStatement(statement));
  }
  sqlite3_finalize(statement);
  std::reverse(messages.begin(), messages.end());
  return messages;
}

std::vector<Message> ChatStorage::loadRoomHistory(const std::string& roomId,
                                                  int limit,
                                                  int64_t beforeTimestamp)
{
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<Message> messages;
  const std::string sql =
      std::string(kMessageSelect) +
      "WHERE m.conversation_type = 'room' AND m.conversation_id = ? "
      "AND (? <= 0 OR m.created_at < ?) "
      "ORDER BY m.created_at DESC, m.id DESC LIMIT ?;";
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &statement, NULL) != SQLITE_OK)
  {
    return messages;
  }
  bindText(statement, 1, roomId);
  sqlite3_bind_int64(statement, 2, beforeTimestamp);
  sqlite3_bind_int64(statement, 3, beforeTimestamp);
  sqlite3_bind_int(statement, 4, sanitizeLimit(limit));
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    messages.push_back(messageFromStatement(statement));
  }
  sqlite3_finalize(statement);
  std::reverse(messages.begin(), messages.end());
  return messages;
}

std::vector<Message> ChatStorage::searchMessages(
    const std::string& conversationType,
    const std::string& conversationId,
    const std::string& query,
    int limit,
    int64_t beforeMessageId,
    bool* hasMore)
{
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<Message> messages;
  if (hasMore != NULL)
  {
    *hasMore = false;
  }
  if ((conversationType != "private" && conversationType != "room") ||
      conversationId.empty() || query.empty())
  {
    return messages;
  }

  const int pageLimit = sanitizeLimit(limit);
  const std::string sql =
      std::string(kMessageSelect) +
      "WHERE m.conversation_type = ? AND m.conversation_id = ? "
      "AND m.message_type = 'text' AND m.recalled_at IS NULL "
      "AND m.content LIKE ? ESCAPE '\\' COLLATE NOCASE "
      "AND (? <= 0 OR m.id < ?) "
      "ORDER BY m.id DESC LIMIT ?;";
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &statement, NULL) != SQLITE_OK)
  {
    return messages;
  }
  bindText(statement, 1, conversationType);
  bindText(statement, 2, conversationId);
  bindText(statement, 3, "%" + escapeLikePattern(query) + "%");
  sqlite3_bind_int64(statement, 4, beforeMessageId);
  sqlite3_bind_int64(statement, 5, beforeMessageId);
  sqlite3_bind_int(statement, 6, pageLimit + 1);
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    messages.push_back(messageFromStatement(statement));
  }
  sqlite3_finalize(statement);

  if (messages.size() > static_cast<std::size_t>(pageLimit))
  {
    messages.pop_back();
    if (hasMore != NULL)
    {
      *hasMore = true;
    }
  }
  return messages;
}

bool ChatStorage::saveFile(const FileRecord& file, std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "INSERT INTO files(file_id, user_id, original_filename, stored_filename, "
      "mime_type, size, url, checksum, created_at) "
      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    *error = "failed to prepare file metadata";
    return false;
  }
  bindText(statement, 1, file.fileId);
  sqlite3_bind_int64(statement, 2, file.userId);
  bindText(statement, 3, file.originalFilename);
  bindText(statement, 4, file.storedFilename);
  bindText(statement, 5, file.mimeType);
  sqlite3_bind_int64(statement, 6, file.size);
  bindText(statement, 7, file.url);
  bindText(statement, 8, file.checksum);
  sqlite3_bind_int64(statement, 9, file.createdAt);
  const bool ok = sqlite3_step(statement) == SQLITE_DONE;
  sqlite3_finalize(statement);
  if (!ok)
  {
    *error = "failed to save file metadata";
  }
  return ok;
}

bool ChatStorage::findFile(const std::string& fileId, FileRecord* file)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT f.file_id, f.user_id, u.username, f.original_filename, "
      "f.stored_filename, f.mime_type, f.size, f.url, f.checksum, f.created_at "
      "FROM files f JOIN users u ON u.id = f.user_id WHERE f.file_id = ?;";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, fileId);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  if (found)
  {
    *file = fileFromStatement(statement);
  }
  sqlite3_finalize(statement);
  return found;
}

bool ChatStorage::findAccessibleFile(const std::string& username,
                                     const std::string& fileId,
                                     FileRecord* file)
{
  std::lock_guard<std::mutex> lock(mutex_);
  sqlite3_stmt* statement = NULL;
  const char* sql =
      "SELECT f.file_id, f.user_id, uploader.username, "
      "f.original_filename, f.stored_filename, f.mime_type, f.size, f.url, "
      "f.checksum, f.created_at FROM files f "
      "JOIN users uploader ON uploader.id = f.user_id "
      "WHERE f.file_id = ? AND ("
      "EXISTS ("
      "SELECT 1 FROM messages m "
      "JOIN users current_user ON current_user.username = ? "
      "JOIN users peer ON peer.username = CASE "
      "WHEN m.sender = current_user.username THEN m.receiver ELSE m.sender END "
      "JOIN friendships friendship "
      "ON friendship.user_low = MIN(current_user.id, peer.id) "
      "AND friendship.user_high = MAX(current_user.id, peer.id) "
      "WHERE m.file_id = f.file_id AND m.conversation_type = 'private' "
      "AND (m.sender = current_user.username "
      "OR m.receiver = current_user.username) "
      "AND current_user.status = 'active' AND peer.status = 'active' "
      "AND NOT EXISTS (SELECT 1 FROM blocks b WHERE "
      "(b.blocker_id = current_user.id AND b.blocked_id = peer.id) OR "
      "(b.blocker_id = peer.id AND b.blocked_id = current_user.id))"
      ") OR EXISTS ("
      "SELECT 1 FROM messages m "
      "JOIN rooms r ON r.name = m.room_id "
      "JOIN users current_user ON current_user.username = ? "
      "JOIN room_members member ON member.room_id = r.id "
      "AND member.user_id = current_user.id "
      "WHERE m.file_id = f.file_id AND m.conversation_type = 'room' "
      "AND current_user.status = 'active'"
      "));";
  if (sqlite3_prepare_v2(db_, sql, -1, &statement, NULL) != SQLITE_OK)
  {
    return false;
  }
  bindText(statement, 1, fileId);
  bindText(statement, 2, username);
  bindText(statement, 3, username);
  const bool found = sqlite3_step(statement) == SQLITE_ROW;
  if (found)
  {
    *file = fileFromStatement(statement);
  }
  sqlite3_finalize(statement);
  return found;
}

bool ChatStorage::dumpAllMessagesJson(const std::string& outputPath,
                                      std::string* error)
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (db_ == NULL)
  {
    *error = "database is not initialized";
    return false;
  }

  const std::string sql = std::string(kMessageSelect) + "ORDER BY m.id ASC;";
  sqlite3_stmt* statement = NULL;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &statement, NULL) != SQLITE_OK)
  {
    *error = sqlite3_errmsg(db_);
    return false;
  }

  std::ofstream output(outputPath.c_str(), std::ios::out | std::ios::trunc);
  if (!output)
  {
    sqlite3_finalize(statement);
    *error = "cannot open output file";
    return false;
  }

  output << "[\n";
  bool firstMessage = true;
  while (sqlite3_step(statement) == SQLITE_ROW)
  {
    const Message message = messageFromStatement(statement);
    if (!firstMessage)
    {
      output << ",\n";
    }
    firstMessage = false;
    output << "  {";
    bool first = true;
    writeJsonIntField(output, "id", message.id, &first);
    writeJsonField(output, "conversation_type", message.conversationType, &first);
    writeJsonField(output, "conversation_id", message.conversationId, &first);
    writeJsonField(output, "sender", message.sender, &first);
    writeJsonField(output, "receiver", message.receiver, &first);
    writeJsonField(output, "room_id", message.roomId, &first);
    writeJsonField(output, "content", message.content, &first);
    writeJsonField(output, "message_type", message.messageType, &first);
    writeJsonField(output, "file_id", message.fileId, &first);
    writeJsonIntField(output, "created_at", message.createdAt, &first);
    output << "}";
  }
  output << "\n]\n";

  const int status = sqlite3_finalize(statement);
  if (status != SQLITE_OK || !output)
  {
    *error = status != SQLITE_OK ? sqlite3_errmsg(db_)
                                 : "failed to write output file";
    return false;
  }
  return true;
}

std::string ChatStorage::privateConversationId(const std::string& userA,
                                               const std::string& userB)
{
  return userA < userB ? "private:" + userA + ":" + userB
                       : "private:" + userB + ":" + userA;
}

bool ChatStorage::exec(const char* sql)
{
  char* error = NULL;
  const int status = sqlite3_exec(db_, sql, NULL, NULL, &error);
  if (error != NULL)
  {
    sqlite3_free(error);
  }
  return status == SQLITE_OK;
}

void ChatStorage::close()
{
  if (db_ != NULL)
  {
    sqlite3_close(db_);
    db_ = NULL;
  }
}

}  // namespace chatservice

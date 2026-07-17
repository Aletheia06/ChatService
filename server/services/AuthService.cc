#include "server/services/AuthService.h"

#include "common/Protocol.h"
#include "server/security/PasswordHasher.h"

#include <ctime>

#include <algorithm>
#include <cctype>

namespace chatservice
{
namespace
{

const int64_t kSessionLifetimeSeconds = 30LL * 24LL * 60LL * 60LL;

bool isTokenDigest(const std::string& value)
{
  return value.size() == 64 &&
      std::all_of(value.begin(), value.end(), [](unsigned char character) {
        return std::isxdigit(character) != 0;
      });
}

}  // namespace

AuthService::AuthService(ChatStorage* storage)
  : storage_(storage)
{
}

bool AuthService::registerUser(const std::string& username,
                               const std::string& displayName,
                               const std::string& password,
                               User* user,
                               std::string* error)
{
  if (!isValidName(username))
  {
    *error = "username must be 1-32 letters, numbers, dots, dashes, or underscores";
    return false;
  }
  if (password.size() < 8 || password.size() > 128)
  {
    *error = "password must be between 8 and 128 characters";
    return false;
  }

  const std::string normalizedDisplayName =
      displayName.empty() ? username : trimCopy(displayName);
  if (normalizedDisplayName.empty() || normalizedDisplayName.size() > 64)
  {
    *error = "display name must be between 1 and 64 characters";
    return false;
  }

  std::string passwordHash;
  if (!PasswordHasher::hashPassword(password, &passwordHash))
  {
    *error = "password hashing failed";
    return false;
  }

  return storage_->createUser(username,
                              normalizedDisplayName,
                              passwordHash,
                              static_cast<int64_t>(time(NULL)),
                              user,
                              error);
}

bool AuthService::login(const std::string& username,
                        const std::string& password,
                        AuthResult* result,
                        std::string* error)
{
  User user;
  return verifyCredentials(username, password, &user, error) &&
      createSession(user, result, error);
}

bool AuthService::verifyCredentials(const std::string& username,
                                    const std::string& password,
                                    User* user,
                                    std::string* error)
{
  if (!storage_->findUserByUsername(username, user) ||
      user->status != "active" ||
      !PasswordHasher::verifyPassword(password, user->passwordHash))
  {
    *error = "invalid username or password";
    return false;
  }
  return true;
}

bool AuthService::createSession(const User& user,
                                AuthResult* result,
                                std::string* error)
{
  std::string token;
  if (!PasswordHasher::generateToken(&token))
  {
    *error = "failed to create session";
    return false;
  }

  const int64_t now = static_cast<int64_t>(time(NULL));
  const int64_t expiresAt = now + kSessionLifetimeSeconds;
  if (!storage_->createSession(user.id,
                               PasswordHasher::tokenDigest(token),
                               now,
                               expiresAt))
  {
    *error = "failed to persist session";
    return false;
  }

  storage_->updateLastLogin(user.id, now);
  result->user = user;
  result->token = token;
  result->expiresAt = expiresAt;
  return true;
}

bool AuthService::authenticate(const std::string& token,
                               User* user,
                               std::string* error)
{
  if (token.size() != 64 ||
      !storage_->validateSession(PasswordHasher::tokenDigest(token),
                                 static_cast<int64_t>(time(NULL)),
                                 user))
  {
    *error = "invalid or expired session token";
    return false;
  }
  return true;
}

bool AuthService::logout(const std::string& token)
{
  if (token.empty())
  {
    return true;
  }
  return storage_->revokeSession(PasswordHasher::tokenDigest(token),
                                 static_cast<int64_t>(time(NULL)));
}

std::vector<SessionInfo> AuthService::listSessions(
    const std::string& username,
    const std::string& currentToken,
    std::string* error)
{
  std::vector<SessionInfo> sessions;
  User user;
  if (!authenticate(currentToken, &user, error) || user.username != username)
  {
    *error = "current session does not belong to this user";
    return sessions;
  }

  const std::string currentSessionId =
      PasswordHasher::tokenDigest(currentToken);
  const std::vector<SessionRecord> records = storage_->listActiveSessions(
      user.id, static_cast<int64_t>(time(NULL)));
  for (std::size_t i = 0; i < records.size(); ++i)
  {
    SessionInfo session;
    session.sessionId = records[i].sessionId;
    session.createdAt = records[i].createdAt;
    session.lastSeenAt = records[i].lastSeenAt;
    session.expiresAt = records[i].expiresAt;
    session.current = PasswordHasher::constantTimeEquals(
        records[i].sessionId, currentSessionId);
    sessions.push_back(session);
  }
  return sessions;
}

bool AuthService::revokeSession(const std::string& username,
                                const std::string& sessionId,
                                std::string* error)
{
  User user;
  if (!isTokenDigest(sessionId) ||
      !storage_->findUserByUsername(username, &user) ||
      !storage_->revokeSessionForUser(user.id,
                                      sessionId,
                                      static_cast<int64_t>(time(NULL))))
  {
    *error = "active session was not found";
    return false;
  }
  return true;
}

bool AuthService::revokeOtherSessions(const std::string& username,
                                      const std::string& currentToken,
                                      std::string* error)
{
  User user;
  if (!authenticate(currentToken, &user, error) || user.username != username)
  {
    *error = "current session does not belong to this user";
    return false;
  }
  if (!storage_->revokeOtherSessions(user.id,
                                     PasswordHasher::tokenDigest(currentToken),
                                     static_cast<int64_t>(time(NULL))))
  {
    *error = "failed to revoke other sessions";
    return false;
  }
  return true;
}

bool AuthService::changePassword(const std::string& username,
                                 const std::string& currentToken,
                                 const std::string& oldPassword,
                                 const std::string& newPassword,
                                 std::string* error)
{
  User user;
  if (!authenticate(currentToken, &user, error) || user.username != username)
  {
    *error = "current session does not belong to this user";
    return false;
  }
  if (!PasswordHasher::verifyPassword(oldPassword, user.passwordHash))
  {
    *error = "current password is incorrect";
    return false;
  }
  if (newPassword.size() < 8 || newPassword.size() > 128)
  {
    *error = "new password must be between 8 and 128 characters";
    return false;
  }

  std::string passwordHash;
  if (!PasswordHasher::hashPassword(newPassword, &passwordHash))
  {
    *error = "password hashing failed";
    return false;
  }
  if (!storage_->updatePasswordAndRevokeOtherSessions(
          user.id,
          passwordHash,
          PasswordHasher::tokenDigest(currentToken),
          static_cast<int64_t>(time(NULL))))
  {
    *error = "failed to update password";
    return false;
  }
  return true;
}

}  // namespace chatservice

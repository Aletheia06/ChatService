#ifndef CHATSERVICE_SERVER_SERVICES_AUTHSERVICE_H
#define CHATSERVICE_SERVER_SERVICES_AUTHSERVICE_H

#include "server/ChatStorage.h"

#include <string>

namespace chatservice
{

struct AuthResult
{
  User user;
  std::string token;
  int64_t expiresAt;
};

struct SessionInfo
{
  std::string sessionId;
  int64_t createdAt;
  int64_t lastSeenAt;
  int64_t expiresAt;
  bool current;
};

class AuthService
{
 public:
  explicit AuthService(ChatStorage* storage);

  bool registerUser(const std::string& username,
                    const std::string& displayName,
                    const std::string& password,
                    User* user,
                    std::string* error);
  bool login(const std::string& username,
             const std::string& password,
             AuthResult* result,
             std::string* error);
  bool verifyCredentials(const std::string& username,
                         const std::string& password,
                         User* user,
                         std::string* error);
  bool createSession(const User& user,
                     AuthResult* result,
                     std::string* error);
  bool authenticate(const std::string& token,
                    User* user,
                    std::string* error);
  bool logout(const std::string& token);
  std::vector<SessionInfo> listSessions(const std::string& username,
                                        const std::string& currentToken,
                                        std::string* error);
  bool revokeSession(const std::string& username,
                     const std::string& sessionId,
                     std::string* error);
  bool revokeOtherSessions(const std::string& username,
                           const std::string& currentToken,
                           std::string* error);
  bool changePassword(const std::string& username,
                      const std::string& currentToken,
                      const std::string& oldPassword,
                      const std::string& newPassword,
                      std::string* error);

 private:
  ChatStorage* storage_;
};

}  // namespace chatservice

#endif  // CHATSERVICE_SERVER_SERVICES_AUTHSERVICE_H

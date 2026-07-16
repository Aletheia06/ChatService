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

 private:
  ChatStorage* storage_;
};

}  // namespace chatservice

#endif  // CHATSERVICE_SERVER_SERVICES_AUTHSERVICE_H

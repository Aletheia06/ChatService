#ifndef CHATSERVICE_SERVER_SECURITY_PASSWORDHASHER_H
#define CHATSERVICE_SERVER_SECURITY_PASSWORDHASHER_H

#include <string>

namespace chatservice
{

class PasswordHasher
{
 public:
  static bool hashPassword(const std::string& password,
                           std::string* encodedHash);
  static bool verifyPassword(const std::string& password,
                             const std::string& encodedHash);
  static bool generateToken(std::string* token);
  static std::string tokenDigest(const std::string& token);
  static bool constantTimeEquals(const std::string& left,
                                 const std::string& right);
};

}  // namespace chatservice

#endif  // CHATSERVICE_SERVER_SECURITY_PASSWORDHASHER_H

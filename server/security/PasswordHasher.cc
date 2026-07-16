#include "server/security/PasswordHasher.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <vector>

namespace chatservice
{
namespace
{

const int kPbkdf2Iterations = 210000;
const std::size_t kSaltBytes = 16;
const std::size_t kHashBytes = 32;
const std::size_t kTokenBytes = 32;

std::string toHex(const unsigned char* data, std::size_t size)
{
  std::ostringstream stream;
  stream << std::hex << std::setfill('0');
  for (std::size_t i = 0; i < size; ++i)
  {
    stream << std::setw(2) << static_cast<unsigned int>(data[i]);
  }
  return stream.str();
}

bool fromHex(const std::string& value, std::vector<unsigned char>* bytes)
{
  if (value.empty() || value.size() % 2 != 0)
  {
    return false;
  }

  bytes->clear();
  bytes->reserve(value.size() / 2);
  for (std::size_t i = 0; i < value.size(); i += 2)
  {
    char* end = NULL;
    const std::string part = value.substr(i, 2);
    const long parsed = strtol(part.c_str(), &end, 16);
    if (end == part.c_str() || *end != '\0' || parsed < 0 || parsed > 255)
    {
      bytes->clear();
      return false;
    }
    bytes->push_back(static_cast<unsigned char>(parsed));
  }
  return true;
}

std::vector<std::string> split(const std::string& value, char delimiter)
{
  std::vector<std::string> parts;
  std::size_t begin = 0;
  while (begin <= value.size())
  {
    const std::size_t end = value.find(delimiter, begin);
    if (end == std::string::npos)
    {
      parts.push_back(value.substr(begin));
      break;
    }
    parts.push_back(value.substr(begin, end - begin));
    begin = end + 1;
  }
  return parts;
}

bool deriveKey(const std::string& password,
               const unsigned char* salt,
               std::size_t saltSize,
               int iterations,
               unsigned char* output,
               std::size_t outputSize)
{
  return PKCS5_PBKDF2_HMAC(password.c_str(),
                           static_cast<int>(password.size()),
                           salt,
                           static_cast<int>(saltSize),
                           iterations,
                           EVP_sha256(),
                           static_cast<int>(outputSize),
                           output) == 1;
}

}  // namespace

bool PasswordHasher::hashPassword(const std::string& password,
                                  std::string* encodedHash)
{
  unsigned char salt[kSaltBytes];
  unsigned char hash[kHashBytes];
  if (RAND_bytes(salt, sizeof salt) != 1 ||
      !deriveKey(password,
                 salt,
                 sizeof salt,
                 kPbkdf2Iterations,
                 hash,
                 sizeof hash))
  {
    return false;
  }

  std::ostringstream stream;
  stream << "pbkdf2_sha256$" << kPbkdf2Iterations << "$"
         << toHex(salt, sizeof salt) << "$" << toHex(hash, sizeof hash);
  *encodedHash = stream.str();
  return true;
}

bool PasswordHasher::verifyPassword(const std::string& password,
                                    const std::string& encodedHash)
{
  const std::vector<std::string> parts = split(encodedHash, '$');
  if (parts.size() != 4 || parts[0] != "pbkdf2_sha256")
  {
    return false;
  }

  char* end = NULL;
  const long iterations = strtol(parts[1].c_str(), &end, 10);
  if (end == parts[1].c_str() || *end != '\0' ||
      iterations < 100000 || iterations > 2000000)
  {
    return false;
  }

  std::vector<unsigned char> salt;
  std::vector<unsigned char> expected;
  if (!fromHex(parts[2], &salt) ||
      !fromHex(parts[3], &expected) ||
      expected.size() != kHashBytes)
  {
    return false;
  }

  unsigned char actual[kHashBytes];
  if (!deriveKey(password,
                 salt.data(),
                 salt.size(),
                 static_cast<int>(iterations),
                 actual,
                 sizeof actual))
  {
    return false;
  }

  return CRYPTO_memcmp(actual, expected.data(), expected.size()) == 0;
}

bool PasswordHasher::generateToken(std::string* token)
{
  unsigned char bytes[kTokenBytes];
  if (RAND_bytes(bytes, sizeof bytes) != 1)
  {
    return false;
  }
  *token = toHex(bytes, sizeof bytes);
  return true;
}

std::string PasswordHasher::tokenDigest(const std::string& token)
{
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char*>(token.data()),
         token.size(),
         digest);
  return toHex(digest, sizeof digest);
}

bool PasswordHasher::constantTimeEquals(const std::string& left,
                                        const std::string& right)
{
  return left.size() == right.size() &&
      CRYPTO_memcmp(left.data(), right.data(), left.size()) == 0;
}

}  // namespace chatservice

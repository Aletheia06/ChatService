#include "server/UserManager.h"

#include "common/Protocol.h"

#include <algorithm>

namespace chatservice
{

bool UserManager::login(const std::string& username,
                        const muduo::net::TcpConnectionPtr& connection,
                        bool* becameOnline,
                        std::string* error)
{
  if (!isValidName(username))
  {
    *error = "invalid username";
    return false;
  }

  muduo::MutexLockGuard lock(mutex_);
  std::vector<muduo::net::TcpConnectionPtr>& connections = users_[username];
  if (std::find(connections.begin(), connections.end(), connection) !=
      connections.end())
  {
    *error = "connection is already authenticated";
    return false;
  }

  *becameOnline = connections.empty();
  connections.push_back(connection);
  return true;
}

void UserManager::logout(const std::string& username,
                         const muduo::net::TcpConnectionPtr& connection,
                         bool* becameOffline)
{
  *becameOffline = false;
  muduo::MutexLockGuard lock(mutex_);
  std::map<std::string, std::vector<muduo::net::TcpConnectionPtr> >::iterator
      it = users_.find(username);
  if (it == users_.end())
  {
    return;
  }

  std::vector<muduo::net::TcpConnectionPtr>& connections = it->second;
  connections.erase(
      std::remove(connections.begin(), connections.end(), connection),
      connections.end());
  if (connections.empty())
  {
    users_.erase(it);
    *becameOffline = true;
  }
}

muduo::net::TcpConnectionPtr UserManager::find(
    const std::string& username) const
{
  muduo::MutexLockGuard lock(mutex_);
  const std::map<std::string,
                 std::vector<muduo::net::TcpConnectionPtr> >::const_iterator
      it = users_.find(username);
  if (it == users_.end() || it->second.empty())
  {
    return muduo::net::TcpConnectionPtr();
  }
  return it->second.front();
}

std::vector<muduo::net::TcpConnectionPtr> UserManager::findAll(
    const std::string& username) const
{
  muduo::MutexLockGuard lock(mutex_);
  const std::map<std::string,
                 std::vector<muduo::net::TcpConnectionPtr> >::const_iterator
      it = users_.find(username);
  return it == users_.end()
             ? std::vector<muduo::net::TcpConnectionPtr>()
             : it->second;
}

std::vector<muduo::net::TcpConnectionPtr> UserManager::findMany(
    const std::vector<std::string>& usernames) const
{
  std::vector<muduo::net::TcpConnectionPtr> connections;
  connections.reserve(usernames.size());

  muduo::MutexLockGuard lock(mutex_);
  for (std::vector<std::string>::const_iterator it = usernames.begin();
       it != usernames.end();
       ++it)
  {
    const std::map<std::string,
                   std::vector<muduo::net::TcpConnectionPtr> >::const_iterator
        userIt = users_.find(*it);
    if (userIt != users_.end())
    {
      connections.insert(connections.end(),
                         userIt->second.begin(),
                         userIt->second.end());
    }
  }

  return connections;
}

bool UserManager::isOnline(const std::string& username) const
{
  muduo::MutexLockGuard lock(mutex_);
  const std::map<std::string,
                 std::vector<muduo::net::TcpConnectionPtr> >::const_iterator
      it = users_.find(username);
  return it != users_.end() && !it->second.empty();
}

int64_t UserManager::onlineCount() const
{
  muduo::MutexLockGuard lock(mutex_);
  return static_cast<int64_t>(users_.size());
}

std::vector<std::string> UserManager::onlineUsers() const
{
  std::vector<std::string> users;
  muduo::MutexLockGuard lock(mutex_);
  for (std::map<std::string,
                std::vector<muduo::net::TcpConnectionPtr> >::const_iterator
           it = users_.begin();
       it != users_.end();
       ++it)
  {
    users.push_back(it->first);
  }
  return users;
}

}  // namespace chatservice

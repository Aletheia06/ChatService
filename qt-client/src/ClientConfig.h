#ifndef CHAT_GUI_CLIENT_CLIENTCONFIG_H
#define CHAT_GUI_CLIENT_CLIENTCONFIG_H

#include <QString>
#include <QtGlobal>

namespace ClientConfig
{

constexpr const char* DEFAULT_SERVER_HOST = "localhost";
constexpr quint16 DEFAULT_SERVER_PORT = 9443;
constexpr int DEFAULT_HISTORY_LIMIT = 50;

inline QString caCertificatePath()
{
  return qEnvironmentVariable("CHATSERVICE_CA_CERT");
}

}  // namespace ClientConfig

#endif  // CHAT_GUI_CLIENT_CLIENTCONFIG_H

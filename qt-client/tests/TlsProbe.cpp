#include "ChatClient.h"

#include <QCoreApplication>
#include <QDebug>
#include <QTimer>

#include <cstdio>

int main(int argc, char* argv[])
{
  QCoreApplication app(argc, argv);
  if (app.arguments().size() != 4)
  {
    qCritical() << "Usage: chat_gui_tls_probe HOST PORT CA_CERT";
    return 64;
  }

  bool portOk = false;
  const quint16 port = app.arguments().at(2).toUShort(&portOk);
  if (!portOk || port == 0)
  {
    qCritical() << "Invalid port";
    return 64;
  }

  ChatClient client;
  QObject::connect(&client, &ChatClient::connected, [&client]() {
    client.login("stage2_alice", "test-only-password");
  });
  QObject::connect(&client, &ChatClient::loginSucceeded, [&app](const QString&) {
    app.exit(0);
  });
  QObject::connect(&client, &ChatClient::connectionError, [&app](const QString& message) {
    std::fprintf(stderr, "%s\n", qPrintable(message));
    std::fflush(stderr);
    app.exit(2);
  });
  QObject::connect(&client, &ChatClient::loginFailed, [&app](const QString& message) {
    qCritical() << message;
    app.exit(3);
  });

  QTimer::singleShot(5000, &app, [&app]() {
    qCritical() << "TLS login probe timed out";
    app.exit(4);
  });

  client.connectToServer(app.arguments().at(1),
                         port,
                         app.arguments().at(3));
  return app.exec();
}

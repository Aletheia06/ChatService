#ifndef CHAT_GUI_CLIENT_LOGINWINDOW_H
#define CHAT_GUI_CLIENT_LOGINWINDOW_H

#include <QString>
#include <QWidget>

class ChatClient;
class QLabel;
class QLineEdit;
class MainWindow;
class QPushButton;
class QSpinBox;
class QWidget;

class LoginWindow : public QWidget
{
  Q_OBJECT

 public:
  explicit LoginWindow(QWidget* parent = nullptr);
  ~LoginWindow() override;

 private slots:
  void onLoginClicked();
  void onRegisterClicked();
  void onSocketConnected();
  void onRegistrationSucceeded();
  void onRegistrationFailed(const QString& message);
  void onLoginSucceeded(const QString& username);
  void onLoginFailed(const QString& message);
  void onConnectionError(const QString& message);
  void onDisconnected();
  void setStatus(const QString& message);
  void toggleAdvancedSettings(bool checked);

 private:
  void buildUi();
  void setLoginEnabled(bool enabled);

  QLineEdit* hostEdit_;
  QSpinBox* portSpinBox_;
  QLineEdit* usernameEdit_;
  QLineEdit* displayNameEdit_;
  QLineEdit* passwordEdit_;
  QPushButton* advancedButton_;
  QWidget* advancedPanel_;
  QPushButton* loginButton_;
  QPushButton* registerButton_;
  QLabel* statusLabel_;
  ChatClient* client_;
  MainWindow* mainWindow_;
  QString pendingUsername_;
  QString pendingPassword_;
  bool pendingRegistration_;
  bool connectionErrorShown_;
};

#endif  // CHAT_GUI_CLIENT_LOGINWINDOW_H

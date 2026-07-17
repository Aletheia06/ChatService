#include "LoginWindow.h"

#include "ChatClient.h"
#include "ClientConfig.h"
#include "MainWindow.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

LoginWindow::LoginWindow(QWidget* parent)
  : QWidget(parent),
    hostEdit_(nullptr),
    portSpinBox_(nullptr),
    usernameEdit_(nullptr),
    displayNameEdit_(nullptr),
    passwordEdit_(nullptr),
    advancedButton_(nullptr),
    advancedPanel_(nullptr),
    loginButton_(nullptr),
    registerButton_(nullptr),
    statusLabel_(nullptr),
    client_(new ChatClient()),
    mainWindow_(nullptr),
    pendingRegistration_(false),
    connectionErrorShown_(false)
{
  buildUi();

  connect(loginButton_, &QPushButton::clicked, this, &LoginWindow::onLoginClicked);
  connect(registerButton_, &QPushButton::clicked, this, &LoginWindow::onRegisterClicked);
  connect(advancedButton_, &QPushButton::toggled, this, &LoginWindow::toggleAdvancedSettings);
  connect(client_, &ChatClient::connected, this, &LoginWindow::onSocketConnected);
  connect(client_, &ChatClient::loginSucceeded, this, &LoginWindow::onLoginSucceeded);
  connect(client_, &ChatClient::loginFailed, this, &LoginWindow::onLoginFailed);
  connect(client_, &ChatClient::registrationSucceeded, this, &LoginWindow::onRegistrationSucceeded);
  connect(client_, &ChatClient::registrationFailed, this, &LoginWindow::onRegistrationFailed);
  connect(client_, &ChatClient::connectionError, this, &LoginWindow::onConnectionError);
  connect(client_, &ChatClient::disconnected, this, &LoginWindow::onDisconnected);
  connect(client_, &ChatClient::infoMessage, this, &LoginWindow::setStatus);
}

LoginWindow::~LoginWindow()
{
  delete client_;
}

void LoginWindow::onLoginClicked()
{
  const QString host = hostEdit_->text().trimmed();
  const QString username = usernameEdit_->text().trimmed();
  const QString password = passwordEdit_->text();

  if (host.isEmpty())
  {
    setStatus("Server host is required.");
    return;
  }

  if (username.isEmpty())
  {
    setStatus("Username is required.");
    return;
  }
  if (password.isEmpty())
  {
    setStatus("Password is required.");
    return;
  }

  pendingUsername_ = username;
  pendingPassword_ = password;
  pendingRegistration_ = false;
  connectionErrorShown_ = false;
  setLoginEnabled(false);
  setStatus("Establishing secure connection...");
  client_->connectToServer(host,
                           static_cast<quint16>(portSpinBox_->value()),
                           ClientConfig::caCertificatePath());
}

void LoginWindow::onRegisterClicked()
{
  const QString host = hostEdit_->text().trimmed();
  const QString username = usernameEdit_->text().trimmed();
  const QString password = passwordEdit_->text();
  if (host.isEmpty() || username.isEmpty() || password.size() < 8)
  {
    setStatus("Host, username, and a password of at least 8 characters are required.");
    return;
  }
  pendingUsername_ = username;
  pendingPassword_ = password;
  pendingRegistration_ = true;
  connectionErrorShown_ = false;
  setLoginEnabled(false);
  setStatus("Establishing secure connection to register...");
  client_->connectToServer(host,
                           static_cast<quint16>(portSpinBox_->value()),
                           ClientConfig::caCertificatePath());
}

void LoginWindow::onSocketConnected()
{
  if (pendingRegistration_)
  {
    setStatus("Connected. Registering...");
    client_->registerUser(pendingUsername_,
                          displayNameEdit_->text().trimmed(),
                          pendingPassword_);
  }
  else
  {
    setStatus("Connected. Logging in...");
    client_->login(pendingUsername_, pendingPassword_);
  }
}

void LoginWindow::onRegistrationSucceeded()
{
  pendingRegistration_ = false;
  setStatus("Registration succeeded. Logging in...");
  client_->login(pendingUsername_, pendingPassword_);
}

void LoginWindow::onRegistrationFailed(const QString& message)
{
  setStatus("Registration failed: " + message);
  setLoginEnabled(true);
}

void LoginWindow::onLoginSucceeded(const QString&)
{
  setStatus("Login succeeded.");
  mainWindow_ = new MainWindow(client_);
  client_->setParent(mainWindow_);
  client_ = nullptr;
  mainWindow_->show();
  close();
}

void LoginWindow::onLoginFailed(const QString& message)
{
  setStatus("Login failed: " + message);
  setLoginEnabled(true);
}

void LoginWindow::onConnectionError(const QString& message)
{
  connectionErrorShown_ = true;
  setStatus("Connection error: " + message);
  setLoginEnabled(true);
}

void LoginWindow::onDisconnected()
{
  if (mainWindow_ == nullptr)
  {
    if (!connectionErrorShown_)
    {
      setStatus("Disconnected from server.");
    }
    setLoginEnabled(true);
  }
}

void LoginWindow::setStatus(const QString& message)
{
  statusLabel_->setText(message);
}

void LoginWindow::toggleAdvancedSettings(bool checked)
{
  advancedPanel_->setVisible(checked);
  advancedButton_->setText(checked ? "Hide Advanced Settings" : "Advanced Settings");
}

void LoginWindow::buildUi()
{
  setObjectName("loginWindow");
  setWindowTitle("Chat Login");
  resize(460, 390);

  hostEdit_ = new QLineEdit(ClientConfig::DEFAULT_SERVER_HOST, this);
  portSpinBox_ = new QSpinBox(this);
  portSpinBox_->setRange(1, 65535);
  portSpinBox_->setValue(ClientConfig::DEFAULT_SERVER_PORT);
  usernameEdit_ = new QLineEdit(this);
  usernameEdit_->setPlaceholderText("alice");
  displayNameEdit_ = new QLineEdit(this);
  displayNameEdit_->setPlaceholderText("Alice");
  passwordEdit_ = new QLineEdit(this);
  passwordEdit_->setEchoMode(QLineEdit::Password);
  passwordEdit_->setPlaceholderText("At least 8 characters");
  advancedButton_ = new QPushButton("Advanced Settings", this);
  advancedButton_->setCheckable(true);
  advancedButton_->setProperty("variant", "secondary");
  loginButton_ = new QPushButton("Login", this);
  registerButton_ = new QPushButton("Register", this);
  registerButton_->setProperty("variant", "secondary");
  statusLabel_ = new QLabel("Enter username.", this);
  statusLabel_->setObjectName("loginStatus");
  statusLabel_->setWordWrap(true);

  QLabel* titleLabel = new QLabel("Chat Login", this);
  titleLabel->setObjectName("appTitle");

  QFormLayout* form = new QFormLayout;
  form->setContentsMargins(0, 0, 0, 0);
  form->setSpacing(12);
  form->addRow("Username", usernameEdit_);
  form->addRow("Display name", displayNameEdit_);
  form->addRow("Password", passwordEdit_);

  QFormLayout* advancedForm = new QFormLayout;
  advancedForm->setContentsMargins(0, 0, 0, 0);
  advancedForm->setSpacing(12);
  advancedForm->addRow("Host", hostEdit_);
  advancedForm->addRow("Port", portSpinBox_);

  advancedPanel_ = new QWidget(this);
  advancedPanel_->setLayout(advancedForm);
  advancedPanel_->setVisible(false);

  QHBoxLayout* buttonRow = new QHBoxLayout;
  buttonRow->addWidget(advancedButton_);
  buttonRow->addStretch();
  buttonRow->addWidget(registerButton_);
  buttonRow->addWidget(loginButton_);

  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(24, 24, 24, 24);
  layout->setSpacing(14);
  layout->addWidget(titleLabel);
  layout->addLayout(form);
  layout->addWidget(advancedPanel_);
  layout->addLayout(buttonRow);
  layout->addWidget(statusLabel_);
  setLayout(layout);
}

void LoginWindow::setLoginEnabled(bool enabled)
{
  loginButton_->setEnabled(enabled);
  registerButton_->setEnabled(enabled);
  advancedButton_->setEnabled(enabled);
  hostEdit_->setEnabled(enabled);
  portSpinBox_->setEnabled(enabled);
  usernameEdit_->setEnabled(enabled);
  displayNameEdit_->setEnabled(enabled);
  passwordEdit_->setEnabled(enabled);
}

#include "MessageBubble.h"

#include <QDateTime>
#include <QLabel>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSizePolicy>
#include <QVBoxLayout>

MessageBubble::MessageBubble(const QString& sender,
                             const QString& message,
                             const QString& room,
                             Kind kind,
                             qint64 createdAt,
                             bool allowReply,
                             bool allowRecall,
                             QWidget* parent)
  : QWidget(parent),
    senderLabel_(nullptr),
    messageLabel_(nullptr),
    timeLabel_(nullptr),
    kind_(kind)
{
  const QString kindValue = kindName();
  QString title = sender;
  if (!room.isEmpty())
  {
    title += " @ " + room;
  }

  setObjectName("messageBubble");
  setProperty("kind", kindValue);
  setAttribute(Qt::WA_StyledBackground, true);
  setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Minimum);
  setMaximumWidth(520);

  senderLabel_ = new QLabel(title, this);
  senderLabel_->setObjectName("messageBubbleSender");
  senderLabel_->setProperty("bubbleKind", kindValue);
  senderLabel_->setTextFormat(Qt::PlainText);

  messageLabel_ = new QLabel(message, this);
  messageLabel_->setObjectName("messageBubbleText");
  messageLabel_->setProperty("bubbleKind", kindValue);
  messageLabel_->setTextFormat(Qt::PlainText);
  messageLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  messageLabel_->setWordWrap(true);

  const QDateTime timestamp =
      createdAt > 0 ? QDateTime::fromSecsSinceEpoch(createdAt).toLocalTime()
                    : QDateTime::currentDateTime();
  timeLabel_ = new QLabel(timestamp.toString("MM-dd HH:mm"), this);
  timeLabel_->setObjectName("messageBubbleTime");
  timeLabel_->setProperty("bubbleKind", kindValue);
  timeLabel_->setAlignment(Qt::AlignRight);
  timeLabel_->setTextFormat(Qt::PlainText);

  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(12, 8, 12, 8);
  layout->setSpacing(4);
  layout->addWidget(senderLabel_);
  layout->addWidget(messageLabel_);
  layout->addWidget(timeLabel_);
  if (allowReply || allowRecall)
  {
    QHBoxLayout* actions = new QHBoxLayout();
    actions->setContentsMargins(0, 0, 0, 0);
    actions->addStretch(1);
    if (allowReply)
    {
      QPushButton* reply = new QPushButton("Reply", this);
      reply->setFlat(true);
      connect(reply, &QPushButton::clicked, this, &MessageBubble::replyRequested);
      actions->addWidget(reply);
    }
    if (allowRecall)
    {
      QPushButton* recall = new QPushButton("Recall", this);
      recall->setFlat(true);
      connect(recall,
              &QPushButton::clicked,
              this,
              &MessageBubble::recallRequested);
      actions->addWidget(recall);
    }
    layout->addLayout(actions);
  }
  setLayout(layout);
}

QString MessageBubble::kindName() const
{
  switch (kind_)
  {
    case Kind::Mine:
      return QStringLiteral("mine");
    case Kind::Other:
      return QStringLiteral("other");
    case Kind::System:
      return QStringLiteral("system");
    case Kind::Error:
      return QStringLiteral("error");
  }

  return QStringLiteral("other");
}

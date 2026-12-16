#pragma once
#include <QtCore>
namespace borelis::ship {
enum class Channel { Auto, Base, Beidou, Iridium, Vdes, None };
enum class Delivery { Queued, Sent, Delivered };
enum class MessageKind {
  Notice,
  Request,
  ReadReceipt,
  Answer,
  FirstReport,
  Revision,
  AcceptedAlarm,
  Interrupt,
  End
};
using MessageId = quint64;
struct Message {
  MessageId id = 0;
  QString owner, correlation;
  MessageKind kind = MessageKind::Notice;
  qint64 utc = 0;
  bool incoming = false;
  QString sender, recipient, title, body;
  Channel via = Channel::None;
  Delivery delivery = Delivery::Queued;
  qint64 due = 0;
};
QString channelName(Channel);
QString deliveryName(Delivery);

// A deterministic in-process transport. The caller supplies monotonic time
// independently from the (possibly paused or accelerated) exercise clock.
class LocalRadio {
public:
  Channel chosen() const { return selection; }
  Channel active() const;
  bool available(Channel) const;
  bool online() const { return active() != Channel::None; }
  void choose(Channel);
  void setAvailable(Channel, bool);
  void setAll(bool);
  int queued() const;
  const QMap<MessageId, Message> &history() const { return records; }
  const Message *find(MessageId) const;
  bool submit(Message, qint64 now);
  bool delivered(MessageId);
  bool pump(qint64 now);
  qint64 nextDue() const;
  static constexpr int latency = 1200;

private:
  Channel selection = Channel::Auto;
  QSet<Channel> down;
  QMap<MessageId, Message> records;
  QList<MessageId> inFlight;
};
} // namespace borelis::ship
